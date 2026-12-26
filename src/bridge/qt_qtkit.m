#import <AppKit/AppKit.h>

#include "qt_texts.h"
#include "objc.h"
#include "qt_qtkit.h"

#include <math.h>
#include <pthread.h>
#include <unistd.h>

enum {
    newMovieActive = 1 << 0,
    newMovieDontResolveDataRefs = 1 << 1,
    newMovieDontAskUnresolvedDataRefs = 1 << 2,
    newMovieAsyncOK = 1 << 8,
    newMovieDontInteractWithUser = 1 << 11,
    createMovieFileDeleteCurFile = (int32_t)(1u << 31),
    createMovieFileDontCreateMovie = 1 << 30,
    flattenAddMovieToDataFork = 1 << 0,
    flattenForceMovieResourceBeforeMovieData = 1 << 6,
    kDataHCanRead = 1 << 0,
    kDataHCanWrite = 1 << 3,
    kSystemScript = -1,
    kAliasDataRef = QT_FOURCC('a', 'l', 'i', 's'),
    trackUsageInMovie = 1 << 1,
    TextMediaType = QT_FOURCC('t', 'e', 'x', 't'),
    VideoMediaType = QT_FOURCC('v', 'i', 'd', 'e'),
    SoundMediaType = QT_FOURCC('s', 'o', 'u', 'n'),
    kTrackReferenceChapterList = QT_FOURCC('c', 'h', 'a', 'p'),
    kUserDataTextCopyright = QT_FOURCC(0xa9, 'c', 'p', 'y'),
    mcTopLeftMovie = 1 << 0,
    mcNotVisible = 1 << 3,
};

#define QTKIT_STRING(name) NSString *const name = @TEXT_##name;
QTMOVIE_CONSTANTS(QTKIT_STRING)
#define QTKIT_VALUE(name, value) NSString *const name = @value;
QTMOVIE_VALUES(QTKIT_VALUE)

NSString *qtk_time_string(QTKitTime t)
{
    if (t.flags & kQTTimeIsIndefinite) return @"INDEFINITE";
    int64_t value = time_value(t), scale = t.scale > 0 ? t.scale : 1;
    const char *sign = value < 0 ? "-" : "";
    if (value < 0) value = -value;
    int64_t seconds = value / scale, units = value % scale;
    return [NSString stringWithFormat:@"%s%lld:%02lld:%02lld:%02lld.%02lld/%lld", sign, seconds / 86400, seconds / 3600 % 24,
                                      seconds / 60 % 60, seconds % 60, units, scale];
}

QTKitTime qtk_time_from_string(NSString *text)
{
    if (![text isKindOfClass:[NSString class]]) return make_time(0, 1, 0);
    if ([text isEqualToString:@"INDEFINITE"]) return make_time(0, 1, kQTTimeIsIndefinite);
    const char *s = [text UTF8String];
    int negative = *s == '-';
    if (negative) ++s;
    long long days = 0, hours = 0, minutes = 0, seconds = 0, units = 0, scale = 1;
    if (sscanf(s, "%lld:%lld:%lld:%lld.%lld/%lld", &days, &hours, &minutes, &seconds, &units, &scale) < 4 || scale <= 0)
        return make_time(0, 1, 0);
    int64_t value = (((days * 24 + hours) * 60 + minutes) * 60 + seconds) * scale + units;
    return make_time(negative ? -value : value, (int32_t)scale, 0);
}

@implementation NSValue (S32QTKit)
+ (NSValue *)valueWithQTTime:(QTKitTime)time { return [NSValue valueWithBytes:&time objCType:@encode(QTKitTime)]; }

- (QTKitTime)QTTimeValue
{
    QTKitTime t = make_time(0, 1, 0);
    if (!strcmp([self objCType], @encode(QTKitTime))) [self getValue:&t size:sizeof(t)];
    return t;
}

+ (NSValue *)valueWithQTTimeRange:(QTKitRange)range
{
    return [NSValue valueWithBytes:&range objCType:@encode(QTKitRange)];
}

- (QTKitRange)QTTimeRangeValue
{
    QTKitRange r = make_range(make_time(0, 1, 0), make_time(0, 1, 0));
    if (!strcmp([self objCType], @encode(QTKitRange))) [self getValue:&r size:sizeof(r)];
    return r;
}
@end

@interface NSCoder (S32QTKit)
- (void)encodeQTTime:(QTKitTime)time forKey:(NSString *)key;
- (QTKitTime)decodeQTTimeForKey:(NSString *)key;
- (void)encodeQTTimeRange:(QTKitRange)range forKey:(NSString *)key;
- (QTKitRange)decodeQTTimeRangeForKey:(NSString *)key;
@end

@implementation NSCoder (S32QTKit)
- (void)encodeQTTime:(QTKitTime)time forKey:(NSString *)key
{
    [self encodeObject:qtk_time_string(time) forKey:key];
}

- (QTKitTime)decodeQTTimeForKey:(NSString *)key { return qtk_time_from_string([self decodeObjectForKey:key]); }

- (void)encodeQTTimeRange:(QTKitRange)range forKey:(NSString *)key
{
    [self encodeObject:[NSString stringWithFormat:@"%@~%@", qtk_time_string(range.time), qtk_time_string(range.duration)]
                forKey:key];
}

- (QTKitRange)decodeQTTimeRangeForKey:(NSString *)key
{
    NSArray *parts = [[self decodeObjectForKey:key] componentsSeparatedByString:@"~"];
    if ([parts count] != 2) return make_range(make_time(0, 1, 0), make_time(0, 1, 0));
    return make_range(qtk_time_from_string(parts[0]), qtk_time_from_string(parts[1]));
}
@end

NSError *qtk_error(int32_t code) { return [NSError errorWithDomain:QTKitErrorDomain code:code userInfo:nil]; }

static BOOL fail(NSError **error, int32_t code)
{
    if (error) *error = qtk_error(code);
    return NO;
}

void qtk_post(id object, NSString *name, NSDictionary *info)
{
    [[NSNotificationCenter defaultCenter] postNotificationName:name object:object userInfo:info];
}

void qtk_require_full(QTMovie *movie)
{
    if ([movie s32_forPlayback])
        [NSException raise:QTDisallowedForInitializationPurposeException
                    format:@"not allowed for a movie opened for playback only"];
}

void qtk_require_editable(QTMovie *movie)
{
    qtk_require_full(movie);
    if (![movie s32_isEditable]) [NSException raise:QTMovieUneditableException format:@"the movie is not editable"];
}

NSDate *qtk_mac_date(uint32_t seconds) { return [NSDate dateWithTimeIntervalSince1970:(double)seconds - 2082844800.0]; }

NSString *qtk_user_text(uint32_t userdata, uint32_t type, int text)
{
    if (!userdata) return nil;
    uint32_t h = s32_handle_new(0, 0);
    const uint32_t args[] = {userdata, h, type, 1, 0};
    int32_t err = (int32_t)qt_toolbox(text ? "_GetUserDataText" : "_GetUserData", args, text ? 5 : 4);
    NSString *result = nil;
    if (!err && s32_handle_size(h)) {
        result = [[[NSString alloc] initWithBytes:qt_handle_data(h) length:s32_handle_size(h)
                                         encoding:NSMacOSRomanStringEncoding] autorelease];
    }
    s32_handle_dispose(h);
    return result;
}

void qtk_set_user_text(uint32_t userdata, uint32_t type, int text, NSString *value)
{
    if (!userdata) return;
    const uint32_t remove[] = {userdata, type, 1, 0};
    for (int k = 0; k < 64 && !(int32_t)qt_toolbox(text ? "_RemoveUserDataText" : "_RemoveUserData", remove, text ? 4 : 3);
         ++k) {
    }
    if (![value isKindOfClass:[NSString class]] || ![value length]) return;
    NSData *bytes = [value dataUsingEncoding:NSMacOSRomanStringEncoding allowLossyConversion:YES];
    uint32_t h = qt_handle_from([bytes bytes], (uint32_t)[bytes length]);
    const uint32_t add[] = {userdata, h, type, 1, 0};
    qt_toolbox(text ? "_AddUserDataText" : "_AddUserData", add, text ? 5 : 3);
    s32_handle_dispose(h);
}

static pthread_mutex_t objects_lock = PTHREAD_MUTEX_INITIALIZER;
static CFMutableDictionaryRef movie_objects;
static CFRunLoopTimerRef idle_timer;

static void idle_movies(CFRunLoopTimerRef timer, void *info)
{
    pthread_mutex_lock(&objects_lock);
    CFIndex count = movie_objects ? CFDictionaryGetCount(movie_objects) : 0;
    const void **values = malloc(sizeof(void *) * (size_t)(count + 1));
    if (count) CFDictionaryGetKeysAndValues(movie_objects, NULL, values);
    NSMutableArray *list = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
    for (CFIndex k = 0; k < count; ++k) [list addObject:(__bridge id)values[k]];
    free(values);
    pthread_mutex_unlock(&objects_lock);
    for (QTMovie *movie in list) [movie s32_idle];
}

void qtk_start_idling(void)
{
    if (idle_timer) return;
    idle_timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 1.0 / 60, 1.0 / 60, 0, 0, idle_movies, NULL);
    CFRunLoopAddTimer(CFRunLoopGetMain(), idle_timer, kCFRunLoopCommonModes);
}

static void remember_object(uint32_t movie, QTMovie *object)
{
    pthread_mutex_lock(&objects_lock);
    if (!movie_objects) movie_objects = CFDictionaryCreateMutable(NULL, 0, NULL, NULL);
    CFDictionarySetValue(movie_objects, (const void *)(uintptr_t)movie, (__bridge const void *)object);
    pthread_mutex_unlock(&objects_lock);
}

static void forget_object(uint32_t movie, QTMovie *object)
{
    pthread_mutex_lock(&objects_lock);
    if (movie_objects &&
        CFDictionaryGetValue(movie_objects, (const void *)(uintptr_t)movie) == (__bridge const void *)object)
        CFDictionaryRemoveValue(movie_objects, (const void *)(uintptr_t)movie);
    pthread_mutex_unlock(&objects_lock);
}

QTMovie *qtk_movie_object(uint32_t movie)
{
    pthread_mutex_lock(&objects_lock);
    QTMovie *found = movie_objects ? (__bridge QTMovie *)CFDictionaryGetValue(movie_objects, (const void *)(uintptr_t)movie)
                                   : nil;
    [[found retain] autorelease];
    pthread_mutex_unlock(&objects_lock);
    if (found) return found;
    return [[[QTMovie alloc] initWithQuickTimeMovie:movie disposeWhenDone:NO error:NULL] autorelease];
}

static BOOL flag(NSDictionary *attributes, NSString *key, BOOL fallback)
{
    id value = [attributes objectForKey:key];
    return [value respondsToSelector:@selector(boolValue)] ? [value boolValue] : fallback;
}

static NSSet *opening_keys(void)
{
    static NSSet *keys;
    if (!keys) {
        keys = [[NSSet alloc] initWithObjects:QTMovieFileNameAttribute, QTMovieURLAttribute, QTMovieDataAttribute,
                                              QTMoviePasteboardAttribute, QTMovieDataReferenceAttribute,
                                              QTMovieFileOffsetAttribute, QTMovieOpenAsyncOKAttribute,
                                              QTMovieOpenAsyncRequiredAttribute, QTMovieDontInteractWithUserAttribute,
                                              QTMovieResolveDataRefsAttribute, QTMovieAskUnresolvedDataRefsAttribute,
                                              QTMovieOpenForPlaybackAttribute, QTMovieEditableAttribute, nil];
    }
    return keys;
}

static int16_t opening_flags(NSDictionary *attributes)
{
    int16_t flags = newMovieActive;
    if (!flag(attributes, QTMovieResolveDataRefsAttribute, YES)) flags |= newMovieDontResolveDataRefs;
    if (!flag(attributes, QTMovieAskUnresolvedDataRefsAttribute, YES)) flags |= newMovieDontAskUnresolvedDataRefs;
    if (flag(attributes, QTMovieOpenAsyncOKAttribute, NO)) flags |= newMovieAsyncOK;
    if (flag(attributes, QTMovieDontInteractWithUserAttribute, NO)) flags |= newMovieDontInteractWithUser;
    return flags;
}

static int32_t movie_from_bytes(NSData *data, uint32_t *movie, uint32_t *handle)
{
    if (![data isKindOfClass:[NSData class]] || ![data length]) return paramErr;
    uint32_t h = qt_handle_from([data bytes], (uint32_t)[data length]);
    uint8_t reference[4];
    memcpy(reference, &h, 4);
    int32_t err = qt_movie_from_memory([data bytes], (uint32_t)[data length], HandleDataHandlerSubType, reference, 4, 1,
                                       movie);
    if (err) s32_handle_dispose(h);
    else *handle = h;
    return err;
}

static int32_t movie_from_path(NSString *path, NSDictionary *attributes, uint32_t *movie)
{
    if (![path isKindOfClass:[NSString class]]) return paramErr;
    const char *file = [path fileSystemRepresentation];
    long long offset = [[attributes objectForKey:QTMovieFileOffsetAttribute] longLongValue];
    if (!offset) return qt_movie_from_file(file, 0, NULL, 0, opening_flags(attributes), movie);
    NSData *all = [NSData dataWithContentsOfFile:path];
    if (!all || offset < 0 || (unsigned long long)offset >= [all length]) return fnfErr;
    uint32_t size = 0;
    uint8_t *alias = qt_alias_record(file, &size);
    int32_t err = qt_movie_from_memory((const uint8_t *)[all bytes] + offset, (uint32_t)([all length] - (NSUInteger)offset),
                                       kAliasDataRef, alias, size, opening_flags(attributes), movie);
    free(alias);
    return err;
}

static int32_t movie_from_reference(QTDataReference *reference, NSDictionary *attributes, uint32_t *movie)
{
    if (![reference isKindOfClass:[QTDataReference class]]) return paramErr;
    uint32_t out = gcalloc(1, 8);
    const uint32_t args[] = {out, (uint32_t)(int32_t)opening_flags(attributes), out + 4, [reference dataRef],
                             qtk_fourcc_code([reference dataRefType])};
    int32_t err = (int32_t)qt_toolbox("_NewMovieFromDataRef", args, 5);
    *movie = gr32(out);
    gfree(out);
    return err ? err : *movie ? noErr : invalidMovie;
}

static int32_t open_movie(NSDictionary *attributes, uint32_t *movie, uint32_t *handle, QTDataReference **reference)
{
    id value;
    if ((value = [attributes objectForKey:QTMovieFileNameAttribute])) return movie_from_path(value, attributes, movie);
    if ((value = [attributes objectForKey:QTMovieURLAttribute])) {
        if (![value isKindOfClass:[NSURL class]] || ![value isFileURL]) return couldNotResolveDataRef;
        return movie_from_path([value path], attributes, movie);
    }
    if ((value = [attributes objectForKey:QTMovieDataAttribute])) return movie_from_bytes(value, movie, handle);
    if ((value = [attributes objectForKey:QTMoviePasteboardAttribute])) {
        if (![value isKindOfClass:[NSPasteboard class]]) return paramErr;
        NSData *data = [value dataForType:QTMoviePasteboardType];
        return data ? movie_from_bytes(data, movie, handle) : noMovieFound;
    }
    if ((value = [attributes objectForKey:QTMovieDataReferenceAttribute])) {
        *reference = value;
        return movie_from_reference(value, attributes, movie);
    }
    *movie = qt_movie_new(1)->handle;
    return noErr;
}

static int has_media(struct qt_movie *m, int visual)
{
    for (int k = 0; m && k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        if (t->enabled && t->media && (visual ? qt_media_visual(t->media->type) : qt_media_audible(t->media->type)))
            return 1;
    }
    return 0;
}

static int has_media_type(struct qt_movie *m, const uint32_t *types, int count)
{
    for (int k = 0; m && k < m->ntracks; ++k) {
        for (int j = 0; j < count; ++j) {
            if (m->tracks[k]->media && m->tracks[k]->media->type == types[j]) return 1;
        }
    }
    return 0;
}

static NSSize natural_size(struct qt_movie *m)
{
    int32_t bounds[4] = {0, 0, 0, 0};
    if (m) qt_movie_natural_bounds(m, bounds);
    return NSMakeSize((bounds[2] - bounds[0]) / 65536.0, (bounds[3] - bounds[1]) / 65536.0);
}

static NSSize current_size(uint32_t movie)
{
    uint32_t rect = gcalloc(1, 8);
    const uint32_t args[] = {movie, rect};
    qt_toolbox("_GetMovieBox", args, 2);
    NSSize size = NSMakeSize((int16_t)gr16(rect + 6) - (int16_t)gr16(rect + 2), (int16_t)gr16(rect + 4) - (int16_t)gr16(rect));
    gfree(rect);
    return size;
}

static void set_current_size(uint32_t movie, NSSize size)
{
    uint32_t rect = gcalloc(1, 8);
    const uint32_t get[] = {movie, rect};
    qt_toolbox("_GetMovieBox", get, 2);
    gw16(rect + 4, (uint16_t)((int16_t)gr16(rect) + (int16_t)lround(size.height)));
    gw16(rect + 6, (uint16_t)((int16_t)gr16(rect + 2) + (int16_t)lround(size.width)));
    qt_toolbox("_SetMovieBox", get, 2);
    gfree(rect);
}

static QTKitTime movie_time(struct qt_movie *m, int64_t value) { return make_time(value, m ? m->scale : 600, 0); }

static struct qt_track *chapter_track(struct qt_movie *m, struct qt_track **owner)
{
    for (int k = 0; m && k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        for (int r = 0; r < t->ntrefs; ++r) {
            if (t->trefs[r].type != kTrackReferenceChapterList) continue;
            for (int i = 0; i < t->trefs[r].count; ++i) {
                for (int j = 0; j < m->ntracks; ++j) {
                    if (m->tracks[j]->id == t->trefs[r].ids[i] && m->tracks[j]->media) {
                        if (owner) *owner = t;
                        return m->tracks[j];
                    }
                }
            }
        }
    }
    return NULL;
}

static NSArray *read_chapters(struct qt_movie *m)
{
    NSMutableArray *chapters = [NSMutableArray array];
    struct qt_track *t = chapter_track(m, NULL);
    if (!t) return chapters;
    struct qt_media *md = t->media;
    int64_t offset = 0;
    for (int k = 0; k < t->nedits; ++k) {
        if (t->edits[k].media_time >= 0) break;
        offset += t->edits[k].duration;
    }
    for (int k = 0; k < md->nruns; ++k) {
        const struct qt_run *r = &md->runs[k];
        for (uint32_t i = 0; i < r->count; ++i) {
            uint8_t *bytes = malloc(r->size ? r->size : 1);
            NSString *name = @"";
            if (r->size >= 2 && !qt_media_read(md, r->dref, r->offset + (int64_t)i * r->size, bytes, r->size)) {
                uint32_t length = (uint32_t)(bytes[0] << 8 | bytes[1]);
                if (length > r->size - 2) length = r->size - 2;
                NSStringEncoding encoding = length >= 2 && bytes[2] == 0xfe && bytes[3] == 0xff
                                                ? NSUTF16BigEndianStringEncoding
                                                : NSMacOSRomanStringEncoding;
                name = [[[NSString alloc] initWithBytes:bytes + 2 length:length encoding:encoding] autorelease];
                if (!name) name = @"";
            }
            free(bytes);
            int64_t start = offset + qt_rescale(r->start + (int64_t)i * r->duration, md->scale, m->scale);
            [chapters addObject:[NSDictionary dictionaryWithObjectsAndKeys:name, QTMovieChapterName,
                                                                           [NSValue valueWithQTTime:movie_time(m, start)],
                                                                           QTMovieChapterStartTime, nil]];
        }
    }
    return chapters;
}

static uint32_t text_description(void)
{
    uint32_t h = s32_handle_new(60, 1);
    uint32_t d = gr32(h);
    gw32(d, 60);
    gw32(d + 4, TextMediaType);
    gw16(d + 14, 1);
    return h;
}

@implementation QTMovie
+ (void)initialize
{
    if (self == [QTMovie class]) [self setVersion:1];
}

- (id)s32_initWithMovie:(uint32_t)movie owns:(BOOL)owns
{
    if (!(self = [super init])) return nil;
    _movie = movie;
    _owns = owns;
    _idling = YES;
    _attributes = [[NSMutableDictionary alloc] init];
    [_attributes setObject:[NSValue valueWithSize:natural_size(qt_movie_of(movie))] forKey:@"s32.naturalSize"];
    remember_object(movie, self);
    return self;
}

- (id)init { return [self initWithAttributes:[NSDictionary dictionary] error:NULL]; }

- (id)initWithAttributes:(NSDictionary *)attributes error:(NSError **)error
{
    if (attributes && ![attributes isKindOfClass:[NSDictionary class]]) attributes = nil;
    uint32_t movie = 0, handle = 0;
    QTDataReference *reference = nil;
    int32_t err = open_movie(attributes, &movie, &handle, &reference);
    if (err || !qt_movie_of(movie)) {
        fail(error, err ? err : invalidMovie);
        [self release];
        return nil;
    }
    if (!(self = [self s32_initWithMovie:movie owns:YES])) return nil;
    _data = handle;
    _reference = [reference retain];
    id file = [attributes objectForKey:QTMovieFileNameAttribute], url = [attributes objectForKey:QTMovieURLAttribute];
    if (!file && [url isKindOfClass:[NSURL class]]) file = [url path];
    if ([file isKindOfClass:[NSString class]]) _imported = [file copy];
    _forPlayback = flag(attributes, QTMovieOpenForPlaybackAttribute, NO);
    BOOL located = NO;
    for (NSString *key in @[QTMovieFileNameAttribute, QTMovieURLAttribute, QTMovieDataAttribute, QTMoviePasteboardAttribute,
                            QTMovieDataReferenceAttribute])
        located |= [attributes objectForKey:key] != nil;
    _editable = flag(attributes, QTMovieEditableAttribute, !located);
    for (NSString *key in attributes) {
        if (![opening_keys() containsObject:key]) [self setAttribute:[attributes objectForKey:key] forKey:key];
    }
    if (flag(attributes, QTMovieOpenAsyncOKAttribute, NO) || flag(attributes, QTMovieOpenAsyncRequiredAttribute, NO))
        [self performSelector:@selector(s32_announceLoaded) withObject:nil afterDelay:0];
    return self;
}

- (void)s32_announceLoaded
{
    qtk_post(self, QTMovieLoadStateDidChangeNotification, nil);
}

+ (id)movieWithAttributes:(NSDictionary *)attributes error:(NSError **)error
{
    return [[[self alloc] initWithAttributes:attributes error:error] autorelease];
}

- (id)initWithQuickTimeMovie:(uint32_t)movie disposeWhenDone:(BOOL)dispose error:(NSError **)error
{
    if (!qt_movie_of(movie)) {
        fail(error, invalidMovie);
        [self release];
        return nil;
    }
    return [self s32_initWithMovie:movie owns:dispose];
}

+ (id)movie { return [[[self alloc] init] autorelease]; }

+ (id)movieWithQuickTimeMovie:(uint32_t)movie disposeWhenDone:(BOOL)dispose error:(NSError **)error
{
    return [[[self alloc] initWithQuickTimeMovie:movie disposeWhenDone:dispose error:error] autorelease];
}

static id locate(QTMovie *self, NSString *key, id value, NSError **error)
{
    if (!value) {
        fail(error, paramErr);
        [self release];
        return nil;
    }
    return [self initWithAttributes:[NSDictionary dictionaryWithObject:value forKey:key] error:error];
}

- (id)initWithFile:(NSString *)fileName error:(NSError **)error
{
    return locate(self, QTMovieFileNameAttribute, fileName, error);
}

- (id)initWithURL:(NSURL *)url error:(NSError **)error { return locate(self, QTMovieURLAttribute, url, error); }

- (id)initWithData:(NSData *)data error:(NSError **)error { return locate(self, QTMovieDataAttribute, data, error); }

- (id)initWithPasteboard:(NSPasteboard *)pasteboard error:(NSError **)error
{
    return locate(self, QTMoviePasteboardAttribute, pasteboard, error);
}

- (id)initWithDataReference:(QTDataReference *)dataReference error:(NSError **)error
{
    return locate(self, QTMovieDataReferenceAttribute, dataReference, error);
}

+ (id)movieWithFile:(NSString *)fileName error:(NSError **)error
{
    return [[[self alloc] initWithFile:fileName error:error] autorelease];
}

+ (id)movieWithURL:(NSURL *)url error:(NSError **)error { return [[[self alloc] initWithURL:url error:error] autorelease]; }

+ (id)movieWithData:(NSData *)data error:(NSError **)error
{
    return [[[self alloc] initWithData:data error:error] autorelease];
}

+ (id)movieWithPasteboard:(NSPasteboard *)pasteboard error:(NSError **)error
{
    return [[[self alloc] initWithPasteboard:pasteboard error:error] autorelease];
}

+ (id)movieWithDataReference:(QTDataReference *)dataReference error:(NSError **)error
{
    return [[[self alloc] initWithDataReference:dataReference error:error] autorelease];
}

+ (id)movieNamed:(NSString *)name error:(NSError **)error
{
    NSBundle *bundle = [NSBundle mainBundle];
    NSString *path = [name isKindOfClass:[NSString class]] ? [bundle pathForResource:name ofType:nil] : nil;
    if (!path && [name isKindOfClass:[NSString class]]) path = [bundle pathForResource:name ofType:@"mov"];
    if (!path) {
        fail(error, fnfErr);
        return nil;
    }
    return [self movieWithFile:path error:error];
}

- (id)initWithMovie:(QTMovie *)movie timeRange:(QTKitRange)range error:(NSError **)error
{
    struct qt_movie *src = qt_movie_of([movie quickTimeMovie]);
    if (!src) {
        fail(error, invalidMovie);
        [self release];
        return nil;
    }
    struct qt_movie *m = qt_movie_new(1);
    m->scale = src->scale;
    const uint32_t settings[] = {src->handle, m->handle};
    qt_toolbox("_CopyMovieSettings", settings, 2);
    const uint32_t args[] = {src->handle, m->handle, (uint32_t)time_in_scale(range.time, src->scale),
                             (uint32_t)time_in_scale(range.duration, src->scale), 0};
    int32_t err = (int32_t)qt_toolbox("_InsertMovieSegment", args, 5);
    if (err) {
        qt_movie_dispose(m);
        fail(error, err);
        [self release];
        return nil;
    }
    if ((self = [self s32_initWithMovie:m->handle owns:YES])) _editable = YES;
    return self;
}

- (id)movieWithTimeRange:(QTKitRange)range error:(NSError **)error
{
    qtk_require_full(self);
    return [[[[self class] alloc] initWithMovie:self timeRange:range error:error] autorelease];
}

static int32_t create_storage(NSString *path, uint32_t *storage, uint32_t *movie, int32_t extra)
{
    uint32_t ref = qt_dataref_for_path([path fileSystemRepresentation]);
    uint32_t out = gcalloc(1, 8);
    const uint32_t args[] = {ref, kAliasDataRef, QT_FOURCC('T', 'V', 'O', 'D'), (uint32_t)kSystemScript,
                             (uint32_t)(createMovieFileDeleteCurFile | extra), out, movie ? out + 4 : 0};
    int32_t err = (int32_t)qt_toolbox("_CreateMovieStorage", args, 7);
    *storage = gr32(out);
    if (movie) *movie = gr32(out + 4);
    gfree(out);
    s32_handle_dispose(ref);
    return err;
}

- (id)initToWritableFile:(NSString *)filename error:(NSError **)error
{
    uint32_t storage = 0, movie = 0;
    int32_t err = [filename isKindOfClass:[NSString class]] ? create_storage(filename, &storage, &movie, 0) : paramErr;
    if (err || !qt_movie_of(movie)) {
        fail(error, err ? err : invalidMovie);
        [self release];
        return nil;
    }
    if ((self = [self s32_initWithMovie:movie owns:YES])) {
        _storage = storage;
        _editable = YES;
    }
    return self;
}

- (id)initToWritableData:(NSMutableData *)data error:(NSError **)error
{
    if (![data isKindOfClass:[NSMutableData class]]) {
        fail(error, paramErr);
        [self release];
        return nil;
    }
    if ((self = [self s32_initWithMovie:qt_movie_new(1)->handle owns:YES])) {
        _target = [data retain];
        _editable = YES;
    }
    return self;
}

- (id)initToWritableDataReference:(QTDataReference *)dataReference error:(NSError **)error
{
    NSString *type = [dataReference isKindOfClass:[QTDataReference class]] ? [dataReference dataRefType] : nil;
    char path[PATH_MAX];
    if ([type isEqualToString:QTDataReferenceTypeFile] &&
        qt_dataref_path([dataReference dataRef], kAliasDataRef, path, sizeof(path)))
        return [self initToWritableFile:[NSString stringWithUTF8String:path] error:error];
    if ([type isEqualToString:QTDataReferenceTypeHandle])
        return [self initToWritableData:[NSMutableData data] error:error];
    fail(error, paramErr);
    [self release];
    return nil;
}

- (void)invalidate
{
    if (_invalid) return;
    _invalid = YES;
    if (_controller) qt_movie_controller_dispose(_controller);
    _controller = 0;
    if (_storage) {
        const uint32_t args[] = {_storage};
        qt_toolbox("_CloseMovieStorage", args, 1);
    }
    _storage = 0;
    forget_object(_movie, self);
    struct qt_movie *m = qt_movie_of(_movie);
    if (_owns && m) qt_movie_dispose(m);
    _movie = 0;
}

+ (BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard
{
    return [pasteboard isKindOfClass:[NSPasteboard class]] &&
           [pasteboard availableTypeFromArray:[NSArray arrayWithObject:QTMoviePasteboardType]] != nil;
}

+ (BOOL)canInitWithFile:(NSString *)fileName
{
    return [fileName isKindOfClass:[NSString class]] && qt_path_is_movie([fileName fileSystemRepresentation]);
}

+ (BOOL)canInitWithURL:(NSURL *)url
{
    return [url isKindOfClass:[NSURL class]] && [url isFileURL] && [self canInitWithFile:[url path]];
}

+ (BOOL)canInitWithDataReference:(QTDataReference *)dataReference
{
    if (![dataReference isKindOfClass:[QTDataReference class]]) return NO;
    char path[PATH_MAX];
    uint32_t type = qtk_fourcc_code([dataReference dataRefType]);
    if (type != HandleDataHandlerSubType)
        return qt_dataref_path([dataReference dataRef], type, path, sizeof(path)) && qt_path_is_movie(path);
    uint32_t referenced = s32_handle_size([dataReference dataRef]) >= 4 ? gr32(gr32([dataReference dataRef])) : 0;
    const uint8_t *bytes = qt_handle_data(referenced);
    uint32_t size = referenced ? s32_handle_size(referenced) : 0;
    return bytes && size >= 8 &&
           (qt_be32(bytes + 4) == QT_FOURCC('m', 'o', 'o', 'v') || qt_be32(bytes + 4) == QT_FOURCC('m', 'd', 'a', 't') ||
            qt_be32(bytes + 4) == QT_FOURCC('f', 't', 'y', 'p') || qt_be32(bytes + 4) == QT_FOURCC('w', 'i', 'd', 'e'));
}

+ (NSArray *)movieFileTypes:(NSUInteger)types
{
    NSMutableArray *list = [NSMutableArray arrayWithObjects:@"mov", @"qt", @"mqv", NSFileTypeForHFSTypeCode(QT_FOURCC('M', 'o', 'o', 'V')), nil];
    if (types & 2) {
        [list addObjectsFromArray:@[ @"mp4", @"m4v", @"m4a", @"3gp", @"3g2", @"mp3", @"wav", @"aif", @"aiff", @"aifc", @"caf", @"avi",
                                     @"dv", @"dif", @"mpg", @"mpeg" ]];
        static const uint32_t codes[] = {QT_FOURCC('W', 'A', 'V', 'E'), QT_FOURCC('A', 'I', 'F', 'F'), QT_FOURCC('A', 'I', 'F', 'C'),
                                         QT_FOURCC('m', 'p', 'g', '4'), QT_FOURCC('M', 'P', '3', ' '), QT_FOURCC('V', 'f', 'W', ' '),
                                         QT_FOURCC('d', 'v', 'c', '!'), QT_FOURCC('M', 'P', 'E', 'G')};
        for (size_t k = 0; k < sizeof(codes) / sizeof(codes[0]); ++k) [list addObject:NSFileTypeForHFSTypeCode(codes[k])];
    }
    return list;
}

+ (NSArray *)movieUnfilteredFileTypes { return [self movieFileTypes:0xffff]; }
+ (NSArray *)movieUnfilteredPasteboardTypes { return [NSArray arrayWithObject:QTMoviePasteboardType]; }
+ (NSArray *)movieTypesWithOptions:(NSUInteger)types { return [NSArray arrayWithObject:@"com.apple.quicktime-movie"]; }

- (void)dealloc
{
    [NSObject cancelPreviousPerformRequestsWithTarget:self];
    [self invalidate];
    if (_data) s32_handle_dispose(_data);
    [_attributes release];
    [_target release];
    [_reference release];
    [_imported release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone
{
    struct qt_movie *m = qt_movie_of(_movie);
    struct qt_movie *copy = m ? qt_movie_copy(m) : qt_movie_new(1);
    QTMovie *result = [[[self class] allocWithZone:zone] initWithQuickTimeMovie:copy->handle disposeWhenDone:YES error:NULL];
    [result->_attributes addEntriesFromDictionary:_attributes];
    result->_editable = _editable;
    return result;
}

- (id)initWithCoder:(NSCoder *)coder
{
    NSData *data = [coder allowsKeyedCoding] ? [coder decodeObjectForKey:@"kCoderMovie"] : [coder decodeObject];
    uint32_t movie = 0;
    if (![data isKindOfClass:[NSData class]] || ![data length] ||
        qt_movie_from_memory([data bytes], (uint32_t)[data length], 0, NULL, 0, 1, &movie))
        movie = qt_movie_new(1)->handle;
    return [self s32_initWithMovie:movie owns:YES];
}

- (void)encodeWithCoder:(NSCoder *)coder
{
    struct qt_movie *m = qt_movie_of(_movie);
    NSData *data = [NSData data];
    if (m) {
        uint32_t size;
        uint8_t *bytes = qt_movie_serialize(m, &size);
        data = [NSData dataWithBytes:bytes length:size];
        free(bytes);
    }
    if ([coder allowsKeyedCoding]) [coder encodeObject:data forKey:@"kCoderMovie"];
    else [coder encodeObject:data];
}

- (void)s32_idle
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m || !_idling || _invalid) return;
    int32_t rate = qt_timebase_rate(m->timebase);
    if (!rate) return;
    qt_playback_task(m);
    int64_t now = qt_timebase_value(m->timebase, m->scale), start = qt_movie_first(m), end = qt_movie_last(m);
    int done = rate > 0 ? now >= end : now <= start;
    if (!done) return;
    if (_loops) {
        qt_timebase_set_value(m->timebase, rate > 0 ? start : end, m->scale);
    } else if (_palindrome) {
        qt_timebase_set_rate(m->timebase, -rate);
    } else {
        [self setRate:0];
        qtk_post(self, QTMovieDidEndNotification, nil);
    }
}

- (BOOL)s32_isEditable { return _editable; }
- (BOOL)s32_forPlayback { return _forPlayback; }

- (void)s32_edited
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m) return;
    NSSize before = [[_attributes objectForKey:@"s32.naturalSize"] sizeValue], after = natural_size(m);
    [_attributes setObject:[NSValue valueWithSize:after] forKey:@"s32.naturalSize"];
    if (_controller) {
        const uint32_t args[] = {_controller, _movie};
        qt_toolbox("_MCMovieChanged", args, 2);
    }
    qtk_post(self, QTMovieEditedNotification, nil);
    if (!NSEqualSizes(before, after)) {
        qtk_post(self, QTMovieNaturalSizeDidChangeNotification, nil);
        qtk_post(self, QTMovieSizeDidChangeNotification, nil);
    }
}

- (uint32_t)quickTimeMovie
{
    qtk_require_full(self);
    return _movie;
}

- (uint32_t)quickTimeMovieController
{
    qtk_require_full(self);
    if (!_controller && qt_movie_of(_movie)) _controller = qt_movie_controller_new(_movie, NULL, mcTopLeftMovie | mcNotVisible);
    return _controller;
}

- (QTKitTime)duration
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m ? make_time(qt_movie_duration(m), m->scale, 0) : make_time(0, 600, 0);
}

- (QTKitTime)currentTime
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m ? make_time(qt_timebase_value(m->timebase, m->scale), m->scale, 0) : make_time(0, 600, 0);
}

static void jump(QTMovie *self, struct qt_movie *m, int64_t value, int32_t scale)
{
    qt_timebase_set_value(m->timebase, value, scale);
    qtk_post(self, QTMovieTimeDidChangeNotification, nil);
}

- (void)setCurrentTime:(QTKitTime)time
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (m && time.scale > 0 && !(time.flags & kQTTimeIsIndefinite)) jump(self, m, time_value(time), time.scale);
}

- (float)rate
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m ? qt_timebase_rate(m->timebase) / 65536.0f : 0;
}

- (void)setRate:(float)rate
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m) return;
    int32_t fixed = qt_movie_duration(m) > 0 ? (int32_t)lroundf(rate * 65536.0f) : 0;
    if (qt_timebase_rate(m->timebase) == fixed) return;
    qt_timebase_set_rate(m->timebase, fixed);
    qt_playback_changed(m);
    if (fixed) qtk_start_idling();
    qtk_post(self, QTMovieRateDidChangeNotification,
             [NSDictionary dictionaryWithObject:[NSNumber numberWithFloat:fixed / 65536.0f]
                                         forKey:QTMovieRateDidChangeNotificationParameter]);
}

- (float)volume
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m ? m->gain : 0;
}

- (void)setVolume:(float)volume
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m) return;
    float before = m->gain;
    qt_movie_set_gain(m, volume);
    if (m->gain == before) return;
    qtk_post(self, QTMovieVolumeDidChangeNotification, nil);
}

- (BOOL)muted
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m && m->mute;
}

- (void)setMuted:(BOOL)muted
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m || (m->mute != 0) == (muted != 0)) return;
    m->mute = muted != 0;
    qtk_post(self, QTMovieVolumeDidChangeNotification, nil);
}

- (void)autoplay { [self play]; }

- (void)play
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (m) [self setRate:(m->preferred_rate ? m->preferred_rate : 0x10000) / 65536.0f];
}

- (void)stop { [self setRate:0]; }

- (void)gotoBeginning
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (m) jump(self, m, qt_movie_first(m), m->scale);
}

- (void)gotoEnd
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (m) jump(self, m, qt_movie_last(m), m->scale);
}

- (void)gotoPosterTime
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (m) jump(self, m, m->poster, m->scale);
}

- (void)gotoNextSelectionPoint
{
    qtk_require_full(self);
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m) return;
    int64_t now = qt_timebase_value(m->timebase, m->scale), start = m->selection_time,
            end = (int64_t)m->selection_time + m->selection_duration;
    if (now < start) jump(self, m, start, m->scale);
    else if (now < end) jump(self, m, end, m->scale);
}

- (void)gotoPreviousSelectionPoint
{
    qtk_require_full(self);
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m) return;
    int64_t now = qt_timebase_value(m->timebase, m->scale), start = m->selection_time,
            end = (int64_t)m->selection_time + m->selection_duration;
    if (now > end) jump(self, m, end, m->scale);
    else if (now > start) jump(self, m, start, m->scale);
}

static void step(QTMovie *self, uint32_t movie, int forward)
{
    struct qt_movie *m = qt_movie_of(movie);
    if (!m) return;
    [self setRate:0];
    int64_t now = qt_timebase_value(m->timebase, m->scale);
    jump(self, m, qt_movie_step(m, now, forward), m->scale);
}

- (void)stepForward { step(self, _movie, 1); }
- (void)stepBackward { step(self, _movie, 0); }

- (void)setSelection:(QTKitRange)selection
{
    qtk_require_full(self);
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m) return;
    const uint32_t args[] = {_movie, (uint32_t)time_in_scale(selection.time, m->scale),
                             (uint32_t)time_in_scale(selection.duration, m->scale)};
    qt_toolbox("_SetMovieSelection", args, 3);
    qtk_post(self, QTMovieSelectionDidChangeNotification, nil);
}

- (QTKitTime)selectionStart
{
    qtk_require_full(self);
    struct qt_movie *m = qt_movie_of(_movie);
    return movie_time(m, m ? m->selection_time : 0);
}

- (QTKitTime)selectionDuration
{
    qtk_require_full(self);
    struct qt_movie *m = qt_movie_of(_movie);
    return movie_time(m, m ? m->selection_duration : 0);
}

- (QTKitTime)selectionEnd
{
    qtk_require_full(self);
    struct qt_movie *m = qt_movie_of(_movie);
    return movie_time(m, m ? (int64_t)m->selection_time + m->selection_duration : 0);
}

static int32_t scale_of(uint32_t movie)
{
    struct qt_movie *m = qt_movie_of(movie);
    return m ? m->scale : 600;
}

- (void)replaceSelectionWithSelectionFromMovie:(id)movie
{
    qtk_require_editable(self);
    uint32_t src = [movie respondsToSelector:@selector(quickTimeMovie)] ? [movie quickTimeMovie] : 0;
    if (!qt_movie_of(src)) return;
    uint32_t scrap = qt_toolbox("_CopyMovieSelection", &src, 1);
    if (!scrap) return;
    const uint32_t args[] = {_movie, scrap};
    qt_toolbox("_PasteMovieSelection", args, 2);
    qt_toolbox("_DisposeMovie", &scrap, 1);
    [self s32_edited];
}

- (void)appendSelectionFromMovie:(id)movie
{
    qtk_require_editable(self);
    struct qt_movie *src = qt_movie_of([movie respondsToSelector:@selector(quickTimeMovie)] ? [movie quickTimeMovie] : 0);
    struct qt_movie *m = qt_movie_of(_movie);
    if (!src || !m) return;
    const uint32_t args[] = {src->handle, _movie, (uint32_t)src->selection_time, (uint32_t)src->selection_duration,
                             (uint32_t)qt_movie_duration(m)};
    qt_toolbox("_InsertMovieSegment", args, 5);
    [self s32_edited];
}

- (void)insertSegmentOfMovie:(QTMovie *)movie timeRange:(QTKitRange)range atTime:(QTKitTime)time
{
    qtk_require_editable(self);
    uint32_t src = [movie respondsToSelector:@selector(quickTimeMovie)] ? [movie quickTimeMovie] : 0;
    if (!qt_movie_of(src) || !qt_movie_of(_movie)) return;
    const uint32_t args[] = {src, _movie, (uint32_t)time_in_scale(range.time, scale_of(src)),
                             (uint32_t)time_in_scale(range.duration, scale_of(src)),
                             (uint32_t)time_in_scale(time, scale_of(_movie))};
    qt_toolbox("_InsertMovieSegment", args, 5);
    [self s32_edited];
}

- (void)insertSegmentOfMovie:(QTMovie *)movie fromRange:(QTKitRange)srcRange scaledToRange:(QTKitRange)dstRange
{
    qtk_require_editable(self);
    uint32_t src = [movie respondsToSelector:@selector(quickTimeMovie)] ? [movie quickTimeMovie] : 0;
    if (!qt_movie_of(src) || !qt_movie_of(_movie)) return;
    int32_t scale = scale_of(_movie), at = time_in_scale(dstRange.time, scale);
    const uint32_t args[] = {src, _movie, (uint32_t)time_in_scale(srcRange.time, scale_of(src)),
                             (uint32_t)time_in_scale(srcRange.duration, scale_of(src)), (uint32_t)at};
    if (!qt_toolbox("_InsertMovieSegment", args, 5)) {
        const uint32_t scaled[] = {_movie, (uint32_t)at, (uint32_t)time_in_scale(srcRange.duration, scale),
                                   (uint32_t)time_in_scale(dstRange.duration, scale)};
        qt_toolbox("_ScaleMovieSegment", scaled, 4);
    }
    [self s32_edited];
}

- (void)insertEmptySegmentAt:(QTKitRange)range
{
    qtk_require_editable(self);
    const uint32_t args[] = {_movie, (uint32_t)time_in_scale(range.time, scale_of(_movie)),
                             (uint32_t)time_in_scale(range.duration, scale_of(_movie))};
    qt_toolbox("_InsertEmptyMovieSegment", args, 3);
    [self s32_edited];
}

- (void)deleteSegment:(QTKitRange)segment
{
    qtk_require_editable(self);
    const uint32_t args[] = {_movie, (uint32_t)time_in_scale(segment.time, scale_of(_movie)),
                             (uint32_t)time_in_scale(segment.duration, scale_of(_movie))};
    qt_toolbox("_DeleteMovieSegment", args, 3);
    [self s32_edited];
}

- (void)scaleSegment:(QTKitRange)segment newDuration:(QTKitTime)newDuration
{
    qtk_require_editable(self);
    int32_t scale = scale_of(_movie);
    const uint32_t args[] = {_movie, (uint32_t)time_in_scale(segment.time, scale),
                             (uint32_t)time_in_scale(segment.duration, scale), (uint32_t)time_in_scale(newDuration, scale)};
    qt_toolbox("_ScaleMovieSegment", args, 4);
    [self s32_edited];
}

- (void)addImage:(NSImage *)image forDuration:(QTKitTime)duration withAttributes:(NSDictionary *)attributes
{
    qtk_require_editable(self);
}

- (QTTrack *)insertSegmentOfTrack:(QTTrack *)track timeRange:(QTKitRange)range atTime:(QTKitTime)time
{
    qtk_require_editable(self);
    struct qt_track *s = qt_track_of([track quickTimeTrack]);
    if (!s || !qt_movie_of(_movie)) return nil;
    uint32_t out = gcalloc(1, 4);
    const uint32_t add[] = {s->handle, _movie, 0, 0, out};
    int32_t err = (int32_t)qt_toolbox("_AddEmptyTrackToMovie", add, 5);
    uint32_t created = gr32(out);
    gfree(out);
    if (err || !created) return nil;
    int32_t scale = scale_of(_movie);
    const uint32_t insert[] = {s->handle, created, (uint32_t)time_in_scale(range.time, s->movie->scale),
                               (uint32_t)time_in_scale(range.duration, s->movie->scale),
                               (uint32_t)time_in_scale(time, scale)};
    qt_toolbox("_InsertTrackSegment", insert, 5);
    [self s32_edited];
    return [[[QTTrack alloc] s32_initWithTrack:created movie:self] autorelease];
}

- (QTTrack *)insertSegmentOfTrack:(QTTrack *)track fromRange:(QTKitRange)srcRange scaledToRange:(QTKitRange)dstRange
{
    QTTrack *created = [self insertSegmentOfTrack:track timeRange:srcRange atTime:dstRange.time];
    if (!created) return nil;
    int32_t scale = scale_of(_movie);
    const uint32_t args[] = {[created quickTimeTrack], (uint32_t)time_in_scale(dstRange.time, scale),
                             (uint32_t)time_in_scale(srcRange.duration, scale),
                             (uint32_t)time_in_scale(dstRange.duration, scale)};
    qt_toolbox("_ScaleTrackSegment", args, 4);
    [self s32_edited];
    return created;
}

- (void)removeTrack:(QTTrack *)track
{
    qtk_require_editable(self);
    struct qt_track *t = qt_track_of([track quickTimeTrack]);
    if (!t || t->movie->handle != _movie) return;
    uint32_t handle = t->handle;
    qt_toolbox("_DisposeMovieTrack", &handle, 1);
    [self s32_edited];
}

- (id)delegate { return _delegate; }
- (void)setDelegate:(id)delegate { _delegate = delegate; }

- (NSArray *)tracks
{
    struct qt_movie *m = qt_movie_of(_movie);
    NSMutableArray *tracks = [NSMutableArray array];
    for (int k = 0; m && k < m->ntracks; ++k)
        [tracks addObject:[[[QTTrack alloc] s32_initWithTrack:m->tracks[k]->handle movie:self] autorelease]];
    return tracks;
}

- (NSArray *)tracksOfMediaType:(NSString *)type
{
    struct qt_movie *m = qt_movie_of(_movie);
    uint32_t code = qtk_fourcc_code(type);
    NSMutableArray *tracks = [NSMutableArray array];
    for (int k = 0; m && k < m->ntracks; ++k) {
        if (m->tracks[k]->media && m->tracks[k]->media->type == code)
            [tracks addObject:[[[QTTrack alloc] s32_initWithTrack:m->tracks[k]->handle movie:self] autorelease]];
    }
    return tracks;
}

static CGImageRef frame_cgimage(uint32_t movie, int64_t value, int32_t scale, NSSize size, int32_t *err)
{
    struct qt_movie *m = qt_movie_of(movie);
    struct qt_image img;
    *err = m ? qt_movie_frame(m, scale == m->scale ? value : qt_rescale(value, scale, m->scale), (int)lround(size.width),
                              (int)lround(size.height), &img)
             : invalidMovie;
    if (*err) return NULL;
    CGImageRef image = (CGImageRef)qt_image_cgimage(&img, 0);
    qt_image_free(&img);
    return image;
}

static NSImage *frame_image(uint32_t movie, int64_t value, int32_t scale)
{
    int32_t err;
    CGImageRef cg = frame_cgimage(movie, value, scale, NSZeroSize, &err);
    if (!cg) return nil;
    NSImage *image = [[[NSImage alloc] initWithCGImage:cg size:NSMakeSize(CGImageGetWidth(cg), CGImageGetHeight(cg))]
        autorelease];
    CGImageRelease(cg);
    return image;
}

- (NSImage *)posterImage
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m ? frame_image(_movie, m->poster, m->scale) : nil;
}

- (NSImage *)currentFrameImage
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m ? frame_image(_movie, qt_timebase_value(m->timebase, m->scale), m->scale) : nil;
}

- (NSImage *)frameImageAtTime:(QTKitTime)time
{
    if (time.scale <= 0 || (time.flags & kQTTimeIsIndefinite)) return nil;
    return frame_image(_movie, time_value(time), time.scale);
}

- (id)frameImageAtTime:(QTKitTime)time withAttributes:(NSDictionary *)attributes error:(NSError **)error
{
    if (time.scale <= 0 || (time.flags & kQTTimeIsIndefinite)) {
        fail(error, invalidTime);
        return nil;
    }
    NSValue *size = [attributes objectForKey:QTMovieFrameImageSize];
    NSString *type = [attributes objectForKey:QTMovieFrameImageType];
    if (!type) type = QTMovieFrameImageTypeNSImage;
    int32_t err;
    CGImageRef cg = frame_cgimage(_movie, time_value(time), time.scale,
                                  [size isKindOfClass:[NSValue class]] ? [size sizeValue] : NSZeroSize, &err);
    if (!cg) {
        fail(error, err);
        return nil;
    }
    id result = nil;
    if ([type isEqualToString:QTMovieFrameImageTypeNSImage])
        result = [[[NSImage alloc] initWithCGImage:cg size:NSMakeSize(CGImageGetWidth(cg), CGImageGetHeight(cg))] autorelease];
    else if ([type isEqualToString:QTMovieFrameImageTypeCGImageRef])
        result = [(id)CGImageRetain(cg) autorelease];
    else if ([type isEqualToString:QTMovieFrameImageTypeCIImage])
        result = [NSClassFromString(@"CIImage") imageWithCGImage:cg];
    CGImageRelease(cg);
    if (!result) fail(error, codecUnimpErr);
    return result;
}

- (NSData *)movieFormatRepresentation
{
    qtk_require_full(self);
    if (!qt_movie_of(_movie)) return nil;
    uint32_t h = s32_handle_new(0, 0);
    const uint32_t args[] = {_movie, h};
    int32_t err = (int32_t)qt_toolbox("_PutMovieIntoHandle", args, 2);
    NSData *data = err ? nil : [NSData dataWithBytes:qt_handle_data(h) length:s32_handle_size(h)];
    s32_handle_dispose(h);
    return data;
}

static int32_t export_movie(uint32_t movie, NSString *fileName, uint32_t type, NSDictionary *attributes)
{
    uint32_t manufacturer = [[attributes objectForKey:QTMovieExportManufacturer] unsignedIntValue];
    uint32_t desc = gcalloc(1, 32), found = 0;
    gw32(desc, QT_FOURCC('s', 'p', 'i', 't'));
    gw32(desc + 4, type);
    gw32(desc + 8, manufacturer);
    const uint32_t find[] = {0, desc};
    found = qt_toolbox("_FindNextComponent", find, 2);
    const uint32_t open[] = {found, desc + 20};
    int32_t err = found ? (int32_t)qt_toolbox("_OpenAComponent", open, 2) : cantFindHandler;
    uint32_t exporter = gr32(desc + 20);
    gfree(desc);
    if (err) return cantFindHandler;
    NSData *settings = [attributes objectForKey:QTMovieExportSettings];
    if ([settings isKindOfClass:[NSData class]] && [settings length]) {
        uint32_t container = qt_handle_from([settings bytes], (uint32_t)[settings length]);
        const uint32_t set[] = {exporter, container};
        qt_toolbox("_MovieExportSetSettingsFromAtomContainer", set, 2);
        s32_handle_dispose(container);
    }
    uint32_t ref = qt_dataref_for_path([fileName fileSystemRepresentation]);
    struct qt_movie *m = qt_movie_of(movie);
    const uint32_t args[] = {exporter, ref, kAliasDataRef, movie, 0, 0, (uint32_t)qt_movie_duration(m)};
    err = (int32_t)qt_toolbox("_MovieExportToDataRef", args, 7);
    s32_handle_dispose(ref);
    qt_toolbox("_CloseComponent", &exporter, 1);
    return err;
}

- (BOOL)writeToFile:(NSString *)fileName withAttributes:(NSDictionary *)attributes
{
    return [self writeToFile:fileName withAttributes:attributes error:NULL];
}

- (BOOL)writeToFile:(NSString *)fileName withAttributes:(NSDictionary *)attributes error:(NSError **)error
{
    qtk_require_full(self);
    if (![fileName isKindOfClass:[NSString class]] || !qt_movie_of(_movie)) return fail(error, paramErr);
    BOOL export = flag(attributes, QTMovieExport, NO);
    if (export) {
        id type = [attributes objectForKey:QTMovieExportType];
        if (![type respondsToSelector:@selector(unsignedIntValue)]) return fail(error, cantFindHandler);
        if ([type unsignedIntValue] != QT_FOURCC('M', 'o', 'o', 'V')) {
            int32_t err = export_movie(_movie, fileName, [type unsignedIntValue], attributes);
            return err ? fail(error, err) : YES;
        }
    }
    if (export || flag(attributes, QTMovieFlatten, NO)) {
        uint32_t ref = qt_dataref_for_path([fileName fileSystemRepresentation]);
        const uint32_t args[] = {_movie, flattenAddMovieToDataFork | flattenForceMovieResourceBeforeMovieData, ref,
                                 kAliasDataRef, QT_FOURCC('T', 'V', 'O', 'D'), (uint32_t)kSystemScript,
                                 (uint32_t)createMovieFileDeleteCurFile};
        uint32_t flat = qt_toolbox("_FlattenMovieDataToDataRef", args, 7);
        int32_t err = qt_last_error();
        s32_handle_dispose(ref);
        if (flat) qt_toolbox("_DisposeMovie", &flat, 1);
        return err ? fail(error, err) : YES;
    }
    uint32_t storage = 0;
    int32_t err = create_storage(fileName, &storage, NULL, createMovieFileDontCreateMovie);
    if (!err) {
        const uint32_t add[] = {_movie, storage};
        err = (int32_t)qt_toolbox("_AddMovieToStorage", add, 2);
        qt_toolbox("_CloseMovieStorage", &storage, 1);
    }
    return err ? fail(error, err) : YES;
}

- (BOOL)canUpdateMovieFile
{
    qtk_require_full(self);
    struct qt_movie *m = qt_movie_of(_movie);
    return _storage || _target || (m && m->has_path && !access(m->path, W_OK));
}

- (BOOL)updateMovieFile
{
    qtk_require_full(self);
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m) return NO;
    if (_target) {
        uint32_t h = s32_handle_new(0, 0);
        const uint32_t args[] = {_movie, h};
        int32_t err = (int32_t)qt_toolbox("_PutMovieIntoHandle", args, 2);
        if (!err) [_target setData:[NSData dataWithBytes:qt_handle_data(h) length:s32_handle_size(h)]];
        s32_handle_dispose(h);
        return !err;
    }
    if (_storage) {
        const uint32_t args[] = {_movie, _storage};
        int32_t err = (int32_t)qt_toolbox(_added ? "_UpdateMovieInStorage" : "_AddMovieToStorage", args, 2);
        if (!err) _added = YES;
        return !err;
    }
    if (!m->has_path) return NO;
    uint32_t ref = qt_dataref_for_path(m->path), out = gcalloc(1, 4);
    const uint32_t open[] = {ref, kAliasDataRef, kDataHCanRead | kDataHCanWrite, out};
    int32_t err = (int32_t)qt_toolbox("_OpenMovieStorage", open, 4);
    uint32_t storage = gr32(out);
    gfree(out);
    s32_handle_dispose(ref);
    if (!err) {
        const uint32_t update[] = {_movie, storage};
        err = (int32_t)qt_toolbox("_UpdateMovieInStorage", update, 2);
        qt_toolbox("_CloseMovieStorage", &storage, 1);
    }
    return !err;
}

- (void)generateApertureModeDimensions
{
    qtk_require_full(self);
    qt_toolbox("_GenerateMovieApertureModeDimensions", &_movie, 1);
}

- (void)removeApertureModeDimensions
{
    qtk_require_full(self);
    qt_toolbox("_RemoveMovieApertureModeDimensions", &_movie, 1);
}

- (void)setVisualContext:(uint32_t)visualContext
{
    const uint32_t args[] = {_movie, visualContext};
    qt_toolbox("_SetMovieVisualContext", args, 2);
}

- (BOOL)usesVisualContext
{
    struct qt_movie *m = qt_movie_of(_movie);
    return _viewed || (m && m->has_context);
}

- (void)s32_viewed { _viewed = YES; }

- (uint32_t)visualContext
{
    uint32_t out = gcalloc(1, 4);
    const uint32_t args[] = {_movie, out};
    qt_toolbox("_GetMovieVisualContext", args, 2);
    uint32_t context = gr32(out);
    gfree(out);
    return context;
}

+ (void)enterQTKitOnThread {}
+ (void)enterQTKitOnThreadDisablingThreadSafetyProtection {}
+ (void)exitQTKitOnThread {}
- (BOOL)attachToCurrentThread { return YES; }
- (BOOL)detachFromCurrentThread { return YES; }

- (void)setIdling:(BOOL)state
{
    qtk_require_full(self);
    _idling = state != 0;
}

- (BOOL)isIdling
{
    qtk_require_full(self);
    return _idling;
}

- (NSArray *)chapters { return read_chapters(qt_movie_of(_movie)); }
- (BOOL)hasChapters { return [[self chapters] count] > 0; }
- (NSInteger)chapterCount { return (NSInteger)[[self chapters] count]; }

- (QTKitTime)startTimeOfChapter:(NSInteger)chapterIndex
{
    NSArray *chapters = [self chapters];
    if (chapterIndex < 0 || (NSUInteger)chapterIndex >= [chapters count]) return make_time(0, scale_of(_movie), 0);
    return [[[chapters objectAtIndex:(NSUInteger)chapterIndex] objectForKey:QTMovieChapterStartTime] QTTimeValue];
}

- (NSInteger)chapterIndexForTime:(QTKitTime)time
{
    NSArray *chapters = [self chapters];
    NSInteger found = NSNotFound;
    for (NSUInteger k = 0; k < [chapters count]; ++k) {
        if (compare_time([[[chapters objectAtIndex:k] objectForKey:QTMovieChapterStartTime] QTTimeValue], time) <= 0)
            found = (NSInteger)k;
    }
    return found;
}

static struct qt_track *chapter_target(struct qt_movie *m, NSDictionary *attributes)
{
    struct qt_track *t = qt_track_of([[attributes objectForKey:QTMovieChapterTargetTrackAttribute] quickTimeTrack]);
    if (t && t->movie == m) return t;
    for (int pass = 0; pass < 3; ++pass) {
        for (int k = 0; k < m->ntracks; ++k) {
            struct qt_media *md = m->tracks[k]->media;
            if (pass == 2 || (md && md->type == (pass ? SoundMediaType : VideoMediaType))) return m->tracks[k];
        }
    }
    return NULL;
}

- (void)addChapters:(NSArray *)chapters withAttributes:(NSDictionary *)attributes error:(NSError **)error
{
    qtk_require_editable(self);
    struct qt_movie *m = qt_movie_of(_movie);
    struct qt_track *target = m ? chapter_target(m, attributes) : NULL;
    if (!target || ![chapters isKindOfClass:[NSArray class]] || ![chapters count]) {
        fail(error, paramErr);
        return;
    }
    NSArray *sorted = [chapters sortedArrayUsingComparator:^NSComparisonResult(id a, id b) {
        return (NSComparisonResult)compare_time([[a objectForKey:QTMovieChapterStartTime] QTTimeValue],
                                                [[b objectForKey:QTMovieChapterStartTime] QTTimeValue]);
    }];
    const uint32_t new_track[] = {_movie, 0, 0, 0};
    uint32_t track = qt_toolbox("_NewMovieTrack", new_track, 4);
    const uint32_t new_media[] = {track, TextMediaType, (uint32_t)m->scale, 0, 0};
    uint32_t media = track ? qt_toolbox("_NewTrackMedia", new_media, 5) : 0;
    if (!media) {
        fail(error, qt_last_error() ? qt_last_error() : internalQuickTimeError);
        return;
    }
    qt_toolbox("_BeginMediaEdits", &media, 1);
    uint32_t desc = text_description();
    int64_t total = qt_movie_duration(m), placed = -1, first = 0;
    for (NSUInteger k = 0; k < [sorted count]; ++k) {
        NSDictionary *chapter = [sorted objectAtIndex:k];
        int64_t start = time_in_scale([[chapter objectForKey:QTMovieChapterStartTime] QTTimeValue], m->scale);
        int64_t end = k + 1 < [sorted count]
                          ? time_in_scale([[[sorted objectAtIndex:k + 1] objectForKey:QTMovieChapterStartTime] QTTimeValue],
                                          m->scale)
                          : total;
        if (placed < 0) first = start > 0 ? start : 0;
        if (start < placed) start = placed;
        if (end <= start) end = start + 1;
        NSString *name = [chapter objectForKey:QTMovieChapterName];
        NSData *text = [[name isKindOfClass:[NSString class]] ? name : @"" dataUsingEncoding:NSMacOSRomanStringEncoding
                                                                         allowLossyConversion:YES];
        uint32_t sample = s32_handle_new((uint32_t)[text length] + 2, 1);
        qt_put16(qt_handle_data(sample), (uint16_t)[text length]);
        memcpy((uint8_t *)qt_handle_data(sample) + 2, [text bytes], [text length]);
        const uint32_t add[] = {media, sample, 0, s32_handle_size(sample), (uint32_t)(end - start), desc, 1, 0, 0};
        qt_toolbox("_AddMediaSample", add, 9);
        s32_handle_dispose(sample);
        placed = end;
    }
    qt_toolbox("_EndMediaEdits", &media, 1);
    s32_handle_dispose(desc);
    const uint32_t duration_args[] = {media};
    uint32_t media_duration = qt_toolbox("_GetMediaDuration", duration_args, 1);
    const uint32_t insert[] = {track, 0, 0, media_duration, 0x10000};
    qt_toolbox("_InsertMediaIntoTrack", insert, 5);
    if (first > 0) {
        const uint32_t gap[] = {track, 0, (uint32_t)first};
        qt_toolbox("_InsertEmptyTrackSegment", gap, 3);
    }
    const uint32_t enable[] = {track, 0};
    qt_toolbox("_SetTrackEnabled", enable, 2);
    const uint32_t reference[] = {target->handle, track, kTrackReferenceChapterList, 0};
    qt_toolbox("_AddTrackReference", reference, 4);
    [self s32_edited];
    qtk_post(self, QTMovieChapterListDidChangeNotification, nil);
}

- (BOOL)removeChapters
{
    qtk_require_editable(self);
    struct qt_movie *m = qt_movie_of(_movie);
    BOOL removed = NO;
    struct qt_track *owner = NULL, *chapter;
    while (m && (chapter = chapter_track(m, &owner))) {
        const uint32_t count_args[] = {owner->handle, kTrackReferenceChapterList};
        uint32_t count = qt_toolbox("_GetTrackReferenceCount", count_args, 2);
        for (uint32_t k = count; k >= 1; --k) {
            const uint32_t del[] = {owner->handle, kTrackReferenceChapterList, k};
            qt_toolbox("_DeleteTrackReference", del, 3);
        }
        uint32_t handle = chapter->handle;
        qt_toolbox("_DisposeMovieTrack", &handle, 1);
        removed = YES;
    }
    if (removed) {
        [self s32_edited];
        qtk_post(self, QTMovieChapterListDidChangeNotification, nil);
    }
    return removed;
}

- (NSString *)s32_path
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m && m->has_path ? [NSString stringWithUTF8String:m->path] : _imported;
}

- (id)attributeForKey:(NSString *)key
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m || ![key isKindOfClass:[NSString class]]) return nil;
    if ([key isEqualToString:QTMovieDurationAttribute]) return [NSValue valueWithQTTime:[self duration]];
    if ([key isEqualToString:QTMovieCurrentTimeAttribute]) return [NSValue valueWithQTTime:[self currentTime]];
    if ([key isEqualToString:QTMovieNaturalSizeAttribute]) return [NSValue valueWithSize:natural_size(m)];
    if ([key isEqualToString:QTMovieCurrentSizeAttribute]) return [NSValue valueWithSize:current_size(_movie)];
    if ([key isEqualToString:QTMovieURLAttribute])
        return [self s32_path] ? [NSURL fileURLWithPath:[self s32_path]] : nil;
    if ([key isEqualToString:QTMovieFileNameAttribute]) return [self s32_path];
    if ([key isEqualToString:QTMovieDataReferenceAttribute]) {
        if (_reference) return _reference;
        if ([self s32_path]) return [QTDataReference dataReferenceWithReferenceToFile:[self s32_path]];
        if (_data)
            return [QTDataReference
                dataReferenceWithReferenceToData:[NSData dataWithBytes:qt_handle_data(_data) length:s32_handle_size(_data)]];
        return nil;
    }
    if ([key isEqualToString:QTMovieDisplayNameAttribute]) {
        id stored = [_attributes objectForKey:key];
        if (stored) return stored;
        return [[self s32_path] lastPathComponent];
    }
    if ([key isEqualToString:QTMovieCopyrightAttribute]) return qtk_user_text(m->userdata, kUserDataTextCopyright, 1);
    if ([key isEqualToString:QTMovieHasVideoAttribute]) return [NSNumber numberWithBool:has_media(m, 1)];
    if ([key isEqualToString:QTMovieHasAudioAttribute]) return [NSNumber numberWithBool:has_media(m, 0)];
    if ([key isEqualToString:QTMovieHasDurationAttribute]) return [NSNumber numberWithBool:qt_movie_duration(m) > 0];
    if ([key isEqualToString:QTMovieIsSteppableAttribute]) return [NSNumber numberWithBool:has_media(m, 1)];
    if ([key isEqualToString:QTMovieIsInteractiveAttribute] || [key isEqualToString:QTMovieIsLinearAttribute]) {
        static const uint32_t interactive[] = {QT_FOURCC('s', 'p', 'r', 't'), QT_FOURCC('f', 'l', 's', 'h'),
                                               QT_FOURCC('q', 't', 'v', 'r'), QT_FOURCC('s', 'k', 'i', 'n')};
        int yes = has_media_type(m, interactive, 4);
        return [NSNumber numberWithBool:[key isEqualToString:QTMovieIsInteractiveAttribute] ? yes : !yes];
    }
    if ([key isEqualToString:QTMovieHasApertureModeDimensionsAttribute]) {
        BOOL any = NO;
        for (int k = 0; k < m->ntracks; ++k) any |= m->tracks[k]->has_aperture != 0;
        return [NSNumber numberWithBool:any];
    }
    if ([key isEqualToString:QTMovieRateAttribute]) return [NSNumber numberWithFloat:[self rate]];
    if ([key isEqualToString:QTMovieVolumeAttribute]) return [NSNumber numberWithFloat:[self volume]];
    if ([key isEqualToString:QTMovieMutedAttribute]) return [NSNumber numberWithBool:[self muted]];
    if ([key isEqualToString:QTMoviePreferredRateAttribute])
        return [NSNumber numberWithFloat:(m->preferred_rate ? m->preferred_rate : 0x10000) / 65536.0f];
    if ([key isEqualToString:QTMoviePreferredVolumeAttribute])
        return [NSNumber numberWithFloat:abs(m->preferred_volume) / 256.0f];
    if ([key isEqualToString:QTMovieIsActiveAttribute]) return [NSNumber numberWithBool:m->active != 0];
    if ([key isEqualToString:QTMovieTimeScaleAttribute]) return [NSNumber numberWithLong:m->scale];
    if ([key isEqualToString:QTMoviePosterTimeAttribute]) return [NSValue valueWithQTTime:movie_time(m, m->poster)];
    if ([key isEqualToString:QTMovieSelectionAttribute])
        return [NSValue valueWithQTTimeRange:make_range(movie_time(m, m->selection_time),
                                                        movie_time(m, m->selection_duration))];
    if ([key isEqualToString:QTMoviePreviewRangeAttribute])
        return [NSValue valueWithQTTimeRange:make_range(movie_time(m, m->preview_time),
                                                        movie_time(m, m->preview_duration))];
    if ([key isEqualToString:QTMovieActiveSegmentAttribute]) {
        int64_t start = m->active_duration > 0 ? m->active_start : 0;
        int64_t duration = m->active_duration > 0 ? m->active_duration : qt_movie_duration(m);
        return [NSValue valueWithQTTimeRange:make_range(movie_time(m, start), movie_time(m, duration))];
    }
    if ([key isEqualToString:QTMovieDataSizeAttribute]) {
        int64_t size = 0;
        for (int k = 0; k < m->ntracks; ++k) {
            struct qt_media *md = m->tracks[k]->media;
            for (int r = 0; md && r < md->nruns; ++r) size += (int64_t)md->runs[r].size * md->runs[r].count;
        }
        return [NSNumber numberWithLongLong:size];
    }
    if ([key isEqualToString:QTMovieLoadStateAttribute]) return [NSNumber numberWithLong:kMovieLoadStateComplete];
    if ([key isEqualToString:QTMovieLoadStateErrorAttribute]) return nil;
    if ([key isEqualToString:QTMovieCreationTimeAttribute]) return qtk_mac_date(m->created);
    if ([key isEqualToString:QTMovieModificationTimeAttribute]) return qtk_mac_date(m->modified);
    if ([key isEqualToString:QTMovieDelegateAttribute]) return _delegate;
    if ([key isEqualToString:QTMovieEditableAttribute]) return [NSNumber numberWithBool:_editable];
    if ([key isEqualToString:QTMovieLoopsAttribute]) return [NSNumber numberWithBool:_loops];
    if ([key isEqualToString:QTMovieLoopsBackAndForthAttribute]) return [NSNumber numberWithBool:_palindrome];
    if ([key isEqualToString:QTMoviePlaysAllFramesAttribute]) return [NSNumber numberWithBool:_allFrames];
    if ([key isEqualToString:QTMoviePlaysSelectionOnlyAttribute]) return [NSNumber numberWithBool:_selectionOnly];
    id stored = [_attributes objectForKey:key];
    if (stored) return stored;
    if ([key isEqualToString:QTMovieAutoAlternatesAttribute]) return [NSNumber numberWithBool:YES];
    if ([key isEqualToString:QTMoviePreferredMutedAttribute]) return [NSNumber numberWithBool:m->preferred_volume < 0];
    if ([key isEqualToString:QTMoviePreviewModeAttribute] ||
        [key isEqualToString:QTMovieRateChangesPreservePitchAttribute])
        return [NSNumber numberWithBool:NO];
    if ([key isEqualToString:QTMovieApertureModeAttribute]) {
        switch (m->aperture_mode) {
        case QT_FOURCC('c', 'l', 'e', 'a'): return QTMovieApertureModeClean;
        case QT_FOURCC('p', 'r', 'o', 'd'): return QTMovieApertureModeProduction;
        case QT_FOURCC('e', 'n', 'c', 'o'): return QTMovieApertureModeEncodedPixels;
        }
        return QTMovieApertureModeClassic;
    }
    return nil;
}

static BOOL is_one_of(NSString *key, NSArray *keys) { return [keys containsObject:key]; }

- (void)setAttribute:(id)value forKey:(NSString *)key
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m || ![key isKindOfClass:[NSString class]]) return;
    if (is_one_of(key, @[QTMovieDurationAttribute, QTMovieNaturalSizeAttribute, QTMovieURLAttribute,
                         QTMovieFileNameAttribute, QTMovieDataReferenceAttribute, QTMovieHasVideoAttribute,
                         QTMovieHasAudioAttribute, QTMovieHasDurationAttribute, QTMovieIsSteppableAttribute,
                         QTMovieIsInteractiveAttribute, QTMovieIsLinearAttribute, QTMovieHasApertureModeDimensionsAttribute,
                         QTMovieDataSizeAttribute, QTMovieLoadStateAttribute, QTMovieLoadStateErrorAttribute,
                         QTMovieCreationTimeAttribute, QTMovieModificationTimeAttribute,
                         QTMovieRateChangesPreservePitchAttribute]))
        return;
    if ([key isEqualToString:QTMovieCurrentTimeAttribute] && [value isKindOfClass:[NSValue class]])
        [self setCurrentTime:[value QTTimeValue]];
    else if ([key isEqualToString:QTMovieRateAttribute] && [value respondsToSelector:@selector(floatValue)])
        [self setRate:[value floatValue]];
    else if ([key isEqualToString:QTMovieVolumeAttribute] && [value respondsToSelector:@selector(floatValue)])
        [self setVolume:[value floatValue]];
    else if ([key isEqualToString:QTMovieMutedAttribute] && [value respondsToSelector:@selector(boolValue)])
        [self setMuted:[value boolValue]];
    else if ([key isEqualToString:QTMovieSelectionAttribute] && [value isKindOfClass:[NSValue class]])
        [self setSelection:[value QTTimeRangeValue]];
    else if ([key isEqualToString:QTMovieCurrentSizeAttribute] && [value isKindOfClass:[NSValue class]])
        set_current_size(_movie, [value sizeValue]);
    else if ([key isEqualToString:QTMoviePreferredRateAttribute] && [value respondsToSelector:@selector(floatValue)])
        m->preferred_rate = (int32_t)lroundf([value floatValue] * 65536.0f);
    else if ([key isEqualToString:QTMoviePreferredVolumeAttribute] && [value respondsToSelector:@selector(floatValue)])
        m->preferred_volume = (int16_t)([value floatValue] * 256.0f);
    else if ([key isEqualToString:QTMoviePreferredMutedAttribute] && [value respondsToSelector:@selector(boolValue)])
        m->preferred_volume = (int16_t)([value boolValue] ? -abs(m->preferred_volume) : abs(m->preferred_volume));
    else if ([key isEqualToString:QTMovieIsActiveAttribute] && [value respondsToSelector:@selector(boolValue)])
        m->active = [value boolValue] != 0;
    else if ([key isEqualToString:QTMovieTimeScaleAttribute] && [value respondsToSelector:@selector(longValue)]) {
        const uint32_t args[] = {_movie, (uint32_t)[value longValue]};
        qt_toolbox("_SetMovieTimeScale", args, 2);
    } else if ([key isEqualToString:QTMoviePosterTimeAttribute] && [value isKindOfClass:[NSValue class]])
        m->poster = time_in_scale([value QTTimeValue], m->scale);
    else if ([key isEqualToString:QTMoviePreviewRangeAttribute] && [value isKindOfClass:[NSValue class]]) {
        QTKitRange r = [value QTTimeRangeValue];
        m->preview_time = time_in_scale(r.time, m->scale);
        m->preview_duration = time_in_scale(r.duration, m->scale);
    } else if ([key isEqualToString:QTMovieActiveSegmentAttribute] && [value isKindOfClass:[NSValue class]]) {
        QTKitRange r = [value QTTimeRangeValue];
        qt_movie_set_active_segment(m, (int32_t)time_in_scale(r.time, m->scale), (int32_t)time_in_scale(r.duration, m->scale));
    } else if ([key isEqualToString:QTMovieCopyrightAttribute])
        qtk_set_user_text(m->userdata, kUserDataTextCopyright, 1, value);
    else if ([key isEqualToString:QTMovieDelegateAttribute])
        _delegate = value;
    else if ([key isEqualToString:QTMovieEditableAttribute] && [value respondsToSelector:@selector(boolValue)]) {
        BOOL editable = [value boolValue];
        if (editable != _editable && !_forPlayback) {
            _editable = editable;
            qtk_post(self, QTMovieEditabilityDidChangeNotification, nil);
        }
    } else if ([key isEqualToString:QTMovieLoopsAttribute] && [value respondsToSelector:@selector(boolValue)]) {
        _loops = [value boolValue];
        qtk_post(self, QTMovieLoopModeDidChangeNotification, nil);
    } else if ([key isEqualToString:QTMovieLoopsBackAndForthAttribute] && [value respondsToSelector:@selector(boolValue)]) {
        _palindrome = [value boolValue];
        qtk_post(self, QTMovieLoopModeDidChangeNotification, nil);
    } else if ([key isEqualToString:QTMoviePlaysAllFramesAttribute] && [value respondsToSelector:@selector(boolValue)])
        _allFrames = [value boolValue];
    else if ([key isEqualToString:QTMoviePlaysSelectionOnlyAttribute] && [value respondsToSelector:@selector(boolValue)])
        _selectionOnly = [value boolValue];
    else if ([key isEqualToString:QTMovieApertureModeAttribute]) {
        struct qt_movie *am = qt_movie_of(_movie);
        uint32_t mode = [value isEqual:QTMovieApertureModeClean]           ? QT_FOURCC('c', 'l', 'e', 'a')
                        : [value isEqual:QTMovieApertureModeProduction]    ? QT_FOURCC('p', 'r', 'o', 'd')
                        : [value isEqual:QTMovieApertureModeEncodedPixels] ? QT_FOURCC('e', 'n', 'c', 'o')
                                                                           : QT_FOURCC('c', 'l', 'a', 's');
        if (am) {
            am->aperture_mode = mode;
            qt_movie_touch(am);
        }
        qtk_post(self, QTMovieApertureModeDidChangeNotification, nil);
    } else if (value)
        [_attributes setObject:value forKey:key];
    else
        [_attributes removeObjectForKey:key];
}

- (NSDictionary *)movieAttributes
{
    NSMutableDictionary *all = [NSMutableDictionary dictionary];
    for (NSString *key in _attributes) {
        if (![key hasPrefix:@"s32."]) [all setObject:[_attributes objectForKey:key] forKey:key];
    }
    NSString *keys[] = {
        QTMovieActiveSegmentAttribute, QTMovieApertureModeAttribute, QTMovieAutoAlternatesAttribute,
        QTMovieCopyrightAttribute, QTMovieCreationTimeAttribute, QTMovieCurrentSizeAttribute, QTMovieCurrentTimeAttribute,
        QTMovieDataReferenceAttribute, QTMovieDataSizeAttribute, QTMovieDelegateAttribute, QTMovieDisplayNameAttribute,
        QTMovieDurationAttribute, QTMovieEditableAttribute, QTMovieFileNameAttribute,
        QTMovieHasApertureModeDimensionsAttribute, QTMovieHasAudioAttribute, QTMovieHasDurationAttribute,
        QTMovieHasVideoAttribute, QTMovieIsActiveAttribute, QTMovieIsInteractiveAttribute, QTMovieIsLinearAttribute,
        QTMovieIsSteppableAttribute, QTMovieLoadStateAttribute, QTMovieLoopsAttribute, QTMovieLoopsBackAndForthAttribute,
        QTMovieModificationTimeAttribute, QTMovieMutedAttribute, QTMovieNaturalSizeAttribute,
        QTMoviePlaysAllFramesAttribute, QTMoviePlaysSelectionOnlyAttribute, QTMoviePosterTimeAttribute,
        QTMoviePreferredMutedAttribute, QTMoviePreferredRateAttribute, QTMoviePreferredVolumeAttribute,
        QTMoviePreviewModeAttribute, QTMoviePreviewRangeAttribute, QTMovieRateAttribute,
        QTMovieRateChangesPreservePitchAttribute, QTMovieSelectionAttribute, QTMovieTimeScaleAttribute,
        QTMovieURLAttribute, QTMovieVolumeAttribute};
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k) {
        id value = [self attributeForKey:keys[k]];
        if (value) [all setObject:value forKey:keys[k]];
    }
    return all;
}

- (void)setMovieAttributes:(NSDictionary *)attributes
{
    for (NSString *key in attributes) [self setAttribute:[attributes objectForKey:key] forKey:key];
}
@end

@interface QTMovie (S32Private)
- (NSArray *)subtitleTracks;
- (NSArray *)alternateTracks;
- (BOOL)isPlaying;
- (float)staticFrameRate;
- (BOOL)isStreaming;
- (BOOL)isVRMovie;
- (NSString *)controllerType;
@end

@implementation QTMovie (S32Private)
+ (void)idleAllMovies:(id)sender { idle_movies(NULL, NULL); }

- (BOOL)hasVideo { return [[self attributeForKey:QTMovieHasVideoAttribute] boolValue]; }
- (BOOL)hasAudio { return [[self attributeForKey:QTMovieHasAudioAttribute] boolValue]; }
- (BOOL)hasDuration { return [[self attributeForKey:QTMovieHasDurationAttribute] boolValue]; }
- (NSSize)naturalSize { return [[self attributeForKey:QTMovieNaturalSizeAttribute] sizeValue]; }
- (NSSize)currentSize { return [[self attributeForKey:QTMovieCurrentSizeAttribute] sizeValue]; }
- (void)setCurrentSize:(NSSize)size { [self setAttribute:[NSValue valueWithSize:size] forKey:QTMovieCurrentSizeAttribute]; }
- (NSString *)displayName { return [self attributeForKey:QTMovieDisplayNameAttribute]; }
- (long long)dataSize { return [[self attributeForKey:QTMovieDataSizeAttribute] longLongValue]; }
- (long)loadState { return [[self attributeForKey:QTMovieLoadStateAttribute] longValue]; }
- (BOOL)editable { return _editable; }
- (void)setEditable:(BOOL)editable { [self setAttribute:[NSNumber numberWithBool:editable] forKey:QTMovieEditableAttribute]; }
- (BOOL)isDRMProtected { return NO; }
- (long)timeScale { return scale_of(_movie); }
- (BOOL)isPlaying { return [self rate] != 0; }
- (uint32_t)userDataRef { return qt_movie_of(_movie) ? qt_movie_of(_movie)->userdata : 0; }
- (QTDataReference *)initialDataReference { return [self attributeForKey:QTMovieDataReferenceAttribute]; }

- (BOOL)hasSkin
{
    static const uint32_t types[] = {QT_FOURCC('s', 'k', 'i', 'n')};
    return has_media_type(qt_movie_of(_movie), types, 1);
}

- (float)staticFrameRate
{
    struct qt_movie *m = qt_movie_of(_movie);
    for (int k = 0; m && k < m->ntracks; ++k) {
        struct qt_media *md = m->tracks[k]->media;
        if (m->tracks[k]->enabled && md && qt_media_visual(md->type) && md->samples > 0 && md->duration > 0 && md->scale > 0)
            return (float)((double)md->samples * md->scale / (double)md->duration);
    }
    return 0;
}

- (float)dynamicFrameRate { return [self isPlaying] ? [self staticFrameRate] : 0; }

- (long)dataRate
{
    struct qt_movie *m = qt_movie_of(_movie);
    int64_t duration = m ? qt_movie_duration(m) : 0;
    if (duration <= 0 || m->scale <= 0) return 0;
    return (long)((double)[[self attributeForKey:QTMovieDataSizeAttribute] longLongValue] * m->scale / (double)duration);
}

- (NSString *)controllerType
{
    NSData *type = [self userDataOfType:QT_FOURCC('c', 't', 'y', 'p')];
    return [type length] >= 4 && !memcmp([type bytes], "none", 4) ? @"none" : @"QuickTime Xstd";
}

- (uint32_t)copyMetaData
{
    uint32_t out = gcalloc(1, 4);
    const uint32_t args[] = {_movie, out};
    uint32_t ref = qt_movie_of(_movie) && !(int32_t)qt_toolbox("_QTCopyMovieMetaData", args, 2) ? gr32(out) : 0;
    gfree(out);
    return ref;
}

- (int32_t)property:(uint32_t)propertyClass propertyID:(uint32_t)propertyID propertySize:(uint32_t)size
    propertyValuePtr:(uint32_t)value
{
    const uint32_t args[] = {_movie, propertyClass, propertyID, size, value, 0};
    return qt_movie_of(_movie) ? (int32_t)qt_toolbox("_QTGetMovieProperty", args, 6) : invalidMovie;
}

- (BOOL)isVRMovie
{
    static const uint32_t types[] = {QT_FOURCC('q', 't', 'v', 'r')};
    return has_media_type(qt_movie_of(_movie), types, 1);
}

- (BOOL)isStreaming
{
    static const uint32_t types[] = {QT_FOURCC('s', 't', 'r', 'm')};
    return has_media_type(qt_movie_of(_movie), types, 1);
}

- (BOOL)hasFrameRate
{
    struct qt_movie *m = qt_movie_of(_movie);
    for (int k = 0; m && k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        if (t->enabled && t->media && (t->media->type == VideoMediaType || t->media->type == QT_FOURCC('M', 'P', 'E', 'G')))
            return YES;
    }
    return NO;
}

- (BOOL)conformed { return [[self attributeForKey:QTMovieHasApertureModeDimensionsAttribute] boolValue]; }

- (void)setApertureMode:(NSString *)mode
{
    switch (qtk_ostype_code(mode)) {
    case QT_FOURCC('c', 'l', 'e', 'a'): mode = QTMovieApertureModeClean; break;
    case QT_FOURCC('p', 'r', 'o', 'd'): mode = QTMovieApertureModeProduction; break;
    case QT_FOURCC('e', 'n', 'c', 'o'): mode = QTMovieApertureModeEncodedPixels; break;
    case QT_FOURCC('c', 'l', 'a', 's'): mode = QTMovieApertureModeClassic; break;
    }
    [self setAttribute:mode forKey:QTMovieApertureModeAttribute];
}

- (NSArray *)subtitleTracks { return [self tracksOfMediaType:QTMediaTypeSubtitle]; }
- (BOOL)hasSubtitles { return [[self subtitleTracks] count] != 0; }

- (NSArray *)alternateTracks
{
    struct qt_movie *m = qt_movie_of(_movie);
    struct qt_track *first = NULL, *enabled = NULL;
    for (int k = 0; m && k < m->ntracks; ++k) {
        if (!first && m->tracks[k]->alternate) first = m->tracks[k];
        if (m->tracks[k]->enabled) enabled = m->tracks[k];
    }
    NSMutableArray *tracks = [NSMutableArray array];
    for (int k = 0; m && k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        if (first ? t->alternate != first->alternate : t != enabled) continue;
        QTTrack *track = [[[QTTrack alloc] s32_initWithTrack:t->handle movie:self] autorelease];
        if (t == first) [tracks addObject:track];
        else [tracks insertObject:track atIndex:first ? [tracks count] - 1 : 0];
    }
    return tracks;
}

- (NSArray *)audioLanguageTracks
{
    NSMutableArray *tracks = [NSMutableArray array];
    for (QTTrack *track in [self alternateTracks]) {
        struct qt_track *t = qt_track_of([track quickTimeTrack]);
        if (t && t->media && qt_media_audible(t->media->type)) [tracks addObject:track];
    }
    return tracks;
}

- (QTTrack *)trackByIndexAndType:(long)index type:(uint32_t)type flags:(long)flags
{
    const uint32_t args[] = {_movie, (uint32_t)index, type, (uint32_t)flags};
    uint32_t track = qt_movie_of(_movie) ? qt_toolbox("_GetMovieIndTrackType", args, 4) : 0;
    return track ? [[[QTTrack alloc] s32_initWithTrack:track movie:self] autorelease] : nil;
}

- (NSData *)userDataOfType:(uint32_t)type
{
    struct qt_movie *m = qt_movie_of(_movie);
    if (!m || !m->userdata) return nil;
    uint32_t h = s32_handle_new(0, 0);
    const uint32_t args[] = {m->userdata, h, type, 1};
    NSData *data = nil;
    if (!(int32_t)qt_toolbox("_GetUserData", args, 4)) data = [NSData dataWithBytes:qt_handle_data(h) length:s32_handle_size(h)];
    s32_handle_dispose(h);
    return data;
}

- (NSDictionary *)annotations
{
    struct qt_movie *m = qt_movie_of(_movie);
    NSMutableDictionary *all = [NSMutableDictionary dictionary];
    uint32_t common, udta;
    for (unsigned k = 0; m && qt_metadata_common_key(k, &common, &udta); ++k) {
        NSString *text = udta ? qtk_user_text(m->userdata, udta, 1) : nil;
        if ([text length]) [all setObject:text forKey:qtk_fourcc_string(common)];
    }
    return all;
}

- (NSString *)fileName
{
    return [self attributeForKey:QTMovieFileNameAttribute];
}

- (NSString *)sourceString
{
    NSString *path = [self attributeForKey:QTMovieFileNameAttribute];
    if (path) return path;
    return [[self attributeForKey:QTMovieURLAttribute] absoluteString];
}

- (BOOL)isMPEG
{
    static const uint32_t types[] = {QT_FOURCC('M', 'P', 'E', 'G')};
    return has_media_type(qt_movie_of(_movie), types, 1);
}

- (long)trackCount
{
    struct qt_movie *m = qt_movie_of(_movie);
    return m ? m->ntracks : 0;
}

- (BOOL)isInteractive { return [[self attributeForKey:QTMovieIsInteractiveAttribute] boolValue]; }
- (BOOL)isMovieMarkedNonSerializable { return NO; }
- (int)chapterMode { return [self hasChapters] ? 1 : 0; }
- (QTKitRange)selection { return [[self attributeForKey:QTMovieSelectionAttribute] QTTimeRangeValue]; }
- (BOOL)hasEqualizer { return NO; }
- (long)numberOfEqualizerBandLevels { return 0; }

- (QTTrack *)timeCodeTrack
{
    return [[self tracksOfMediaType:QTMediaTypeTimeCode] firstObject];
}

- (int)movieType
{
    if (![self trackCount]) return 0;
    if ([self isStreaming]) return 4;
    if ([self isVRMovie] || [self isInteractive]) return 3;
    return 1;
}

- (BOOL)containsTrackType:(uint32_t)type { return has_media_type(qt_movie_of(_movie), &type, 1); }
- (BOOL)isLinear { return [[self attributeForKey:QTMovieIsLinearAttribute] boolValue]; }
- (BOOL)saveable { return ![self isStreaming] && ![self isDRMProtected]; }
- (BOOL)isLoopable { return [self hasDuration] && ![self isVRMovie]; }
- (BOOL)hasVRController { return [self isVRMovie]; }
- (NSURL *)URL { return [self attributeForKey:QTMovieURLAttribute]; }
- (BOOL)usesAudioContext { return NO; }

- (BOOL)canPerformCopyOperation
{
    return _editable;
}

- (BOOL)canPerformCutOperation { return _editable; }

- (BOOL)canPerformPasteOperation
{
    return _editable && [QTMovie canInitWithPasteboard:[NSPasteboard generalPasteboard]];
}

- (BOOL)loops { return _loops; }
- (void)setLoops:(BOOL)loops { [self setAttribute:[NSNumber numberWithBool:loops] forKey:QTMovieLoopsAttribute]; }
- (BOOL)loopsBackAndForth { return _palindrome; }

- (void)setLoopsBackAndForth:(BOOL)loops
{
    [self setAttribute:[NSNumber numberWithBool:loops] forKey:QTMovieLoopsBackAndForthAttribute];
}

- (BOOL)playsAllFrames { return _allFrames; }

- (void)setPlaysAllFrames:(BOOL)all
{
    [self setAttribute:[NSNumber numberWithBool:all] forKey:QTMoviePlaysAllFramesAttribute];
}

- (BOOL)playsSelectionOnly { return _selectionOnly; }

- (void)setPlaysSelectionOnly:(BOOL)only
{
    [self setAttribute:[NSNumber numberWithBool:only] forKey:QTMoviePlaysSelectionOnlyAttribute];
}

- (float)preferredRate { return [[self attributeForKey:QTMoviePreferredRateAttribute] floatValue]; }

- (BOOL)areClosedCaptionsVisible
{
    struct qt_movie *m = qt_movie_of(_movie);
    for (int k = 0; m && k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        if (t->enabled && t->media && t->media->type == QT_FOURCC('c', 'l', 'c', 'p')) return YES;
    }
    return NO;
}

- (void)setClosedCaptionsVisible:(BOOL)visible
{
    struct qt_movie *m = qt_movie_of(_movie);
    for (int k = 0; m && k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        if (!t->media || t->media->type != QT_FOURCC('c', 'l', 'c', 'p')) continue;
        const uint32_t args[] = {t->handle, visible ? 1u : 0u};
        qt_toolbox("_SetTrackEnabled", args, 2);
    }
}

static float movie_float(uint32_t movie, const char *name)
{
    float value = 0;
    uint32_t out = gcalloc(1, 4);
    const uint32_t args[] = {movie, out, 0};
    if (qt_movie_of(movie) && !(int32_t)qt_toolbox(name, args, 3)) memcpy(&value, g2h(out), 4);
    gfree(out);
    return value;
}

static void set_movie_float(uint32_t movie, const char *name, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, 4);
    const uint32_t args[] = {movie, bits, 0};
    if (qt_movie_of(movie)) qt_toolbox(name, args, 3);
}

- (float)balance { return movie_float(_movie, "_GetMovieAudioBalance"); }
- (void)setBalance:(float)balance { set_movie_float(_movie, "_SetMovieAudioBalance", balance); }
- (float)gain { return movie_float(_movie, "_GetMovieAudioGain"); }
- (void)setGain:(float)gain { set_movie_float(_movie, "_SetMovieAudioGain", gain); }
- (float)visualHue { return movie_float(_movie, "_GetMovieVisualHue"); }
- (void)setVisualHue:(float)value { set_movie_float(_movie, "_SetMovieVisualHue", value); }
- (float)visualSaturation { return movie_float(_movie, "_GetMovieVisualSaturation"); }
- (void)setVisualSaturation:(float)value { set_movie_float(_movie, "_SetMovieVisualSaturation", value); }
- (float)visualBrightness { return movie_float(_movie, "_GetMovieVisualBrightness"); }
- (void)setVisualBrightness:(float)value { set_movie_float(_movie, "_SetMovieVisualBrightness", value); }
- (float)visualContrast { return movie_float(_movie, "_GetMovieVisualContrast"); }
- (void)setVisualContrast:(float)value { set_movie_float(_movie, "_SetMovieVisualContrast", value); }

static float stored_float(NSDictionary *attributes, NSString *key)
{
    return [[attributes objectForKey:key] floatValue];
}

- (float)bass { return stored_float(_attributes, @"s32.bass"); }
- (void)setBass:(float)bass { [_attributes setObject:[NSNumber numberWithFloat:bass] forKey:@"s32.bass"]; }
- (float)treble { return stored_float(_attributes, @"s32.treble"); }
- (void)setTreble:(float)treble { [_attributes setObject:[NSNumber numberWithFloat:treble] forKey:@"s32.treble"]; }
- (float)pitch { return stored_float(_attributes, @"s32.pitch"); }
- (void)setPitch:(float)pitch { [_attributes setObject:[NSNumber numberWithFloat:pitch] forKey:@"s32.pitch"]; }

- (void)setDraggable:(BOOL)draggable { [_attributes setObject:[NSNumber numberWithBool:draggable] forKey:@"s32.draggable"]; }

- (void)setAllowDynamicResize:(BOOL)allow
{
    [_attributes setObject:[NSNumber numberWithBool:allow] forKey:@"s32.allowDynamicResize"];
}

- (void)setUndoManager:(NSUndoManager *)manager
{
    if (manager) [_attributes setObject:manager forKey:@"s32.undoManager"];
    else [_attributes removeObjectForKey:@"s32.undoManager"];
}

- (void)setUndoAttributes:(id)attributes
{
    if (attributes) [_attributes setObject:attributes forKey:@"s32.undoAttributes"];
    else [_attributes removeObjectForKey:@"s32.undoAttributes"];
}
@end

static QTKitTime read_time(struct gcall *c, unsigned i)
{
    return make_time(AQ(c, i), (int32_t)A(c, i + 2), (int32_t)A(c, i + 3));
}

static QTKitRange read_range(struct gcall *c, unsigned i) { return make_range(read_time(c, i), read_time(c, i + 4)); }

static void write_time(uint32_t address, QTKitTime t)
{
    gw64(address, (uint64_t)time_value(t));
    gw32(address + 8, (uint32_t)t.scale);
    gw32(address + 12, (uint32_t)t.flags);
}

static void return_time(struct gcall *c, QTKitTime t)
{
    if (A(c, 0)) write_time(A(c, 0), t);
    c->pop = 4;
    R32(c, A(c, 0));
}

static void return_range(struct gcall *c, QTKitRange r)
{
    if (A(c, 0)) {
        write_time(A(c, 0), r.time);
        write_time(A(c, 0) + 16, r.duration);
    }
    c->pop = 4;
    R32(c, A(c, 0));
}

static uint32_t guest_string(NSString *text) { return s32_objc_to_guest([[text copy] autorelease]); }

static NSString *host_string(uint32_t guest)
{
    id object = (id)s32_objc_from_guest(guest);
    return [object isKindOfClass:[NSString class]] ? object : nil;
}

BRIDGE(b_QTMakeTime) { return_time(c, make_time(AQ(c, 1), (int32_t)A(c, 3), 0)); }

BRIDGE(b_QTMakeTimeWithTimeRecord) { return_time(c, make_time(AQ(c, 1), (int32_t)A(c, 3), 0)); }

BRIDGE(b_QTMakeTimeWithTimeInterval)
{
    return_time(c, make_time((int64_t)llround(AD(c, 1) * 1000000.0), 1000000, 0));
}

BRIDGE(b_QTMakeTimeScaled) { return_time(c, rescale_time(read_time(c, 1), (int32_t)A(c, 5))); }

BRIDGE(b_QTGetTimeRecord)
{
    QTKitTime t = read_time(c, 0);
    int known = !(t.flags & kQTTimeIsIndefinite);
    if (!known) t = make_time(0, 1, 0);
    if (A(c, 4)) {
        gw64(A(c, 4), (uint64_t)time_value(t));
        gw32(A(c, 4) + 8, (uint32_t)t.scale);
        gw32(A(c, 4) + 12, 0);
    }
    R32(c, (uint32_t)known);
}

static int32_t common_scale(int32_t a, int32_t b)
{
    if (a <= 0 || b <= 0 || a == b) return a > 0 ? a : b;
    int64_t x = a, y = b;
    while (y) {
        int64_t rest = x % y;
        x = y;
        y = rest;
    }
    int64_t both = (int64_t)a / x * b;
    return both <= INT32_MAX ? (int32_t)both : a > b ? a : b;
}

static QTKitTime sum_time(QTKitTime a, QTKitTime b, int sign)
{
    if ((a.flags | b.flags) & kQTTimeIsIndefinite) return make_time(0, 1, kQTTimeIsIndefinite);
    int32_t scale = common_scale(a.scale, b.scale);
    return make_time(time_value(rescale_time(a, scale)) + sign * time_value(rescale_time(b, scale)), scale, 0);
}

BRIDGE(b_QTGetTimeInterval)
{
    QTKitTime t = read_time(c, 0);
    int known = !(t.flags & kQTTimeIsIndefinite) && t.scale > 0;
    double seconds = known ? (double)time_value(t) / t.scale : 0;
    if (A(c, 4)) memcpy(AP(c, 4), &seconds, 8);
    R32(c, (uint32_t)known);
}

BRIDGE(b_QTTimeCompare) { R32(c, (uint32_t)compare_time(read_time(c, 0), read_time(c, 4))); }
BRIDGE(b_QTTimeIncrement) { return_time(c, sum_time(read_time(c, 1), read_time(c, 5), 1)); }
BRIDGE(b_QTTimeDecrement) { return_time(c, sum_time(read_time(c, 1), read_time(c, 5), -1)); }
BRIDGE(b_QTStringFromTime)
{
    QTKitTime t = read_time(c, 0);
    R32(c, t.flags & kQTTimeIsIndefinite ? 0 : guest_string(qtk_time_string(t)));
}

BRIDGE(b_QTStringFromSMPTETime)
{
    uint32_t type = A(c, 2);
    int drop = type == 2 || type == 5 || type == 8 || type == 9;
    R32(c, guest_string([NSString stringWithFormat:@"%02d:%02d:%02d%c%02d", (int16_t)A(c, 4), (int16_t)(A(c, 4) >> 16), (int16_t)A(c, 5),
                                                   drop ? ';' : ':', (int16_t)(A(c, 5) >> 16)]));
}

BRIDGE(b_QTTimeFromString) { return_time(c, qtk_time_from_string(host_string(A(c, 1)))); }
BRIDGE(b_QTTimeIsIndefinite) { R32(c, (read_time(c, 0).flags & kQTTimeIsIndefinite) != 0); }

BRIDGE(b_QTMakeTimeRange) { return_range(c, make_range(read_time(c, 1), read_time(c, 5))); }

static QTKitTime range_end(QTKitRange r) { return sum_time(r.time, r.duration, 1); }

BRIDGE(b_QTTimeRangeEnd) { return_time(c, range_end(read_range(c, 1))); }

BRIDGE(b_QTTimeInTimeRange)
{
    QTKitTime t = read_time(c, 0);
    QTKitRange r = read_range(c, 4);
    R32(c, compare_time(t, r.time) >= 0 && compare_time(t, range_end(r)) < 0);
}

BRIDGE(b_QTEqualTimeRanges)
{
    QTKitRange a = read_range(c, 0), b = read_range(c, 8);
    R32(c, !compare_time(a.time, b.time) && !compare_time(a.duration, b.duration));
}

static int32_t range_scale(QTKitRange a, QTKitRange b)
{
    return common_scale(common_scale(a.time.scale, a.duration.scale), common_scale(b.time.scale, b.duration.scale));
}

BRIDGE(b_QTUnionTimeRange)
{
    QTKitRange a = read_range(c, 1), b = read_range(c, 9);
    QTKitTime start = compare_time(a.time, b.time) <= 0 ? a.time : b.time;
    QTKitTime end = compare_time(range_end(a), range_end(b)) >= 0 ? range_end(a) : range_end(b);
    start = rescale_time(start, range_scale(a, b));
    return_range(c, make_range(start, sum_time(rescale_time(end, start.scale), start, -1)));
}

BRIDGE(b_QTIntersectionTimeRange)
{
    QTKitRange a = read_range(c, 1), b = read_range(c, 9);
    QTKitTime start = compare_time(a.time, b.time) >= 0 ? a.time : b.time;
    QTKitTime end = compare_time(range_end(a), range_end(b)) <= 0 ? range_end(a) : range_end(b);
    if (compare_time(start, end) > 0) {
        return_range(c, make_range(make_time(0, 1, kQTTimeIsIndefinite), make_time(0, 1, 0)));
        return;
    }
    start = rescale_time(start, range_scale(a, b));
    return_range(c, make_range(start, sum_time(rescale_time(end, start.scale), start, -1)));
}

BRIDGE(b_QTStringFromTimeRange)
{
    QTKitRange r = read_range(c, 0);
    R32(c, guest_string([NSString stringWithFormat:@"%@~%@", qtk_time_string(r.time), qtk_time_string(r.duration)]));
}

BRIDGE(b_QTTimeRangeFromString)
{
    NSArray *parts = [host_string(A(c, 1)) componentsSeparatedByString:@"~"];
    if ([parts count] != 2) {
        return_range(c, make_range(make_time(0, 1, 0), make_time(0, 1, 0)));
        return;
    }
    return_range(c, make_range(qtk_time_from_string(parts[0]), qtk_time_from_string(parts[1])));
}

static void init_zero_time(uint32_t address) { write_time(address, make_time(0, 1, 0)); }
static void init_indefinite_time(uint32_t address) { write_time(address, make_time(0, 1, kQTTimeIsIndefinite)); }

#define QTKIT_INIT(name, ...)                                                                                          \
    static void init_##name(uint32_t address) { gw32(address, s32_objc_to_guest(name)); }
QTMOVIE_CONSTANTS(QTKIT_INIT)
QTMOVIE_VALUES(QTKIT_INIT)
#define QTKIT_ENTRY(name, ...) BDATA("_" #name, 4, init_##name),

static const struct bridge_def defs[] = {
    QTMOVIE_CONSTANTS(QTKIT_ENTRY)
    QTMOVIE_VALUES(QTKIT_ENTRY)
    BDATA("_QTZeroTime", 16, init_zero_time),
    BDATA("_QTIndefiniteTime", 16, init_indefinite_time),
    BFN("_QTMakeTime", b_QTMakeTime),
    BFN("_QTMakeTimeWithTimeRecord", b_QTMakeTimeWithTimeRecord),
    BFN("_QTMakeTimeWithTimeInterval", b_QTMakeTimeWithTimeInterval),
    BFN("_QTMakeTimeScaled", b_QTMakeTimeScaled),
    BFN("_QTGetTimeRecord", b_QTGetTimeRecord),
    BFN("_QTGetTimeInterval", b_QTGetTimeInterval),
    BFN("_QTTimeCompare", b_QTTimeCompare),
    BFN("_QTTimeIncrement", b_QTTimeIncrement),
    BFN("_QTTimeDecrement", b_QTTimeDecrement),
    BFN("_QTStringFromTime", b_QTStringFromTime),
    BFN("_QTStringFromSMPTETime", b_QTStringFromSMPTETime),
    BFN("_QTTimeFromString", b_QTTimeFromString),
    BFN("_QTTimeIsIndefinite", b_QTTimeIsIndefinite),
    BFN("_QTMakeTimeRange", b_QTMakeTimeRange),
    BFN("_QTTimeRangeEnd", b_QTTimeRangeEnd),
    BFN("_QTTimeInTimeRange", b_QTTimeInTimeRange),
    BFN("_QTEqualTimeRanges", b_QTEqualTimeRanges),
    BFN("_QTUnionTimeRange", b_QTUnionTimeRange),
    BFN("_QTIntersectionTimeRange", b_QTIntersectionTimeRange),
    BFN("_QTStringFromTimeRange", b_QTStringFromTimeRange),
    BFN("_QTTimeRangeFromString", b_QTTimeRangeFromString),
};

void qt_qtkit_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
    qt_qtkit_objects_register();
    qt_controller_register();
}
