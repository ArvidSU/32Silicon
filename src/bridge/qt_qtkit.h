#ifndef S32_QT_QTKIT_H
#define S32_QT_QTKIT_H

#import <Foundation/Foundation.h>

#include "qt_movie.h"

#include <stdint.h>
#include <string.h>

enum {
    kQTTimeIsIndefinite = 1 << 0,
    kMovieLoadStateComplete = 100000,
};

typedef struct qtkit_time {
    uint8_t value[8];
    int32_t scale;
    int32_t flags;
} QTKitTime;

typedef struct qtkit_range {
    QTKitTime time;
    QTKitTime duration;
} QTKitRange;

static inline QTKitTime make_time(int64_t value, int32_t scale, int32_t flags)
{
    QTKitTime t;
    memcpy(t.value, &value, 8);
    t.scale = scale;
    t.flags = flags;
    return t;
}

static inline int64_t time_value(QTKitTime t)
{
    int64_t v;
    memcpy(&v, t.value, 8);
    return v;
}

static inline QTKitTime rescale_time(QTKitTime t, int32_t scale)
{
    if (scale <= 0 || t.scale == scale) return t;
    if (t.flags & kQTTimeIsIndefinite) return make_time(0, scale, t.flags);
    return make_time(t.scale > 0 ? qt_rescale(time_value(t), t.scale, scale) : 0, scale, t.flags);
}

static inline int compare_time(QTKitTime a, QTKitTime b)
{
    int ai = (a.flags & kQTTimeIsIndefinite) != 0, bi = (b.flags & kQTTimeIsIndefinite) != 0;
    if (ai || bi) return ai == bi ? 0 : ai ? 1 : -1;
    __int128 x = (__int128)time_value(a) * (b.scale > 0 ? b.scale : 1);
    __int128 y = (__int128)time_value(b) * (a.scale > 0 ? a.scale : 1);
    return x < y ? -1 : x > y ? 1 : 0;
}

static inline QTKitTime add_time(QTKitTime a, QTKitTime b, int sign)
{
    if ((a.flags | b.flags) & kQTTimeIsIndefinite) return make_time(0, a.scale > 0 ? a.scale : 1, kQTTimeIsIndefinite);
    int32_t scale = a.scale > 0 ? a.scale : b.scale;
    return make_time(time_value(rescale_time(a, scale)) + sign * time_value(rescale_time(b, scale)), scale, 0);
}

static inline QTKitRange make_range(QTKitTime time, QTKitTime duration)
{
    QTKitRange r = {time, duration};
    return r;
}

static inline int32_t time_in_scale(QTKitTime t, int32_t scale) { return (int32_t)time_value(rescale_time(t, scale)); }

#define QTMOVIE_CONSTANTS(X)                                                                                          \
    X(QTMoviePasteboardType) X(QTMovieEditabilityDidChangeNotification) X(QTMovieEditedNotification)                  \
    X(QTMovieLoadStateDidChangeNotification) X(QTMovieLoopModeDidChangeNotification)                                  \
    X(QTMovieMessageStringPostedNotification) X(QTMovieRateDidChangeNotification)                                     \
    X(QTMovieSelectionDidChangeNotification) X(QTMovieNaturalSizeDidChangeNotification)                               \
    X(QTMovieSizeDidChangeNotification) X(QTMovieStatusStringPostedNotification) X(QTMovieTimeDidChangeNotification)  \
    X(QTMovieVolumeDidChangeNotification) X(QTMovieDidEndNotification) X(QTMovieChapterDidChangeNotification)         \
    X(QTMovieChapterListDidChangeNotification) X(QTMovieEnterFullScreenRequestNotification)                           \
    X(QTMovieExitFullScreenRequestNotification) X(QTMovieCloseWindowRequestNotification)                              \
    X(QTMovieApertureModeDidChangeNotification) X(QTMovieMessageNotificationParameter)                                \
    X(QTMovieRateDidChangeNotificationParameter) X(QTMovieStatusFlagsNotificationParameter)                           \
    X(QTMovieStatusCodeNotificationParameter) X(QTMovieStatusStringNotificationParameter)                             \
    X(QTMovieTargetIDNotificationParameter) X(QTMovieTargetNameNotificationParameter) X(QTMovieExport)                \
    X(QTMovieExportType) X(QTMovieFlatten) X(QTMovieExportSettings) X(QTMovieExportManufacturer)                      \
    X(QTAddImageCodecType) X(QTAddImageCodecQuality) X(QTMovieDataReferenceAttribute) X(QTMoviePasteboardAttribute)   \
    X(QTMovieDataAttribute) X(QTMovieFileOffsetAttribute) X(QTMovieDontInteractWithUserAttribute)                     \
    X(QTMovieResolveDataRefsAttribute) X(QTMovieAskUnresolvedDataRefsAttribute) X(QTMovieOpenAsyncOKAttribute)        \
    X(QTMovieOpenAsyncRequiredAttribute) X(QTMovieOpenForPlaybackAttribute) X(QTMovieApertureModeAttribute)           \
    X(QTMovieActiveSegmentAttribute) X(QTMovieAutoAlternatesAttribute) X(QTMovieCopyrightAttribute)                   \
    X(QTMovieCreationTimeAttribute) X(QTMovieCurrentSizeAttribute) X(QTMovieCurrentTimeAttribute)                     \
    X(QTMovieDataSizeAttribute) X(QTMovieDelegateAttribute) X(QTMovieDisplayNameAttribute)                            \
    X(QTMovieDurationAttribute) X(QTMovieEditableAttribute) X(QTMovieFileNameAttribute)                               \
    X(QTMovieHasApertureModeDimensionsAttribute) X(QTMovieHasAudioAttribute) X(QTMovieHasDurationAttribute)           \
    X(QTMovieHasVideoAttribute) X(QTMovieIsActiveAttribute) X(QTMovieIsInteractiveAttribute)                          \
    X(QTMovieIsLinearAttribute) X(QTMovieIsSteppableAttribute) X(QTMovieLoadStateAttribute)                           \
    X(QTMovieLoadStateErrorAttribute) X(QTMovieLoopsAttribute) X(QTMovieLoopsBackAndForthAttribute)                   \
    X(QTMovieModificationTimeAttribute) X(QTMovieMutedAttribute) X(QTMovieNaturalSizeAttribute)                       \
    X(QTMoviePlaysAllFramesAttribute) X(QTMoviePlaysSelectionOnlyAttribute) X(QTMoviePosterTimeAttribute)             \
    X(QTMoviePreferredMutedAttribute) X(QTMoviePreferredRateAttribute) X(QTMoviePreferredVolumeAttribute)             \
    X(QTMoviePreviewModeAttribute) X(QTMoviePreviewRangeAttribute) X(QTMovieRateAttribute)                            \
    X(QTMovieSelectionAttribute) X(QTMovieTimeScaleAttribute) X(QTMovieURLAttribute) X(QTMovieVolumeAttribute)        \
    X(QTMovieRateChangesPreservePitchAttribute) X(QTMovieFrameImageSize) X(QTMovieFrameImageType)                     \
    X(QTMovieFrameImageOpenGLContext) X(QTMovieFrameImagePixelFormat) X(QTMovieFrameImageRepresentationsType)         \
    X(QTMovieFrameImageDeinterlaceFields) X(QTMovieFrameImageHighQuality) X(QTMovieFrameImageSingleField)             \
    X(QTMovieFrameImageSessionMode) X(QTMovieUneditableException) X(QTDisallowedForInitializationPurposeException)    \
    X(QTMovieChapterName) X(QTMovieChapterStartTime) X(QTMovieChapterTargetTrackAttribute) X(QTKitErrorDomain)        \
    X(QTKitErrorValue) X(QTMovieBalanceDidChangeNotification) X(QTMovieBassDidChangeNotification)                     \
    X(QTMovieTrebleDidChangeNotification) X(QTMovieMutedDidChangeNotification) X(QTMoviePrerollCompleteNotification)  \
    X(QTMovieControllerDidChangeNotification) X(QTMovieErrorNotificationParameter) X(QTMovieExportFlags)              \
    X(QTMovieExportName) X(QTMovieExportSettingsPresetName) X(QTMovieExportSubType)                                   \
    X(QTMovieFrameImageForceNoVisualContexts) X(QTMovieMovieStructureAvailableCallbackAttribute)                      \
    X(QTMovieUsesPreferredLanguageAttribute) X(QTMovieVisualBackgroundColorAttribute)                                 \
    X(QTMovieVisualDrawsMovieBoxBackgroundColorAttribute) X(QTMovieVisualMovieBoxBackgroundColorAttribute)

#define QTMOVIE_VALUES(X)                                                                                             \
    X(QTMovieApertureModeClassic, "clas") X(QTMovieApertureModeClean, "clea")                                         \
    X(QTMovieApertureModeProduction, "prod") X(QTMovieApertureModeEncodedPixels, "enco")                              \
    X(QTMovieFrameImageTypeNSImage, "NSImage") X(QTMovieFrameImageTypeCGImageRef, "CGImageRef")                       \
    X(QTMovieFrameImageTypeCIImage, "CIImage") X(QTMovieFrameImageTypeCVPixelBufferRef, "CVPixelBufferRef")           \
    X(QTMovieFrameImageTypeCVOpenGLTextureRef, "CVOpenGLTextureRef") X(QTMovieViewMovieBinding, "movie")              \
    X(QTMovieViewControllerVisibleBinding, "controllerVisible") X(QTMovieViewFillColorBinding, "fillColor")           \
    X(QTMovieViewPreservesAspectRatioBinding, "preservesAspectRatio")

#define QTOBJECT_CONSTANTS(X)                                                                                         \
    X(QTTrackBoundsAttribute) X(QTTrackCreationTimeAttribute) X(QTTrackDimensionsAttribute)                           \
    X(QTTrackDisplayNameAttribute) X(QTTrackEnabledAttribute) X(QTTrackFormatSummaryAttribute)                        \
    X(QTTrackIsChapterTrackAttribute) X(QTTrackHasApertureModeDimensionsAttribute) X(QTTrackIDAttribute)              \
    X(QTTrackLayerAttribute) X(QTTrackMediaTypeAttribute) X(QTTrackModificationTimeAttribute)                         \
    X(QTTrackRangeAttribute) X(QTTrackTimeScaleAttribute) X(QTTrackUsageInMovieAttribute)                             \
    X(QTTrackUsageInPosterAttribute) X(QTTrackUsageInPreviewAttribute) X(QTTrackVolumeAttribute)                      \
    X(QTMediaCreationTimeAttribute) X(QTMediaDurationAttribute) X(QTMediaModificationTimeAttribute)                   \
    X(QTMediaSampleCountAttribute) X(QTMediaQualityAttribute) X(QTMediaTimeScaleAttribute) X(QTMediaTypeAttribute)    \
    X(QTTrackBalanceAttribute) X(QTTrackChapterlistAttribute) X(QTTrackContentsAttribute)                             \
    X(QTTrackDeinterlaceVideoAttribute) X(QTTrackHighQualityVideoAttribute) X(QTTrackHrefAttribute)                   \
    X(QTTrackLanguageAttribute) X(QTTrackMaskAttribute) X(QTTrackMatrixAttribute) X(QTTrackNeverPurgeTrackAttribute)  \
    X(QTTrackOperationColorAttribute) X(QTTrackPreloadTrackAttribute) X(QTTrackSingleFieldVideoAttribute)             \
    X(QTTrackSourceDimensionsAttribute) X(QTTrackSourcePositionAttribute) X(QTTrackTransferModeAttribute)

#define QTOBJECT_VALUES(X)                                                                                            \
    X(QTMediaTypeVideo, "vide") X(QTMediaTypeSound, "soun") X(QTMediaTypeText, "text") X(QTMediaTypeBase, "gnrc")     \
    X(QTMediaTypeMPEG, "MPEG") X(QTMediaTypeMusic, "musi") X(QTMediaTypeTimeCode, "tmcd")                             \
    X(QTMediaTypeSprite, "sprt") X(QTMediaTypeFlash, "flsh") X(QTMediaTypeMovie, "moov") X(QTMediaTypeTween, "twen")  \
    X(QTMediaType3D, "qd3d") X(QTMediaTypeSkin, "skin") X(QTMediaTypeQTVR, "qtvr") X(QTMediaTypeHint, "hint")         \
    X(QTMediaTypeStream, "strm") X(QTMediaTypeMuxed, "muxx") X(QTMediaTypeQuartzComposer, "qtz ")                     \
    X(QTMediaTypeSubtitle, "sbtl") X(QTMediaTypeClosedCaption, "clcp") X(QTMediaCharacteristicVisual, "eyes")         \
    X(QTMediaCharacteristicAudio, "ears") X(QTMediaCharacteristicCanSendVideo, "vsnd")                                \
    X(QTMediaCharacteristicProvidesActions, "actn") X(QTMediaCharacteristicNonLinear, "nonl")                         \
    X(QTMediaCharacteristicCanStep, "step") X(QTMediaCharacteristicHasNoDuration, "noti")                             \
    X(QTMediaCharacteristicHasSkinData, "skin") X(QTMediaCharacteristicProvidesKeyFocus, "keyf")                      \
    X(QTMediaCharacteristicHasVideoFrameRate, "vfrr") X(QTDataReferenceTypeFile, "alis")                              \
    X(QTDataReferenceTypeHandle, "hndl") X(QTDataReferenceTypePointer, "ptr ")                                        \
    X(QTDataReferenceTypeResource, "rsrc") X(QTDataReferenceTypeURL, "url ")

#define QTKIT_EXTERN_STRING(name, ...) extern NSString *const name;
QTMOVIE_CONSTANTS(QTKIT_EXTERN_STRING)
QTMOVIE_VALUES(QTKIT_EXTERN_STRING)
QTOBJECT_CONSTANTS(QTKIT_EXTERN_STRING)
QTOBJECT_VALUES(QTKIT_EXTERN_STRING)

@interface NSValue (S32QTKit)
+ (NSValue *)valueWithQTTime:(QTKitTime)time;
- (QTKitTime)QTTimeValue;
+ (NSValue *)valueWithQTTimeRange:(QTKitRange)range;
- (QTKitRange)QTTimeRangeValue;
@end

@class QTTrack, QTMedia, QTDataReference;

@interface QTMovie : NSObject <NSCoding, NSCopying> {
    uint32_t _movie;
    BOOL _owns;
    uint32_t _data;
    NSMutableDictionary *_attributes;
    id _delegate;
    BOOL _editable, _forPlayback, _idling, _invalid, _loops, _palindrome, _allFrames, _selectionOnly, _added, _viewed;
    uint32_t _controller;
    uint32_t _storage;
    NSMutableData *_target;
    QTDataReference *_reference;
    NSString *_imported;
}
- (id)initWithQuickTimeMovie:(uint32_t)movie disposeWhenDone:(BOOL)dispose error:(NSError **)error;
- (uint32_t)quickTimeMovie;
- (BOOL)s32_isEditable;
- (BOOL)s32_forPlayback;
- (void)s32_edited;
- (void)s32_idle;
- (void)s32_viewed;
- (QTKitTime)duration;
- (QTKitTime)currentTime;
- (void)setCurrentTime:(QTKitTime)time;
- (float)rate;
- (void)play;
- (void)stop;
- (void)gotoBeginning;
- (void)gotoEnd;
- (void)gotoNextSelectionPoint;
- (void)gotoPreviousSelectionPoint;
- (void)gotoPosterTime;
- (void)stepForward;
- (void)stepBackward;
@end

@interface QTTrack : NSObject {
    uint32_t _track;
    QTMovie *_movie;
}
+ (id)trackWithQuickTimeTrack:(uint32_t)track error:(NSError **)error;
- (id)s32_initWithTrack:(uint32_t)track movie:(QTMovie *)movie;
- (uint32_t)quickTimeTrack;
@end

@interface QTMedia : NSObject {
    uint32_t _media;
    QTTrack *_track;
}
+ (id)mediaWithQuickTimeMedia:(uint32_t)media error:(NSError **)error;
- (uint32_t)quickTimeMedia;
@end

@interface QTDataReference : NSObject <NSCoding> {
    uint32_t _ref;
    NSString *_type;
    NSString *_name;
    NSString *_mime;
    uint32_t _data;
}
+ (id)dataReferenceWithReferenceToFile:(NSString *)fileName;
+ (id)dataReferenceWithReferenceToData:(NSData *)data;
- (uint32_t)dataRef;
- (NSString *)dataRefType;
@end

NSError *qtk_error(int32_t code);
void qtk_require_editable(QTMovie *movie);
void qtk_require_full(QTMovie *movie);
void qtk_post(id object, NSString *name, NSDictionary *info);
void qtk_start_idling(void);
QTMovie *qtk_movie_object(uint32_t movie);
NSString *qtk_fourcc_string(uint32_t code);
NSString *qtk_ostype_string(uint32_t code);
uint32_t qtk_ostype_code(NSString *text);
uint32_t qtk_fourcc_code(NSString *text);
NSString *qtk_time_string(QTKitTime t);
QTKitTime qtk_time_from_string(NSString *text);
NSString *qtk_user_text(uint32_t userdata, uint32_t type, int text);
void qtk_set_user_text(uint32_t userdata, uint32_t type, int text, NSString *value);
NSDate *qtk_mac_date(uint32_t seconds);
uint32_t qt_nsmovie_movie(id object);

#endif
