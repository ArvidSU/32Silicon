#import <AppKit/AppKit.h>

#include "qt_texts.h"
#include "objc.h"
#include "qt_qtkit.h"
#include "qt_rest.h"

#include <math.h>

enum {
    trackUsageInMovie = 1 << 1,
    trackUsageInPreview = 1 << 2,
    trackUsageInPoster = 1 << 3,
    kUserDataName = QT_FOURCC('n', 'a', 'm', 'e'),
    kTrackReferenceChapterList = QT_FOURCC('c', 'h', 'a', 'p'),
};

#define QTKIT_STRING(name) NSString *const name = @TEXT_##name;
QTOBJECT_CONSTANTS(QTKIT_STRING)
#define QTKIT_VALUE(name, value) NSString *const name = @value;
QTOBJECT_VALUES(QTKIT_VALUE)

static NSString *fourcc_string(uint32_t code)
{
    char text[5] = {(char)(code >> 24), (char)(code >> 16), (char)(code >> 8), (char)code, 0};
    return [[[NSString alloc] initWithBytes:text length:4 encoding:NSMacOSRomanStringEncoding] autorelease];
}

uint32_t qtk_fourcc_code(NSString *text)
{
    if (![text isKindOfClass:[NSString class]]) return 0;
    NSData *bytes = [text dataUsingEncoding:NSMacOSRomanStringEncoding];
    if ([bytes length] != 4) return 0;
    const uint8_t *b = [bytes bytes];
    return QT_FOURCC(b[0], b[1], b[2], b[3]);
}

NSString *qtk_fourcc_string(uint32_t code) { return fourcc_string(code); }

NSString *qtk_ostype_string(uint32_t code)
{
    char text[4];
    NSUInteger n = 0;
    for (int shift = 24; shift >= 0; shift -= 8) {
        if (n || (code >> shift & 0xff)) text[n++] = (char)(code >> shift);
    }
    return [[[NSString alloc] initWithBytes:text length:n encoding:NSMacOSRomanStringEncoding] autorelease];
}

uint32_t qtk_ostype_code(NSString *text)
{
    if (![text isKindOfClass:[NSString class]]) return 0;
    NSData *bytes = [text dataUsingEncoding:NSMacOSRomanStringEncoding allowLossyConversion:YES];
    uint32_t code = 0;
    for (NSUInteger k = 0; k < [bytes length] && k < 4; ++k) code = code << 8 | ((const uint8_t *)[bytes bytes])[k];
    return code;
}

static BOOL fail(NSError **error, int32_t code)
{
    if (error) *error = qtk_error(code);
    return NO;
}

static NSString *track_display_name(struct qt_track *t)
{
    NSString *name = qtk_user_text(t->userdata, kUserDataName, 0);
    if (name) return name;
    uint32_t type = t->media ? t->media->type : 0;
    if (type == QT_FOURCC('v', 'i', 'd', 'e')) return @"Video Track";
    if (type == QT_FOURCC('s', 'o', 'u', 'n')) return @"Sound Track";
    if (type == QT_FOURCC('t', 'e', 'x', 't')) return @"Text Track";
    return [NSString stringWithFormat:@"%@ Track", type ? fourcc_string(type) : @"Empty"];
}

static uint32_t desc32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static int is_chapter_track(struct qt_track *t)
{
    struct qt_movie *m = t->movie;
    for (int k = 0; k < m->ntracks; ++k) {
        for (int r = 0; r < m->tracks[k]->ntrefs; ++r) {
            const struct qt_tref *ref = &m->tracks[k]->trefs[r];
            if (ref->type != kTrackReferenceChapterList) continue;
            for (int i = 0; i < ref->count; ++i)
                if (ref->ids[i] == t->id) return 1;
        }
    }
    return 0;
}

static int64_t track_offset(struct qt_track *t)
{
    int64_t offset = 0;
    for (int k = 0; k < t->nedits && t->edits[k].media_time < 0; ++k) offset += t->edits[k].duration;
    return offset;
}

@implementation QTTrack
+ (id)trackWithQuickTimeTrack:(uint32_t)track error:(NSError **)error
{
    return [[[self alloc] initWithQuickTimeTrack:track error:error] autorelease];
}

- (id)initWithQuickTimeTrack:(uint32_t)track error:(NSError **)error
{
    struct qt_track *t = qt_track_of(track);
    if (!t) {
        fail(error, invalidTrack);
        [self release];
        return nil;
    }
    return [self s32_initWithTrack:track movie:qtk_movie_object(t->movie->handle)];
}

- (id)s32_initWithTrack:(uint32_t)track movie:(QTMovie *)movie
{
    if ((self = [super init])) {
        _track = track;
        _movie = [movie retain];
    }
    return self;
}

- (void)dealloc
{
    [_movie release];
    [super dealloc];
}

- (BOOL)isEqual:(id)object { return [object isKindOfClass:[QTTrack class]] && ((QTTrack *)object)->_track == _track; }
- (NSUInteger)hash { return _track; }

- (uint32_t)quickTimeTrack
{
    qtk_require_full(_movie);
    return _track;
}

- (QTMovie *)movie { return _movie; }

- (QTMedia *)media
{
    struct qt_track *t = qt_track_of(_track);
    return t && t->media ? [QTMedia mediaWithQuickTimeMedia:t->media->handle error:NULL] : nil;
}

- (BOOL)isEnabled
{
    struct qt_track *t = qt_track_of(_track);
    return t && t->enabled;
}

- (void)setEnabled:(BOOL)enabled
{
    const uint32_t args[] = {_track, enabled != 0};
    if (qt_track_of(_track)) qt_toolbox("_SetTrackEnabled", args, 2);
}

- (BOOL)isExcludedFromAutoSelection { return NO; }

- (float)volume
{
    struct qt_track *t = qt_track_of(_track);
    return t ? qt_track_gain(t) : 0;
}

- (void)setVolume:(float)volume
{
    uint32_t args[] = {_track, 0, 0};
    memcpy(&args[1], &volume, 4);
    if (qt_track_of(_track)) qt_toolbox("_SetTrackAudioGain", args, 3);
}

- (id)attributeForKey:(NSString *)key
{
    struct qt_track *t = qt_track_of(_track);
    if (!t || ![key isKindOfClass:[NSString class]]) return nil;
    struct qt_movie *m = t->movie;
    if ([key isEqualToString:QTTrackBoundsAttribute]) {
        double a = t->matrix[0] / 65536.0, d = t->matrix[4] / 65536.0;
        return [NSValue valueWithRect:NSMakeRect(t->matrix[6] / 65536.0, t->matrix[7] / 65536.0,
                                                 t->width / 65536.0 * a, t->height / 65536.0 * d)];
    }
    if ([key isEqualToString:QTTrackCreationTimeAttribute]) return qtk_mac_date(t->created);
    if ([key isEqualToString:QTTrackModificationTimeAttribute]) return qtk_mac_date(t->modified);
    if ([key isEqualToString:QTTrackDimensionsAttribute])
        return [NSValue valueWithSize:NSMakeSize(t->width / 65536.0, t->height / 65536.0)];
    if ([key isEqualToString:QTTrackDisplayNameAttribute]) return track_display_name(t);
    if ([key isEqualToString:QTTrackEnabledAttribute]) return [NSNumber numberWithBool:t->enabled != 0];
    if ([key isEqualToString:QTTrackFormatSummaryAttribute]) return qt_media_audible(t->media ? t->media->type : 0) ? [self audioFormatString] : [self videoFormatString];
    if ([key isEqualToString:QTTrackIsChapterTrackAttribute]) return [NSNumber numberWithBool:is_chapter_track(t)];
    if ([key isEqualToString:QTTrackHasApertureModeDimensionsAttribute]) return [NSNumber numberWithBool:t->has_aperture != 0];
    if ([key isEqualToString:QTTrackIDAttribute]) return [NSNumber numberWithLong:(long)t->id];
    if ([key isEqualToString:QTTrackLayerAttribute]) return [NSNumber numberWithShort:t->layer];
    if ([key isEqualToString:QTTrackMediaTypeAttribute]) return t->media ? fourcc_string(t->media->type) : nil;
    if ([key isEqualToString:QTTrackRangeAttribute]) {
        int64_t offset = track_offset(t);
        return [NSValue valueWithQTTimeRange:make_range(make_time(offset, m->scale, 0),
                                                        make_time(qt_track_duration(t) - offset, m->scale, 0))];
    }
    if ([key isEqualToString:QTTrackTimeScaleAttribute]) return [NSNumber numberWithLong:m->scale];
    if ([key isEqualToString:QTTrackUsageInMovieAttribute])
        return [NSNumber numberWithBool:(t->usage & trackUsageInMovie) != 0];
    if ([key isEqualToString:QTTrackUsageInPosterAttribute])
        return [NSNumber numberWithBool:(t->usage & trackUsageInPoster) != 0];
    if ([key isEqualToString:QTTrackUsageInPreviewAttribute])
        return [NSNumber numberWithBool:(t->usage & trackUsageInPreview) != 0];
    if ([key isEqualToString:QTTrackVolumeAttribute]) return [NSNumber numberWithFloat:[self volume]];
    return nil;
}

static void set_usage(uint32_t track, struct qt_track *t, uint32_t bit, BOOL on)
{
    const uint32_t args[] = {track, on ? (t->usage | bit) : (t->usage & ~bit)};
    qt_toolbox("_SetTrackUsage", args, 2);
}

- (void)setAttribute:(id)value forKey:(NSString *)key
{
    struct qt_track *t = qt_track_of(_track);
    if (!t || ![key isKindOfClass:[NSString class]]) return;
    BOOL full = ![_movie s32_forPlayback];
    if ([key isEqualToString:QTTrackEnabledAttribute] && [value respondsToSelector:@selector(boolValue)])
        [self setEnabled:[value boolValue]];
    else if ([key isEqualToString:QTTrackVolumeAttribute] && [value respondsToSelector:@selector(floatValue)])
        [self setVolume:[value floatValue]];
    else if (!full)
        return;
    else if ([key isEqualToString:QTTrackDimensionsAttribute] && [value isKindOfClass:[NSValue class]]) {
        NSSize size = [value sizeValue];
        const uint32_t args[] = {_track, (uint32_t)lround(size.width * 65536.0), (uint32_t)lround(size.height * 65536.0)};
        qt_toolbox("_SetTrackDimensions", args, 3);
    } else if ([key isEqualToString:QTTrackDisplayNameAttribute])
        qtk_set_user_text(t->userdata, kUserDataName, 0, value);
    else if ([key isEqualToString:QTTrackLayerAttribute] && [value respondsToSelector:@selector(shortValue)]) {
        const uint32_t args[] = {_track, (uint32_t)(int32_t)[value shortValue]};
        qt_toolbox("_SetTrackLayer", args, 2);
    } else if ([key isEqualToString:QTTrackRangeAttribute] && [value isKindOfClass:[NSValue class]]) {
        const uint32_t args[] = {_track, (uint32_t)time_in_scale([value QTTimeRangeValue].time, t->movie->scale)};
        qt_toolbox("_SetTrackOffset", args, 2);
    } else if ([key isEqualToString:QTTrackUsageInMovieAttribute] && [value respondsToSelector:@selector(boolValue)])
        set_usage(_track, t, trackUsageInMovie, [value boolValue]);
    else if ([key isEqualToString:QTTrackUsageInPosterAttribute] && [value respondsToSelector:@selector(boolValue)])
        set_usage(_track, t, trackUsageInPoster, [value boolValue]);
    else if ([key isEqualToString:QTTrackUsageInPreviewAttribute] && [value respondsToSelector:@selector(boolValue)])
        set_usage(_track, t, trackUsageInPreview, [value boolValue]);
}

- (NSDictionary *)trackAttributes
{
    NSMutableDictionary *all = [NSMutableDictionary dictionary];
    NSString *keys[] = {QTTrackBoundsAttribute, QTTrackCreationTimeAttribute, QTTrackDimensionsAttribute,
                        QTTrackDisplayNameAttribute, QTTrackEnabledAttribute, QTTrackFormatSummaryAttribute,
                        QTTrackIsChapterTrackAttribute, QTTrackHasApertureModeDimensionsAttribute, QTTrackIDAttribute,
                        QTTrackLayerAttribute, QTTrackMediaTypeAttribute, QTTrackModificationTimeAttribute,
                        QTTrackRangeAttribute, QTTrackTimeScaleAttribute, QTTrackUsageInMovieAttribute,
                        QTTrackUsageInPosterAttribute, QTTrackUsageInPreviewAttribute, QTTrackVolumeAttribute};
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k) {
        id value = [self attributeForKey:keys[k]];
        if (value) [all setObject:value forKey:keys[k]];
    }
    return all;
}

- (void)setTrackAttributes:(NSDictionary *)attributes
{
    for (NSString *key in attributes) [self setAttribute:[attributes objectForKey:key] forKey:key];
}

- (NSString *)mediaType
{
    struct qt_track *t = qt_track_of(_track);
    return t && t->media ? fourcc_string(t->media->type) : nil;
}

- (BOOL)hasMPEGCharacteristics
{
    struct qt_track *t = qt_track_of(_track);
    return t && t->media && t->media->type == QT_FOURCC('M', 'P', 'E', 'G');
}

static int visual_description(const struct qt_media *md)
{
    return md && md->ndescs && qt_media_visual(md->type) && md->descs[0].size >= 86;
}

- (NSString *)codecName
{
    struct qt_track *t = qt_track_of(_track);
    struct qt_media *md = t ? t->media : NULL;
    if (!md || !md->ndescs || md->descs[0].size < 8) return nil;
    if (qt_media_audible(md->type)) {
        NSString *text = [[[self audioFormatString] componentsSeparatedByString:@", "] objectAtIndex:0];
        NSRange bits = [text rangeOfString:@"-bit "];
        return bits.length ? [text substringFromIndex:NSMaxRange(bits)] : text;
    }
    uint32_t type = desc32(md->descs[0].bytes + 4);
    const char *name = visual_description(md) ? qt_image_format_name(type) : NULL;
    return name ? [NSString stringWithUTF8String:name] : fourcc_string(type);
}

- (NSString *)videoFormatString
{
    struct qt_track *t = qt_track_of(_track);
    struct qt_media *md = t ? t->media : NULL;
    if (!visual_description(md)) return [self codecName];
    return [(NSString *)qt_image_summary(md->descs[0].bytes, 1) autorelease];
}

- (NSString *)audioFormatString
{
    struct qt_track *t = qt_track_of(_track);
    struct qt_media *md = t ? t->media : NULL;
    if (!md || !md->ndescs || !qt_media_audible(md->type)) return nil;
    uint32_t h = qt_handle_from(md->descs[0].bytes, md->descs[0].size);
    uint32_t out = gcalloc(1, 4);
    const uint32_t args[] = {h, QT_FOURCC('s', 'd', 'e', 's'), QT_FOURCC('t', 'e', 'x', 't'), 4, out, 0};
    NSString *text = nil;
    if (!(int32_t)qt_toolbox("_QTSoundDescriptionGetProperty", args, 6) && gr32(out)) {
        text = [[(NSString *)s32_objc_from_guest(gr32(out)) copy] autorelease];
        CFRelease(s32_objc_from_guest(gr32(out)));
    }
    gfree(out);
    s32_handle_dispose(h);
    return text ? text : fourcc_string(desc32(md->descs[0].bytes + 4));
}

- (long)dataRate
{
    struct qt_track *t = qt_track_of(_track);
    struct qt_media *md = t ? t->media : NULL;
    if (!md || md->duration <= 0 || md->scale <= 0) return 0;
    int64_t size = 0;
    for (int r = 0; r < md->nruns; ++r) size += (int64_t)md->runs[r].size * md->runs[r].count;
    return (long)((double)size * md->scale / (double)md->duration);
}

- (NSDictionary *)annotations
{
    struct qt_track *t = qt_track_of(_track);
    NSMutableDictionary *all = [NSMutableDictionary dictionary];
    uint32_t common, udta;
    for (unsigned k = 0; t && qt_metadata_common_key(k, &common, &udta); ++k) {
        NSString *text = udta ? qtk_user_text(t->userdata, udta, 1) : nil;
        if ([text length]) [all setObject:text forKey:fourcc_string(common)];
    }
    return all;
}

- (NSArray *)streams { return [NSArray array]; }

- (uint32_t)copyMetaData
{
    uint32_t out = gcalloc(1, 4);
    const uint32_t args[] = {_track, out};
    uint32_t ref = qt_track_of(_track) && !(int32_t)qt_toolbox("_QTCopyTrackMetaData", args, 2) ? gr32(out) : 0;
    gfree(out);
    return ref;
}

static int32_t movie_scale(QTTrack *track)
{
    struct qt_track *t = qt_track_of([track quickTimeTrack]);
    return t ? t->movie->scale : 600;
}

static void edited(QTTrack *self) { [[self movie] s32_edited]; }

- (void)insertSegmentOfTrack:(QTTrack *)track timeRange:(QTKitRange)range atTime:(QTKitTime)time
{
    qtk_require_editable(_movie);
    if (![track isKindOfClass:[QTTrack class]]) return;
    const uint32_t args[] = {[track quickTimeTrack], _track, (uint32_t)time_in_scale(range.time, movie_scale(track)),
                             (uint32_t)time_in_scale(range.duration, movie_scale(track)),
                             (uint32_t)time_in_scale(time, movie_scale(self))};
    qt_toolbox("_InsertTrackSegment", args, 5);
    edited(self);
}

- (void)insertSegmentOfTrack:(QTTrack *)track fromRange:(QTKitRange)srcRange scaledToRange:(QTKitRange)dstRange
{
    qtk_require_editable(_movie);
    if (![track isKindOfClass:[QTTrack class]]) return;
    int32_t scale = movie_scale(self), at = time_in_scale(dstRange.time, scale);
    const uint32_t args[] = {[track quickTimeTrack], _track, (uint32_t)time_in_scale(srcRange.time, movie_scale(track)),
                             (uint32_t)time_in_scale(srcRange.duration, movie_scale(track)), (uint32_t)at};
    if (!qt_toolbox("_InsertTrackSegment", args, 5)) {
        const uint32_t scaled[] = {_track, (uint32_t)at, (uint32_t)time_in_scale(srcRange.duration, scale),
                                   (uint32_t)time_in_scale(dstRange.duration, scale)};
        qt_toolbox("_ScaleTrackSegment", scaled, 4);
    }
    edited(self);
}

- (void)insertEmptySegmentAt:(QTKitRange)range
{
    qtk_require_editable(_movie);
    int32_t scale = movie_scale(self);
    const uint32_t args[] = {_track, (uint32_t)time_in_scale(range.time, scale), (uint32_t)time_in_scale(range.duration, scale)};
    qt_toolbox("_InsertEmptyTrackSegment", args, 3);
    edited(self);
}

- (void)deleteSegment:(QTKitRange)segment
{
    qtk_require_editable(_movie);
    int32_t scale = movie_scale(self);
    const uint32_t args[] = {_track, (uint32_t)time_in_scale(segment.time, scale),
                             (uint32_t)time_in_scale(segment.duration, scale)};
    qt_toolbox("_DeleteTrackSegment", args, 3);
    edited(self);
}

- (void)scaleSegment:(QTKitRange)segment newDuration:(QTKitTime)newDuration
{
    qtk_require_editable(_movie);
    int32_t scale = movie_scale(self);
    const uint32_t args[] = {_track, (uint32_t)time_in_scale(segment.time, scale),
                             (uint32_t)time_in_scale(segment.duration, scale), (uint32_t)time_in_scale(newDuration, scale)};
    qt_toolbox("_ScaleTrackSegment", args, 4);
    edited(self);
}

- (void)addImage:(NSImage *)image forDuration:(QTKitTime)duration withAttributes:(NSDictionary *)attributes
{
    qtk_require_full(_movie);
}

static int32_t *aperture_slot(struct qt_track *t, NSString *mode)
{
    if ([mode isEqual:QTMovieApertureModeClean]) return t->clean;
    if ([mode isEqual:QTMovieApertureModeProduction]) return t->production;
    if ([mode isEqual:QTMovieApertureModeEncodedPixels]) return t->encoded;
    return NULL;
}

- (NSSize)apertureModeDimensionsForMode:(NSString *)mode
{
    qtk_require_full(_movie);
    struct qt_track *t = qt_track_of(_track);
    if (!t) return NSZeroSize;
    int32_t *slot = t->has_aperture ? aperture_slot(t, mode) : NULL;
    if (slot) return NSMakeSize(slot[0] / 65536.0, slot[1] / 65536.0);
    return NSMakeSize(t->width / 65536.0, t->height / 65536.0);
}

- (void)setApertureModeDimensions:(NSSize)dimensions forMode:(NSString *)mode
{
    qtk_require_full(_movie);
    struct qt_track *t = qt_track_of(_track);
    if (!t) return;
    int32_t w = (int32_t)lround(dimensions.width * 65536.0), h = (int32_t)lround(dimensions.height * 65536.0);
    if ([mode isEqual:QTMovieApertureModeClassic]) {
        t->width = w;
        t->height = h;
    } else {
        int32_t *slot = aperture_slot(t, mode);
        if (!slot) return;
        if (!t->has_aperture) {
            t->clean[0] = t->production[0] = t->encoded[0] = t->width;
            t->clean[1] = t->production[1] = t->encoded[1] = t->height;
        }
        slot[0] = w;
        slot[1] = h;
        t->has_aperture = 1;
    }
    if (t->movie) qt_movie_touch(t->movie);
}

- (void)generateApertureModeDimensions
{
    qtk_require_full(_movie);
    qt_toolbox("_GenerateTrackApertureModeDimensions", &_track, 1);
}

- (void)removeApertureModeDimensions
{
    qtk_require_full(_movie);
    qt_toolbox("_RemoveTrackApertureModeDimensions", &_track, 1);
}
@end

@implementation QTMedia
+ (id)mediaWithQuickTimeMedia:(uint32_t)media error:(NSError **)error
{
    return [[[self alloc] initWithQuickTimeMedia:media error:error] autorelease];
}

- (id)initWithQuickTimeMedia:(uint32_t)media error:(NSError **)error
{
    struct qt_media *md = qt_media_of(media);
    if (!md || !md->track) {
        fail(error, invalidMedia);
        [self release];
        return nil;
    }
    if ((self = [super init])) {
        _media = media;
        _track = [[QTTrack alloc] s32_initWithTrack:md->track->handle movie:qtk_movie_object(md->track->movie->handle)];
    }
    return self;
}

- (void)dealloc
{
    [_track release];
    [super dealloc];
}

- (BOOL)isEqual:(id)object { return [object isKindOfClass:[QTMedia class]] && ((QTMedia *)object)->_media == _media; }
- (NSUInteger)hash { return _media; }

- (uint32_t)quickTimeMedia
{
    qtk_require_full([_track movie]);
    return _media;
}

- (QTTrack *)track { return _track; }

- (id)attributeForKey:(NSString *)key
{
    struct qt_media *md = qt_media_of(_media);
    if (!md || ![key isKindOfClass:[NSString class]]) return nil;
    if ([key isEqualToString:QTMediaCreationTimeAttribute]) return qtk_mac_date(md->created);
    if ([key isEqualToString:QTMediaModificationTimeAttribute]) return qtk_mac_date(md->modified);
    if ([key isEqualToString:QTMediaDurationAttribute])
        return [NSValue valueWithQTTime:make_time(md->duration, md->scale, 0)];
    if ([key isEqualToString:QTMediaSampleCountAttribute]) {
        uint32_t media = _media;
        return [NSNumber numberWithLong:(long)(int32_t)qt_toolbox("_GetMediaSampleCount", &media, 1)];
    }
    if ([key isEqualToString:QTMediaQualityAttribute]) return [NSNumber numberWithShort:md->quality];
    if ([key isEqualToString:QTMediaTimeScaleAttribute]) return [NSNumber numberWithLong:md->scale];
    if ([key isEqualToString:QTMediaTypeAttribute]) return fourcc_string(md->type);
    return nil;
}

- (void)setAttribute:(id)value forKey:(NSString *)key
{
    if (!qt_media_of(_media) || [[_track movie] s32_forPlayback]) return;
    if ([key isEqualToString:QTMediaQualityAttribute] && [value respondsToSelector:@selector(shortValue)]) {
        const uint32_t args[] = {_media, (uint32_t)(int32_t)[value shortValue]};
        qt_toolbox("_SetMediaQuality", args, 2);
    } else if ([key isEqualToString:QTMediaTimeScaleAttribute] && [value respondsToSelector:@selector(longValue)]) {
        const uint32_t args[] = {_media, (uint32_t)[value longValue]};
        qt_toolbox("_SetMediaTimeScale", args, 2);
    }
}

- (NSDictionary *)mediaAttributes
{
    NSMutableDictionary *all = [NSMutableDictionary dictionary];
    NSString *keys[] = {QTMediaCreationTimeAttribute, QTMediaDurationAttribute, QTMediaModificationTimeAttribute,
                        QTMediaSampleCountAttribute, QTMediaQualityAttribute, QTMediaTimeScaleAttribute,
                        QTMediaTypeAttribute};
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k) {
        id value = [self attributeForKey:keys[k]];
        if (value) [all setObject:value forKey:keys[k]];
    }
    return all;
}

- (void)setMediaAttributes:(NSDictionary *)attributes
{
    for (NSString *key in attributes) [self setAttribute:[attributes objectForKey:key] forKey:key];
}

- (BOOL)hasCharacteristic:(NSString *)characteristic
{
    struct qt_media *md = qt_media_of(_media);
    return md && qt_media_has_characteristic(md, qtk_fourcc_code(characteristic));
}
@end

static uint32_t copy_handle(uint32_t h)
{
    return h && gr32(h) ? qt_handle_from(qt_handle_data(h), s32_handle_size(h)) : s32_handle_new(0, 0);
}

static void append_extension(uint32_t ref, uint32_t type, NSString *text)
{
    NSData *bytes = [text dataUsingEncoding:NSMacOSRomanStringEncoding allowLossyConversion:YES];
    uint32_t length = [bytes length] > 255 ? 255 : (uint32_t)[bytes length], old = s32_handle_size(ref);
    if (s32_handle_resize(ref, old + 9 + length)) return;
    uint8_t *p = (uint8_t *)qt_handle_data(ref) + old;
    qt_put32(p, 9 + length);
    qt_put32(p + 4, type);
    p[8] = (uint8_t)length;
    memcpy(p + 9, [bytes bytes], length);
}

@implementation QTDataReference
+ (id)dataReferenceWithDataRef:(uint32_t)dataRef type:(NSString *)type
{
    return [[[self alloc] initWithDataRef:dataRef type:type] autorelease];
}

+ (id)dataReferenceWithDataRefData:(NSData *)dataRefData type:(NSString *)type
{
    return [[[self alloc] initWithDataRefData:dataRefData type:type] autorelease];
}

+ (id)dataReferenceWithReferenceToFile:(NSString *)fileName
{
    return [[[self alloc] initWithReferenceToFile:fileName] autorelease];
}

+ (id)dataReferenceWithReferenceToURL:(NSURL *)url { return [[[self alloc] initWithReferenceToURL:url] autorelease]; }

+ (id)dataReferenceWithReferenceToData:(NSData *)data { return [[[self alloc] initWithReferenceToData:data] autorelease]; }

+ (id)dataReferenceWithReferenceToData:(NSData *)data name:(NSString *)name MIMEType:(NSString *)MIMEType
{
    return [[[self alloc] initWithReferenceToData:data name:name MIMEType:MIMEType] autorelease];
}

- (id)s32_initWithHandle:(uint32_t)ref type:(NSString *)type
{
    if ((self = [super init])) {
        _ref = ref;
        _type = [type copy];
    }
    return self;
}

- (id)initWithDataRef:(uint32_t)dataRef type:(NSString *)type { return [self s32_initWithHandle:copy_handle(dataRef) type:type]; }

- (id)initWithDataRefData:(NSData *)dataRefData type:(NSString *)type
{
    uint32_t ref = [dataRefData isKindOfClass:[NSData class]]
                       ? qt_handle_from([dataRefData bytes], (uint32_t)[dataRefData length])
                       : s32_handle_new(0, 0);
    return [self s32_initWithHandle:ref type:type];
}

- (id)initWithReferenceToFile:(NSString *)fileName
{
    if (![fileName isKindOfClass:[NSString class]]) {
        [self release];
        return nil;
    }
    return [self s32_initWithHandle:qt_dataref_for_path([fileName fileSystemRepresentation]) type:QTDataReferenceTypeFile];
}

- (id)initWithReferenceToURL:(NSURL *)url
{
    if (![url isKindOfClass:[NSURL class]]) {
        [self release];
        return nil;
    }
    if ([url isFileURL]) return [self initWithReferenceToFile:[url path]];
    const char *text = [[url absoluteString] UTF8String];
    return [self s32_initWithHandle:qt_handle_from(text, (uint32_t)strlen(text) + 1) type:QTDataReferenceTypeURL];
}

- (id)initWithReferenceToData:(NSData *)data { return [self initWithReferenceToData:data name:nil MIMEType:nil]; }

- (id)initWithReferenceToData:(NSData *)data name:(NSString *)name MIMEType:(NSString *)MIMEType
{
    if (![data isKindOfClass:[NSData class]]) {
        [self release];
        return nil;
    }
    uint32_t bytes = qt_handle_from([data bytes], (uint32_t)[data length]);
    uint32_t ref = qt_handle_from(&bytes, 4);
    if ([name isKindOfClass:[NSString class]]) append_extension(ref, QT_FOURCC('f', 'n', 'a', 'm'), name);
    if ([MIMEType isKindOfClass:[NSString class]]) append_extension(ref, QT_FOURCC('m', 'i', 'm', 'e'), MIMEType);
    if ((self = [self s32_initWithHandle:ref type:QTDataReferenceTypeHandle])) {
        _data = bytes;
        _name = [name copy];
        _mime = [MIMEType copy];
    }
    return self;
}

- (void)dealloc
{
    s32_handle_dispose(_ref);
    if (_data) s32_handle_dispose(_data);
    [_type release];
    [_name release];
    [_mime release];
    [super dealloc];
}

- (uint32_t)dataRef { return _ref; }

- (NSData *)dataRefData
{
    return [NSData dataWithBytes:qt_handle_data(_ref) length:_ref ? s32_handle_size(_ref) : 0];
}

- (NSString *)dataRefType { return _type; }

- (NSString *)referenceFile
{
    char path[PATH_MAX];
    uint32_t type = qtk_fourcc_code(_type);
    if (type == HandleDataHandlerSubType || type == PointerDataHandlerSubType) return nil;
    return qt_dataref_path(_ref, type, path, sizeof(path)) ? [NSString stringWithUTF8String:path] : nil;
}

- (NSURL *)referenceURL
{
    if ([_type isEqualToString:QTDataReferenceTypeURL] && _ref && s32_handle_size(_ref)) {
        NSString *text = [[[NSString alloc] initWithBytes:qt_handle_data(_ref)
                                                   length:strnlen(qt_handle_data(_ref), s32_handle_size(_ref))
                                                 encoding:NSUTF8StringEncoding] autorelease];
        return text ? [NSURL URLWithString:text] : nil;
    }
    NSString *file = [self referenceFile];
    return file ? [NSURL fileURLWithPath:file] : nil;
}

- (NSData *)referenceData
{
    if (![_type isEqualToString:QTDataReferenceTypeHandle] || !_ref || s32_handle_size(_ref) < 4) return nil;
    uint32_t h = gr32(gr32(_ref));
    return h && gr32(h) ? [NSData dataWithBytes:qt_handle_data(h) length:s32_handle_size(h)] : [NSData data];
}

- (NSString *)name { return _name; }
- (NSString *)MIMEType { return _mime; }

- (void)setDataRef:(uint32_t)dataRef
{
    s32_handle_dispose(_ref);
    _ref = copy_handle(dataRef);
}

- (void)setDataRefType:(NSString *)type
{
    [_type release];
    _type = [type copy];
}

- (id)initWithCoder:(NSCoder *)coder
{
    if (![coder allowsKeyedCoding]) {
        [self release];
        [NSException raise:NSInvalidArgumentException format:@"QTDataReference only supports keyed coding"];
        return nil;
    }
    NSData *data = [coder decodeObjectForKey:@"dataRefData"];
    if ((self = [self initWithDataRefData:data type:[coder decodeObjectForKey:@"dataRefType"]])) {
        _name = [[coder decodeObjectForKey:@"name"] copy];
        _mime = [[coder decodeObjectForKey:@"MIMEType"] copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder
{
    if (![coder allowsKeyedCoding])
        [NSException raise:NSInvalidArgumentException format:@"QTDataReference only supports keyed coding"];
    [coder encodeObject:[self dataRefData] forKey:@"dataRefData"];
    [coder encodeObject:_type forKey:@"dataRefType"];
    if (_name) [coder encodeObject:_name forKey:@"name"];
    if (_mime) [coder encodeObject:_mime forKey:@"MIMEType"];
}
@end

#define QTKIT_INIT(name, ...)                                                                                          \
    static void init_##name(uint32_t address) { gw32(address, s32_objc_to_guest(name)); }
QTOBJECT_CONSTANTS(QTKIT_INIT)
QTOBJECT_VALUES(QTKIT_INIT)
#define QTKIT_ENTRY(name, ...) BDATA("_" #name, 4, init_##name),

BRIDGE(b_QTStringForOSType) { R32(c, s32_objc_to_guest(qtk_ostype_string(A(c, 0)))); }
BRIDGE(b_QTOSTypeForString) { R32(c, qtk_ostype_code((id)s32_objc_from_guest(A(c, 0)))); }

static const struct bridge_def defs[] = {
    QTOBJECT_CONSTANTS(QTKIT_ENTRY)
    QTOBJECT_VALUES(QTKIT_ENTRY)
    BFN("_QTStringForOSType", b_QTStringForOSType),
    BFN("_QTOSTypeForString", b_QTOSTypeForString),
};

void qt_qtkit_objects_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
