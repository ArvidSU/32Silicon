#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wobjc-designated-initializers"
#pragma clang diagnostic ignored "-Wobjc-protocol-method-implementation"

#import <AppKit/AppKit.h>

#include "qt_internal.h"
#include "qt_movie.h"
#include "qt_qtkit.h"

#include <objc/message.h>
#include <objc/runtime.h>

enum { newMovieActive = 1 << 0 };

@interface S32NSMovieState : NSObject {
@public
    uint32_t movie;
    NSURL *url;
}
@end

@implementation S32NSMovieState
- (void)dealloc
{
    struct qt_movie *m = qt_movie_of(movie);
    if (m) qt_movie_dispose(m);
    [url release];
    [super dealloc];
}
@end

static char state_key;

static S32NSMovieState *state_of(id object) { return objc_getAssociatedObject(object, &state_key); }

static void attach(id object, uint32_t movie, NSURL *url)
{
    S32NSMovieState *s = [[S32NSMovieState alloc] init];
    s->movie = movie;
    s->url = [url copy];
    objc_setAssociatedObject(object, &state_key, s, OBJC_ASSOCIATION_RETAIN);
    [s release];
}

static uint32_t open_url(NSURL *url)
{
    if (![url isKindOfClass:[NSURL class]] || ![url isFileURL]) return 0;
    uint32_t movie = 0;
    int32_t err = qt_movie_from_file([[url path] fileSystemRepresentation], 0, NULL, 0, newMovieActive, &movie);
    if (err && movie) {
        struct qt_movie *m = qt_movie_of(movie);
        if (m) qt_movie_dispose(m);
        movie = 0;
    }
    return movie;
}

static NSString *const MoviePboardType = @"CorePasteboardFlavorType 0x6D6F6F76";

static NSArray *movie_file_types(void) { return [NSArray arrayWithObjects:@"mov", @"MOV", @"'MooV'", nil]; }

static uint32_t movie_from_data(NSData *data)
{
    uint32_t movie = 0;
    if (![data isKindOfClass:[NSData class]] || ![data length]) return 0;
    return qt_movie_from_memory([data bytes], (uint32_t)[data length], 0, NULL, 0, 1, &movie) ? 0 : movie;
}

static NSURL *pasteboard_url(NSPasteboard *pasteboard)
{
    if (![pasteboard isKindOfClass:[NSPasteboard class]]) return nil;
    id names = [pasteboard propertyListForType:NSFilenamesPboardType];
    id first = [names isKindOfClass:[NSArray class]] && [names count] ? [names objectAtIndex:0] : nil;
    return [first isKindOfClass:[NSString class]] ? [NSURL fileURLWithPath:first] : nil;
}

@interface NSMovie (S32Classic) <NSCopying, NSCoding>
@end

@implementation NSMovie (S32Classic)
- (id)s32_initWithMovie:(uint32_t)movie
{
    if (!movie || !(self = [super init])) {
        [self release];
        return nil;
    }
    attach(self, movie, nil);
    return self;
}

- (id)initWithMovie:(uint32_t)movie { return [self s32_initWithMovie:movie]; }

- (id)initWithURL:(NSURL *)url byReference:(BOOL)byRef
{
    uint32_t movie = open_url(url);
    if (!movie || !(self = [super init])) {
        [self release];
        return nil;
    }
    attach(self, movie, byRef ? url : nil);
    return self;
}

- (id)initWithPasteboard:(NSPasteboard *)pasteboard
{
    NSURL *url = nil;
    if ([pasteboard isKindOfClass:[NSPasteboard class]] && [pasteboard availableTypeFromArray:@[ MoviePboardType ]])
        return [self s32_initWithMovie:movie_from_data([pasteboard dataForType:MoviePboardType])];
    url = pasteboard_url(pasteboard);
    if (!url) {
        [self release];
        return nil;
    }
    return [self initWithURL:url byReference:YES];
}

- (uint32_t)QTMovie { return state_of(self) ? state_of(self)->movie : 0; }

- (NSURL *)URL { return state_of(self) ? state_of(self)->url : nil; }

- (id)copyWithZone:(NSZone *)zone
{
    S32NSMovieState *s = state_of(self);
    struct qt_movie *m = s ? qt_movie_of(s->movie) : NULL;
    if (!m) return nil;
    NSMovie *copy = [[[self class] allocWithZone:zone] s32_initWithMovie:qt_movie_copy(m)->handle];
    if (copy && s->url) state_of(copy)->url = [s->url copy];
    return copy;
}

- (id)initWithCoder:(NSCoder *)coder
{
    BOOL keyed = [coder allowsKeyedCoding];
    NSURL *url = keyed ? [coder decodeObjectForKey:@"NSMovieURL"] : [coder decodeObject];
    NSData *data = keyed ? [coder decodeObjectForKey:@"NSMovieData"] : [coder decodeObject];
    return url ? [self initWithURL:url byReference:YES] : [self s32_initWithMovie:movie_from_data(data)];
}

- (void)encodeWithCoder:(NSCoder *)coder
{
    S32NSMovieState *s = state_of(self);
    struct qt_movie *m = s && !s->url ? qt_movie_of(s->movie) : NULL;
    uint32_t size = 0;
    uint8_t *bytes = m ? qt_movie_serialize(m, &size) : NULL;
    NSData *data = bytes ? [NSData dataWithBytes:bytes length:size] : nil;
    free(bytes);
    if (![coder allowsKeyedCoding]) {
        [coder encodeObject:s ? s->url : nil];
        [coder encodeObject:data];
        return;
    }
    if (s && s->url) [coder encodeObject:s->url forKey:@"NSMovieURL"];
    if (data) [coder encodeObject:data forKey:@"NSMovieData"];
}

+ (NSArray *)movieUnfilteredFileTypes { return movie_file_types(); }

+ (NSArray *)movieUnfilteredPasteboardTypes { return [NSArray arrayWithObject:MoviePboardType]; }

+ (BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard
{
    if (![pasteboard isKindOfClass:[NSPasteboard class]]) return NO;
    if ([pasteboard availableTypeFromArray:@[ MoviePboardType ]]) return YES;
    NSString *path = [pasteboard_url(pasteboard) path];
    return path && ([movie_file_types() containsObject:[path pathExtension]] ||
                    [movie_file_types() containsObject:NSHFSTypeOfFile(path)]);
}
@end

uint32_t qt_nsmovie_movie(id object)
{
    if (![object isKindOfClass:[NSMovie class]]) return 0;
    return ((uint32_t (*)(id, SEL))objc_msgSend)(object, @selector(QTMovie));
}
