#ifndef QT_DECLS_H
#define QT_DECLS_H
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <math.h>
#include <string.h>
#include <ApplicationServices/ApplicationServices.h>
#include <CoreServices/CoreServices.h>
#include <CoreVideo/CoreVideo.h>

#pragma pack(push, 2)
typedef struct MovieRecord *Movie;
typedef struct TrackRecord *Track;
typedef struct MediaRecord *Media;
typedef struct UserDataRecord *UserData;
typedef ComponentInstance DataHandler;
typedef ComponentInstance GraphicsImportComponent;
typedef long TimeValue;
typedef long TimeScale;
typedef Handle QTAtomContainer;
typedef long QTAtom;
typedef long QTAtomType;
typedef long QTAtomID;
typedef UInt32 QTPathStyle;
typedef unsigned long GWorldFlags;
typedef short QDErr;
typedef CGrafPtr GWorldPtr;
typedef struct { Fixed matrix[3][3]; } MatrixRecord;
typedef OSType CodecType;
typedef unsigned long CodecQ;

typedef struct {
    long descSize;
    long dataFormat;
    long resvd1;
    short resvd2;
    short dataRefIndex;
} SampleDescription, *SampleDescriptionPtr, **SampleDescriptionHandle;

typedef struct {
    long idSize;
    CodecType cType;
    long resvd1;
    short resvd2;
    short dataRefIndex;
    short version;
    short revisionLevel;
    long vendor;
    CodecQ temporalQuality;
    CodecQ spatialQuality;
    short width;
    short height;
    Fixed hRes;
    Fixed vRes;
    long dataSize;
    short frameCount;
    Str31 name;
    short depth;
    short clutID;
} ImageDescription, *ImageDescriptionPtr, **ImageDescriptionHandle;

typedef struct {
    long descSize;
    long dataFormat;
    long resvd1;
    short resvd2;
    short dataRefIndex;
    short version;
    short revlevel;
    long vendor;
    short numChannels;
    short sampleSize;
    short compressionID;
    short packetSize;
    UnsignedFixed sampleRate;
} SoundDescription, *SoundDescriptionPtr, **SoundDescriptionHandle;
#pragma pack(pop)
_Static_assert(sizeof(ImageDescription) == 86, "ImageDescription");
_Static_assert(sizeof(SoundDescription) == 36, "SoundDescription");
_Static_assert(sizeof(TimeRecord) == 16, "TimeRecord");

enum {
    kGraphicsImportSetGWorldSelect = 0x0010,
    clockComponentType = 'clok',
    systemMicrosecondClock = 'micr',
    newMovieActive = 1 << 0,
    mediaSampleNotSync = 1 << 0,
    nextTimeMediaSample = 1 << 0,
    nextTimeSyncSample = 1 << 3,
    nextTimeEdgeOK = 1 << 14,
    movieTrackMediaType = 1 << 0,
    movieTrackCharacteristic = 1 << 1,
    movieTrackEnabledOnly = 1 << 2,
    VideoMediaType = 'vide',
    SoundMediaType = 'soun',
    VisualMediaCharacteristic = 'eyes',
    AudioMediaCharacteristic = 'ears',
    kParentAtomIsContainer = 0,
    kQTPOSIXPathStyle = 0,
    flattenAddMovieToDataFork = 1L << 0,
    flattenCompressMovieResource = 1L << 5
};
#define createMovieFileDeleteCurFile ((long)(1UL << 31))

extern OSErr EnterMovies(void);
extern void ExitMovies(void);
extern OSErr GetMoviesError(void);
extern TimeBase NewTimeBase(void);
extern void DisposeTimeBase(TimeBase tb);
extern void SetTimeBaseRate(TimeBase tb, Fixed r);
extern Fixed GetTimeBaseRate(TimeBase tb);
extern void SetTimeBaseTime(TimeBase tb, const TimeRecord *tr);
extern TimeValue GetTimeBaseTime(TimeBase tb, TimeScale s, TimeRecord *tr);
extern void SetTimeBaseValue(TimeBase tb, TimeValue t, TimeScale s);
extern void ConvertTimeScale(TimeRecord *theTime, TimeScale newScale);
extern void AddTime(TimeRecord *dst, const TimeRecord *src);
extern void SubtractTime(TimeRecord *dst, const TimeRecord *src);
extern ComponentResult ClockGetTime(ComponentInstance aClock, TimeRecord *out);
extern ComponentResult GraphicsImportSetGWorld(GraphicsImportComponent ci, CGrafPtr port, GDHandle gd);

extern OSErr QTNewGWorld(GWorldPtr *gw, OSType pixelFormat, const Rect *bounds, CTabHandle ctab, GDHandle gd, GWorldFlags flags);
extern OSErr QTNewGWorldFromPtr(GWorldPtr *gw, OSType pixelFormat, const Rect *bounds, CTabHandle ctab, GDHandle gd, GWorldFlags flags, void *baseAddr, long rowBytes);
extern QDErr NewGWorld(GWorldPtr *gw, short depth, const Rect *bounds, CTabHandle ctab, GDHandle gd, GWorldFlags flags);
extern void DisposeGWorld(GWorldPtr gw);
extern void GetGWorld(CGrafPtr *port, GDHandle *gdh);
extern void SetGWorld(CGrafPtr port, GDHandle gdh);
extern PixMapHandle GetGWorldPixMap(GWorldPtr gw);
extern Boolean LockPixels(PixMapHandle pm);
extern void UnlockPixels(PixMapHandle pm);
extern Ptr GetPixBaseAddr(PixMapHandle pm);
extern SInt32 GetPixRowBytes(PixMapHandle pm);
extern Rect *GetPortBounds(CGrafPtr port, Rect *rect);
extern void CopyBits(const BitMap *srcBits, const BitMap *dstBits, const Rect *srcRect, const Rect *dstRect, short mode, RgnHandle maskRgn);
extern const BitMap *GetPortBitMapForCopyBits(CGrafPtr port);
extern void EraseRect(const Rect *r);
extern void PaintRect(const Rect *r);
extern void RGBForeColor(const RGBColor *color);
extern void RGBBackColor(const RGBColor *color);
extern RgnHandle NewRgn(void);
extern void DisposeRgn(RgnHandle rgn);
extern void RectRgn(RgnHandle rgn, const Rect *r);
extern void UnionRgn(RgnHandle a, RgnHandle b, RgnHandle dst);
extern void SectRgn(RgnHandle a, RgnHandle b, RgnHandle dst);
extern Boolean EqualRgn(RgnHandle a, RgnHandle b);
extern Boolean EmptyRgn(RgnHandle rgn);
extern Boolean PtInRgn(Point pt, RgnHandle rgn);
extern Rect *GetRegionBounds(RgnHandle region, Rect *bounds);

extern OSErr QTNewAtomContainer(QTAtomContainer *atomData);
extern OSErr QTDisposeAtomContainer(QTAtomContainer atomData);
extern OSErr QTInsertChild(QTAtomContainer container, QTAtom parentAtom, QTAtomType atomType, QTAtomID id, short index, long dataSize, void *data, QTAtom *newAtom);
extern short QTCountChildrenOfType(QTAtomContainer container, QTAtom parentAtom, QTAtomType childType);
extern QTAtom QTFindChildByID(QTAtomContainer container, QTAtom parentAtom, QTAtomType atomType, QTAtomID id, short *index);
extern QTAtom QTFindChildByIndex(QTAtomContainer container, QTAtom parentAtom, QTAtomType atomType, short index, QTAtomID *id);
extern OSErr QTGetAtomDataPtr(QTAtomContainer container, QTAtom atom, long *dataSize, Ptr *atomData);
extern OSErr QTGetAtomTypeAndID(QTAtomContainer container, QTAtom atom, QTAtomType *atomType, QTAtomID *id);
extern OSErr QTSetAtomData(QTAtomContainer container, QTAtom atom, long dataSize, void *atomData);
extern OSErr QTCopyAtomDataToPtr(QTAtomContainer container, QTAtom atom, Boolean sizeOrLessOK, long size, void *targetPtr, long *actualSize);
extern OSErr QTRemoveAtom(QTAtomContainer container, QTAtom atom);
extern OSErr QTNextChildAnyType(QTAtomContainer container, QTAtom parentAtom, QTAtom currentChild, QTAtom *nextChild);

extern Movie NewMovie(long flags);
extern void DisposeMovie(Movie theMovie);
extern Track NewMovieTrack(Movie theMovie, Fixed width, Fixed height, short trackVolume);
extern Media NewTrackMedia(Track theTrack, OSType mediaType, TimeScale timeScale, Handle dataRef, OSType dataRefType);
extern long GetTrackID(Track theTrack);
extern long GetMovieTrackCount(Movie theMovie);
extern void GetTrackDimensions(Track theTrack, Fixed *width, Fixed *height);
extern TimeScale GetMediaTimeScale(Media theMedia);
extern OSErr BeginMediaEdits(Media theMedia);
extern OSErr EndMediaEdits(Media theMedia);
extern OSErr AddMediaSample(Media theMedia, Handle dataIn, long inOffset, unsigned long size, TimeValue durationPerSample, SampleDescriptionHandle sampleDescriptionH, long numberOfSamples, short sampleFlags, TimeValue *sampleTime);
extern long GetMediaSampleCount(Media theMedia);
extern TimeValue GetMediaDuration(Media theMedia);
extern OSErr InsertMediaIntoTrack(Track theTrack, TimeValue trackStart, TimeValue mediaTime, TimeValue mediaDuration, Fixed mediaRate);
extern TimeValue GetTrackDuration(Track theTrack);
extern TimeValue GetMovieDuration(Movie theMovie);
extern TimeScale GetMovieTimeScale(Movie theMovie);
extern OSErr GetMediaSample(Media theMedia, Handle dataOut, long maxSizeToGrow, long *size, TimeValue time, TimeValue *sampleTime, TimeValue *durationPerSample, SampleDescriptionHandle sampleDescriptionH, long *sampleDescriptionIndex, long maxNumberOfSample, long *numberOfSamples, short *sampleFlags);
extern void MediaTimeToSampleNum(Media theMedia, TimeValue time, long *sampleNum, TimeValue *sampleTime, TimeValue *sampleDuration);
extern void GetMediaNextInterestingTime(Media theMedia, short interestingTimeFlags, TimeValue time, Fixed rate, TimeValue *interestingTime, TimeValue *interestingDuration);
extern Track GetMovieIndTrackType(Movie theMovie, long index, OSType trackType, long flags);
extern Track GetMovieIndTrack(Movie theMovie, long index);
extern Media GetTrackMedia(Track theTrack);
extern OSErr AddTrackReference(Track theTrack, Track refTrack, OSType refType, long *addedIndex);
extern long GetTrackReferenceCount(Track theTrack, OSType refType);
extern Track GetTrackReference(Track theTrack, OSType refType, long index);
extern OSErr DeleteTrackReference(Track theTrack, OSType refType, long index);
extern OSErr DeleteTrackSegment(Track theTrack, TimeValue startTime, TimeValue duration);
extern OSErr ScaleTrackSegment(Track theTrack, TimeValue startTime, TimeValue oldDuration, TimeValue newDuration);
extern void SetMovieSelection(Movie theMovie, TimeValue selectionTime, TimeValue selectionDuration);
extern void GetMovieSelection(Movie theMovie, TimeValue *selectionTime, TimeValue *selectionDuration);
extern UserData GetMovieUserData(Movie theMovie);
extern OSErr AddUserData(UserData theUserData, Handle data, OSType udType);
extern OSErr GetUserDataItem(UserData theUserData, void *data, long size, OSType udType, long index);
extern short CountUserDataType(UserData theUserData, OSType udType);
extern OSErr RemoveUserData(UserData theUserData, OSType udType, long index);
extern void SetIdentityMatrix(MatrixRecord *matrix);
extern void RectMatrix(MatrixRecord *matrix, const Rect *srcRect, const Rect *dstRect);
extern void GetMovieBox(Movie theMovie, Rect *boxRect);
extern Boolean GetMovieActive(Movie theMovie);

extern OSErr QTNewDataReferenceFromFullPathCFString(CFStringRef filePath, QTPathStyle pathStyle, UInt32 flags, Handle *outDataRef, OSType *outDataRefType);
extern OSErr CreateMovieStorage(Handle dataRef, OSType dataRefType, OSType creator, ScriptCode scriptTag, long createMovieFileFlags, DataHandler *outDataHandler, Movie *newmovie);
extern OSErr AddMovieToStorage(Movie theMovie, DataHandler dh);
extern OSErr CloseMovieStorage(DataHandler dh);
extern OSErr NewMovieFromDataRef(Movie *m, short flags, short *id, Handle dataRef, OSType dataRefType);
extern OSErr PutMovieIntoHandle(Movie theMovie, Handle publicMovie);
extern OSErr NewMovieFromHandle(Movie *theMovie, Handle h, short newMovieFlags, Boolean *dataRefWasChanged);
extern Movie FlattenMovieDataToDataRef(Movie theMovie, long movieFlattenFlags, Handle dataRef, OSType dataRefType, OSType creator, ScriptCode scriptTag, long createMovieFileFlags);

enum { movieInDataForkResID = -1 };
extern OSErr CreateMovieFile(const FSSpec *fileSpec, OSType creator, ScriptCode scriptTag, long createMovieFileFlags, short *resRefNum, Movie *newmovie);
extern OSErr OpenMovieFile(const FSSpec *fileSpec, short *resRefNum, SInt8 permission);
extern OSErr CloseMovieFile(short resRefNum);
extern OSErr DeleteMovieFile(const FSSpec *fileSpec);
extern OSErr NewMovieFromFile(Movie *theMovie, short resRefNum, short *resId, StringPtr resName, short newMovieFlags, Boolean *dataRefWasChanged);
extern OSErr AddMovieResource(Movie theMovie, short resRefNum, short *resId, ConstStr255Param resName);

typedef Component CodecComponent;
typedef Component CompressorComponent;
typedef Component DecompressorComponent;
typedef ComponentInstance GraphicsExportComponent;
typedef UInt16 CodecFlags;
typedef long ImageSequence;
typedef MatrixRecord *MatrixRecordPtr;
typedef struct ICMCompletionProcRecord *ICMCompletionProcRecordPtr;
#pragma pack(push, 2)
typedef struct {
    Str31 typeName;
    short version;
    short revisionLevel;
    long vendor;
    long decompressFlags;
    long compressFlags;
    long formatFlags;
    UInt8 compressionAccuracy;
    UInt8 decompressionAccuracy;
    unsigned short compressionSpeed;
    unsigned short decompressionSpeed;
    UInt8 compressionLevel;
    UInt8 resvd;
    short minimumHeight;
    short minimumWidth;
    short decompressPipelineLatency;
    short compressPipelineLatency;
    long privateData;
} CodecInfo;
#pragma pack(pop)
#define anyCodec ((CodecComponent)0)
enum {
    codecNormalQuality = 0x200,
    codecHighQuality = 0x300,
    codecLosslessQuality = 0x400,
    GraphicsExporterComponentType = 'grex',
    kQTFileTypePNG = 'PNGf',
    kQTFileTypeJPEG = 'JPEG'
};
extern OSErr FindCodec(CodecType cType, CodecComponent specCodec, CompressorComponent *compressor, DecompressorComponent *decompressor);
extern OSErr GetCodecInfo(CodecInfo *info, CodecType cType, CodecComponent codec);
extern OSErr GetMaxCompressionSize(PixMapHandle src, const Rect *srcRect, short colorDepth, CodecQ quality, CodecType cType, CompressorComponent codec, long *size);
extern OSErr CompressImage(PixMapHandle src, const Rect *srcRect, CodecQ quality, CodecType cType, ImageDescriptionHandle desc, Ptr data);
extern OSErr DecompressImage(Ptr data, ImageDescriptionHandle desc, PixMapHandle dst, const Rect *srcRect, const Rect *dstRect, short mode, RgnHandle mask);
extern OSErr CompressSequenceBegin(ImageSequence *seqID, PixMapHandle src, PixMapHandle prev, const Rect *srcRect, const Rect *prevRect, short colorDepth, CodecType cType, CompressorComponent codec, CodecQ spatialQuality, CodecQ temporalQuality, long keyFrameRate, CTabHandle ctable, CodecFlags flags, ImageDescriptionHandle desc);
extern OSErr CompressSequenceFrame(ImageSequence seqID, PixMapHandle src, const Rect *srcRect, CodecFlags flags, Ptr data, long *dataSize, UInt8 *similarity, ICMCompletionProcRecordPtr asyncCompletionProc);
extern OSErr CDSequenceEnd(ImageSequence seqID);
extern OSErr DecompressSequenceBegin(ImageSequence *seqID, ImageDescriptionHandle desc, CGrafPtr port, GDHandle gdh, const Rect *srcRect, MatrixRecordPtr matrix, short mode, RgnHandle mask, CodecFlags flags, CodecQ accuracy, DecompressorComponent codec);
extern OSErr DecompressSequenceFrame(ImageSequence seqID, Ptr data, CodecFlags inFlags, CodecFlags *outFlags, ICMCompletionProcRecordPtr asyncCompletionProc);
extern OSErr DecompressSequenceBeginS(ImageSequence *seqID, ImageDescriptionHandle desc, Ptr data, long dataSize, CGrafPtr port, GDHandle gdh, const Rect *srcRect, MatrixRecordPtr matrix, short mode, RgnHandle mask, CodecFlags flags, CodecQ accuracy, DecompressorComponent codec);
extern OSErr DecompressSequenceFrameS(ImageSequence seqID, Ptr data, long dataSize, CodecFlags inFlags, CodecFlags *outFlags, ICMCompletionProcRecordPtr asyncCompletionProc);
extern OSErr AddImageDescriptionExtension(ImageDescriptionHandle desc, Handle extension, long idType);
extern OSErr GetImageDescriptionExtension(ImageDescriptionHandle desc, Handle *extension, long idType, long index);
extern OSErr CountImageDescriptionExtensionType(ImageDescriptionHandle desc, long idType, long *count);
extern OSErr GetGraphicsImporterForDataRef(Handle dataRef, OSType dataRefType, ComponentInstance *gi);
extern ComponentResult GraphicsImportGetNaturalBounds(GraphicsImportComponent ci, Rect *naturalBounds);
extern ComponentResult GraphicsImportGetImageDescription(GraphicsImportComponent ci, ImageDescriptionHandle *desc);
extern ComponentResult GraphicsImportDraw(GraphicsImportComponent ci);
extern ComponentResult GraphicsExportSetInputGWorld(GraphicsExportComponent ci, GWorldPtr gworld);
extern ComponentResult GraphicsExportSetOutputDataReference(GraphicsExportComponent ci, Handle dataRef, OSType dataRefType);
extern ComponentResult GraphicsExportDoExport(GraphicsExportComponent ci, unsigned long *actualSizeWritten);
extern ComponentResult GraphicsExportSetCompressionQuality(GraphicsExportComponent ci, CodecQ spatialQuality);

typedef ComponentInstance MovieController;
typedef ComponentInstance MovieExportComponent;
typedef ComponentInstance SeqGrabComponent;
typedef ComponentInstance SGChannel;
typedef struct OpaqueQTVisualContext *QTVisualContextRef;
#pragma pack(push, 2)
typedef struct {
    CodecType codecType;
    CodecComponent codec;
    short depth;
    CodecQ spatialQuality;
} SCSpatialSettings;
#pragma pack(pop)
enum {
    mcActionPlay = 8,
    mcActionGoToTime = 12,
    MovieExportType = 'spit',
    MovieImportType = 'eat ',
    kQTFileTypeAIFF = 'AIFF',
    kQTFileTypeWave = 'WAVE',
    kQTFileTypeMP4 = 'mpg4',
    SeqGrabComponentType = 'barg',
    StandardCompressionType = 'scdi',
    StandardCompressionSubType = 'imag',
    scSpatialSettingsType = 'sptl'
};
extern CFStringRef kQTVisualContextPixelBufferAttributesKey;
extern void StartMovie(Movie theMovie);
extern void StopMovie(Movie theMovie);
extern void MoviesTask(Movie theMovie, long maxMilliSecToUse);
extern Boolean IsMovieDone(Movie theMovie);
extern void SetMovieGWorld(Movie theMovie, CGrafPtr port, GDHandle gdh);
extern void SetMovieTimeValue(Movie theMovie, TimeValue newtime);
extern TimeValue GetMovieTime(Movie theMovie, TimeRecord *currentTime);
extern OSErr UpdateMovie(Movie theMovie);
extern void SetMovieBox(Movie theMovie, const Rect *boxRect);
extern Fixed GetMovieRate(Movie theMovie);
extern void GoToBeginningOfMovie(Movie theMovie);
extern void GoToEndOfMovie(Movie theMovie);
extern OSStatus QTPixelBufferContextCreate(CFAllocatorRef allocator, CFDictionaryRef attributes, QTVisualContextRef *newPixelBufferContext);
extern OSStatus SetMovieVisualContext(Movie movie, QTVisualContextRef visualContext);
extern void QTVisualContextTask(QTVisualContextRef visualContext);
extern Boolean QTVisualContextIsNewImageAvailable(QTVisualContextRef visualContext, const CVTimeStamp *timeStamp);
extern OSStatus QTVisualContextCopyImageForTime(QTVisualContextRef visualContext, CFAllocatorRef allocator, const CVTimeStamp *timeStamp, CVImageBufferRef *newImage);
extern void QTVisualContextRelease(QTVisualContextRef visualContext);
extern ComponentInstance NewMovieController(Movie theMovie, const Rect *movieRect, long someFlags);
extern void DisposeMovieController(ComponentInstance mc);
extern ComponentResult MCDoAction(MovieController mc, short action, void *params);
extern ComponentResult MovieExportToDataRef(MovieExportComponent ci, Handle dataRef, OSType dataRefType, Movie theMovie, Track onlyThisTrack, TimeValue startTime, TimeValue duration);
extern ComponentResult MovieExportGetSettingsAsAtomContainer(MovieExportComponent ci, QTAtomContainer *settings);
extern ComponentResult MovieExportSetSettingsFromAtomContainer(MovieExportComponent ci, QTAtomContainer settings);
extern void GetMediaSampleDescription(Media theMedia, long index, SampleDescriptionHandle descH);
extern OSErr GetMovieImporterForDataRef(OSType dataRefType, Handle dataRef, long flags, Component *importer);
extern ComponentResult SCGetSettingsAsAtomContainer(ComponentInstance ci, QTAtomContainer *settings);
extern ComponentResult SCSetSettingsFromAtomContainer(ComponentInstance ci, QTAtomContainer settings);
extern ComponentResult SCGetInfo(ComponentInstance ci, OSType infoType, void *info);
extern ComponentResult SCSetInfo(ComponentInstance ci, OSType infoType, void *info);
extern ComponentResult SGInitialize(SeqGrabComponent s);
extern ComponentResult SGNewChannel(SeqGrabComponent s, OSType channelType, SGChannel *ref);
typedef OSErr (*MovieProgressProcPtr)(Movie theMovie, short message, short whatOperation, Fixed percentDone, long refcon);
typedef MovieProgressProcPtr MovieProgressUPP;
enum {
    movieProgressOpen = 0,
    movieProgressUpdatePercent = 1,
    movieProgressClose = 2,
    progressOpExportMovie = 12,
    kQTFileTypeDVC = 'dvc!',
    kQTSettingsDVExportNTSC = 'dvcv',
    kQTPropertyClass_MovieExporter = 'spit',
    kQTMovieExporterPropertyID_EnableHighResolutionAudioFeatures = 'hrau',
    kQTPropertyClass_DVCompressor = 'dvco',
    kDVCompressorPropertyID_AspectRatio16x9 = '16x9'
};
extern MovieProgressUPP NewMovieProgressUPP(MovieProgressProcPtr userRoutine);
extern void SetMovieProgressProc(Movie theMovie, MovieProgressUPP p, long refcon);
extern OSErr ConvertMovieToDataRef(Movie m, Track onlyTrack, Handle dataRef, OSType dataRefType, OSType fileType, OSType creator, long flags, ComponentInstance userComp);
extern ComponentResult QTSetComponentProperty(ComponentInstance inComponent, OSType inPropClass, OSType inPropID, ByteCount inPropValueSize, const void *inPropValueAddress);

extern OSErr SetMovieDefaultDataRef(Movie theMovie, Handle dataRef, OSType dataRefType);

#include "qt_memory.h"

static inline Handle qt_sine_samples(long frames, int big_endian)
{
    Handle h = NewHandle(frames * 2);
    for (long k = 0; k < frames; ++k) {
        short v = (short)(0.25 * 32767 * sin(2 * 3.14159265358979 * 440.0 * (double)k / 22050.0));
        unsigned char *p = (unsigned char *)*h + 2 * k;
        p[big_endian ? 0 : 1] = (unsigned char)((unsigned short)v >> 8);
        p[big_endian ? 1 : 0] = (unsigned char)v;
    }
    return h;
}

static inline Movie qt_sine_movie(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 0, 0, 0x100);
    Media media = NewTrackMedia(track, SoundMediaType, 22050, NULL, 0);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = 'twos';
    (*sd)->numChannels = 1;
    (*sd)->sampleSize = 16;
    (*sd)->sampleRate = (UnsignedFixed)22050 << 16;
    BeginMediaEdits(media);
    AddMediaSample(media, qt_sine_samples(22050, 1), 0, 44100, 1, (SampleDescriptionHandle)sd, 22050, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 22050, 0x10000);
    return movie;
}

static inline Movie qt_color_movie(int width, int height, const unsigned char colors[][4], int count, TimeScale scale)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, width << 16, height << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, scale, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (short)width;
    (*d)->height = (short)height;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    for (int k = 0; k < count; ++k) {
        Handle frame = NewHandle(width * height * 4);
        for (int p = 0; p < width * height; ++p) memcpy(*frame + 4 * p, colors[k], 4);
        AddMediaSample(media, frame, 0, width * height * 4, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
        DisposeHandle(frame);
    }
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, count, 0x10000);
    return movie;
}

static inline void qt_print_type(const char *label, OSType t)
{
    printf("%s %c%c%c%c\n", label, (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
}
#endif
