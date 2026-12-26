// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <string.h>
#include "qt_decls.h"

typedef struct {
    long long timeValue;
    long timeScale;
    long flags;
} QTTime;

@interface QTMovie : NSObject <NSCoding>
+ (id)movieWithQuickTimeMovie:(Movie)movie disposeWhenDone:(BOOL)dispose error:(NSError **)error;
- (QTTime)duration;
@end

@interface QTMovieView : NSView
- (void)setMovie:(QTMovie *)movie;
- (QTMovie *)movie;
- (void)setFillColor:(NSColor *)color;
- (NSColor *)fillColor;
- (void)setControllerVisible:(BOOL)visible;
- (BOOL)isControllerVisible;
- (void)setEditable:(BOOL)editable;
- (BOOL)isEditable;
- (void)setPreservesAspectRatio:(BOOL)preserves;
- (BOOL)preservesAspectRatio;
@end

@interface FakeContent : NSView
@end
@implementation FakeContent
@end

@interface FakeController : NSView
@end
@implementation FakeController
@end

@interface FakeMovie : NSObject <NSCoding> {
@public
    NSData *moov;
}
@end

@implementation FakeMovie
- (void)encodeWithCoder:(NSCoder *)coder
{
    [coder encodeObject:moov];
}

- (id)initWithCoder:(NSCoder *)coder
{
    return [super init];
}
@end

@interface FakeMovieView : NSView {
@public
    NSColor *fill;
    BOOL controller, preserves, editable;
    FakeMovie *movie;
}
@end

@implementation FakeMovieView
- (void)encodeWithCoder:(NSCoder *)coder
{
    [super encodeWithCoder:coder];
    [coder encodeObject:fill];
    [coder encodeObject:[NSNumber numberWithBool:controller]];
    [coder encodeObject:[NSNumber numberWithBool:preserves]];
    [coder encodeObject:movie];
    [coder encodeObject:[NSNumber numberWithBool:editable]];
}
@end

static Movie small_movie(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 64 << 16, 48 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 30, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 64;
    (*d)->height = 48;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle data = NewHandleClear(64 * 48 * 4);
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, 64 * 48 * 4, 2, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 2, 0x10000);
    return movie;
}

static NSData *movie_bytes(void)
{
    Movie movie = small_movie();
    Handle h = NewHandle(0);
    PutMovieIntoHandle(movie, h);
    HLock(h);
    NSData *bytes = [NSData dataWithBytes:*h length:GetHandleSize(h)];
    HUnlock(h);
    DisposeHandle(h);
    DisposeMovie(movie);
    return bytes;
}

static void color_line(const char *label, NSColor *color)
{
    NSColor *c = [color colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    printf("%s %.0f %.0f %.0f\n", label, [c redComponent] * 255, [c greenComponent] * 255, [c blueComponent] * 255);
}

static void subview_line(const char *label, NSView *view)
{
    int kept = 0;
    for (NSView *v in [view subviews]) {
        const char *name = object_getClassName(v);
        kept += !strcmp(name, "QTMovieContentView") || !strcmp(name, "QTMovieControllerView");
    }
    printf("%s: %d archived ones kept\n", label, kept);
}

static void hit_line(const char *label, NSView *view)
{
    printf("%s hit test: in the view %d\n", label, [[view hitTest:NSMakePoint(10, 8)] isDescendantOf:view]);
}

static void settings_line(const char *label, NSArray *root)
{
    QTMovieView *view = [root count] ? [root objectAtIndex:0] : nil;
    QTTime duration = [[view movie] duration];
    printf("%s: %s, controller %d, preserves %d, editable %d, movie duration %lld/%ld, tail %s\n", label,
           view ? object_getClassName(view) : "nil", [view isControllerVisible], [view preservesAspectRatio],
           [view isEditable], duration.timeValue, duration.timeScale,
           [root count] > 1 ? [[root objectAtIndex:1] UTF8String] : "(none)");
}

static NSArray *unarchive(NSData *data)
{
    @try {
        return [NSUnarchiver unarchiveObjectWithData:data];
    } @catch (NSException *e) {
        printf("unarchive raised %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
    }
    return nil;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    EnterMovies();
    printf("versions %ld %ld\n", (long)[NSClassFromString(@"QTMovieView") version], (long)[NSClassFromString(@"QTMovie") version]);
    [FakeMovieView setVersion:1];
    [FakeMovie setVersion:1];

    QTMovieView *keyed = [[QTMovieView alloc] initWithFrame:NSMakeRect(0, 0, 200, 116)];
    [keyed addSubview:[[[FakeContent alloc] initWithFrame:NSZeroRect] autorelease]];
    [keyed addSubview:[[[FakeController alloc] initWithFrame:NSMakeRect(0, 0, 77, 16)] autorelease]];
    [NSKeyedArchiver setClassName:@"QTMovieContentView" forClass:[FakeContent class]];
    [NSKeyedArchiver setClassName:@"QTMovieControllerView" forClass:[FakeController class]];
    NSData *keyed_data = [NSKeyedArchiver archivedDataWithRootObject:keyed];
    NSView *restored = nil;
    @try {
        restored = [NSKeyedUnarchiver unarchiveObjectWithData:keyed_data];
    } @catch (NSException *e) {
        printf("keyed unarchive raised %s\n", [[e name] UTF8String]);
    }
    printf("keyed: %s\n", restored ? object_getClassName(restored) : "nil");
    if (restored) {
        subview_line("keyed subviews", restored);
        hit_line("keyed", restored);
    }

    FakeMovie *fake_movie = [[FakeMovie alloc] init];
    fake_movie->moov = [movie_bytes() retain];
    FakeMovieView *fake = [[FakeMovieView alloc] initWithFrame:NSMakeRect(0, 0, 200, 116)];
    fake->fill = [[NSColor colorWithDeviceRed:1 green:0 blue:0 alpha:1] retain];
    fake->controller = YES;
    fake->preserves = NO;
    fake->editable = YES;
    fake->movie = fake_movie;
    [fake addSubview:[[[FakeContent alloc] initWithFrame:NSZeroRect] autorelease]];
    [fake addSubview:[[[FakeController alloc] initWithFrame:NSMakeRect(0, 0, 77, 16)] autorelease]];
    [fake addSubview:[[[FakeContent alloc] initWithFrame:NSZeroRect] autorelease]];
    NSMutableData *plain = [NSMutableData data];
    NSArchiver *archiver = [[NSArchiver alloc] initForWritingWithMutableData:plain];
    [archiver encodeClassName:@"FakeMovieView" intoClassName:@"QTMovieView"];
    [archiver encodeClassName:@"FakeMovie" intoClassName:@"QTMovie"];
    [archiver encodeClassName:@"FakeContent" intoClassName:@"QTMovieContentView"];
    [archiver encodeClassName:@"FakeController" intoClassName:@"QTMovieControllerView"];
    [archiver encodeRootObject:[NSArray arrayWithObjects:fake, @"tail", nil]];
    [archiver release];
    NSArray *root = unarchive(plain);
    settings_line("non-keyed", root);
    QTMovieView *decoded = [root count] ? [root objectAtIndex:0] : nil;
    if (decoded) {
        color_line("non-keyed fill", [decoded fillColor]);
        subview_line("non-keyed subviews", decoded);
        hit_line("non-keyed", decoded);
        [decoded setControllerVisible:NO];
        [decoded setPreservesAspectRatio:YES];
        [decoded setEditable:NO];
        [decoded setFillColor:[NSColor colorWithDeviceRed:0 green:0 blue:1 alpha:1]];
        NSArray *again = unarchive([NSArchiver archivedDataWithRootObject:[NSArray arrayWithObjects:decoded, @"tail", nil]]);
        settings_line("round trip", again);
        if ([again count]) color_line("round trip fill", [[again objectAtIndex:0] fillColor]);
    }

    NSMutableData *movie_only = [NSMutableData data];
    archiver = [[NSArchiver alloc] initForWritingWithMutableData:movie_only];
    [archiver encodeClassName:@"FakeMovie" intoClassName:@"QTMovie"];
    [archiver encodeRootObject:fake_movie];
    [archiver release];
    QTMovie *alone = (QTMovie *)unarchive(movie_only);
    QTTime duration = [alone duration];
    printf("non-keyed movie: %s, duration %lld/%ld\n", alone ? object_getClassName(alone) : "nil", duration.timeValue,
           duration.timeScale);

    [fake release];
    [keyed release];
    ExitMovies();
    [pool release];
    return 0;
}
