// sdk: 10.6
// Compression and decompression sessions: every option read and written, the frames that come out of the Animation
// compressor and of a compressor of the program's own, and what decompression sessions say about the same frames.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

#define OURS 'zq9x'

static const char *name(OSType t)
{
    static char s[4][5];
    static int n;
    char *p = s[n++ & 3];
    sprintf(p, "%c%c%c%c", (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
    return t ? p : "none";
}

static Media media;

static void show(ICMEncodedFrameRef f)
{
    printf("    size %d buffer %d data %d number %lu scale %ld valid %lx", ICMEncodedFrameGetDataSize(f) > 0,
           ICMEncodedFrameGetBufferSize(f) >= ICMEncodedFrameGetDataSize(f), ICMEncodedFrameGetDataPtr(f) != NULL,
           (unsigned long)ICMEncodedFrameGetDecodeNumber(f), (long)ICMEncodedFrameGetTimeScale(f),
           (unsigned long)ICMEncodedFrameGetValidTimeFlags(f));
    printf(" decode %lld+%lld display %lld+%lld offset %lld\n", ICMEncodedFrameGetDecodeTimeStamp(f), ICMEncodedFrameGetDecodeDuration(f),
           ICMEncodedFrameGetDisplayTimeStamp(f), ICMEncodedFrameGetDisplayDuration(f), ICMEncodedFrameGetDisplayOffset(f));
    ImageDescriptionHandle d = NULL;
    OSStatus err = ICMEncodedFrameGetImageDescription(f, &d);
    printf("    flags %lx type %s similarity %.1f source %ld description %ld %s %dx%d kept %d id %d\n",
           (unsigned long)ICMEncodedFrameGetMediaSampleFlags(f), ICMEncodedFrameGetFrameType(f) ? (const char[]){ICMEncodedFrameGetFrameType(f), 0} : "none", ICMEncodedFrameGetSimilarity(f),
           (long)ICMEncodedFrameGetSourceFrameRefCon(f), (long)err, d ? name((*d)->cType) : "no", d ? (*d)->width : 0,
           d ? (*d)->height : 0, ICMEncodedFrameRetain(f) == f, CFGetTypeID(f) == ICMEncodedFrameGetTypeID());
    ICMEncodedFrameRelease(f);
}

static OSStatus encoded(void *refcon, ICMCompressionSessionRef session, OSStatus err, ICMEncodedFrameRef f, void *reserved)
{
    printf("  encoded %ld refcon %ld frame %d\n", (long)err, (long)refcon, f != NULL);
    if (!f) return noErr;
    show(f);
    if (media) {
        TimeValue64 at = 99;
        OSErr e = AddMediaSampleFromEncodedFrame(media, f, &at);
        printf("    added %d at %lld\n", e, at);
    }
    return noErr;
}

static void tracking(void *refcon, ICMSourceTrackingFlags flags, void *source, void *reserved)
{
    printf("  source %ld flags %lx refcon %ld\n", (long)source, (unsigned long)flags, (long)refcon);
}

static CVPixelBufferRef pixels(int shade)
{
    CVPixelBufferRef b = NULL;
    CVPixelBufferCreate(NULL, 16, 16, k32ARGBPixelFormat, NULL, &b);
    CVPixelBufferLockBaseAddress(b, 0);
    memset(CVPixelBufferGetBaseAddress(b), shade, CVPixelBufferGetBytesPerRow(b) * 16);
    CVPixelBufferUnlockBaseAddress(b, 0);
    return b;
}

static const struct {
    const char *name;
    ComponentPropertyID id;
    int size;
    long long value;
} options[] = {
    {"AllowTemporalCompression", kICMCompressionSessionOptionsPropertyID_AllowTemporalCompression, 1, 1},
    {"AllowFrameReordering", kICMCompressionSessionOptionsPropertyID_AllowFrameReordering, 1, 1},
    {"DurationsNeeded", kICMCompressionSessionOptionsPropertyID_DurationsNeeded, 1, 1},
    {"MaxKeyFrameInterval", kICMCompressionSessionOptionsPropertyID_MaxKeyFrameInterval, 4, 30},
    {"MaxPartialSyncFrameInterval", kICMCompressionSessionOptionsPropertyID_MaxPartialSyncFrameInterval, 4, 7},
    {"AllowFrameTimeChanges", kICMCompressionSessionOptionsPropertyID_AllowFrameTimeChanges, 1, 1},
    {"AllowAsyncCompletion", kICMCompressionSessionOptionsPropertyID_AllowAsyncCompletion, 1, 1},
    {"MaxFrameDelayCount", kICMCompressionSessionOptionsPropertyID_MaxFrameDelayCount, 4, 3},
    {"MaxFrameDelayTime", kICMCompressionSessionOptionsPropertyID_MaxFrameDelayTime, 8, 1200},
    {"CompressorComponent", kICMCompressionSessionOptionsPropertyID_CompressorComponent, 4, 0},
    {"CompressorSettings", kICMCompressionSessionOptionsPropertyID_CompressorSettings, 4, 0},
    {"Depth", kICMCompressionSessionOptionsPropertyID_Depth, 4, 32},
    {"ColorTable", kICMCompressionSessionOptionsPropertyID_ColorTable, 4, 0},
    {"Quality", kICMCompressionSessionOptionsPropertyID_Quality, 4, codecHighQuality},
    {"AverageDataRate", kICMCompressionSessionOptionsPropertyID_AverageDataRate, 4, 90000},
    {"DataRateLimits", kICMCompressionSessionOptionsPropertyID_DataRateLimits, 8, 0x0001000000004000LL},
    {"DataRateLimitCount", kICMCompressionSessionOptionsPropertyID_DataRateLimitCount, 4, 2},
    {"MaxDataRateLimits", kICMCompressionSessionOptionsPropertyID_MaxDataRateLimits, 4, 2},
    {"WasCompressed", kICMCompressionSessionOptionsPropertyID_WasCompressed, 1, 1},
    {"CPUTimeBudget", kICMCompressionSessionOptionsPropertyID_CPUTimeBudget, 4, 40000},
    {"SourceFrameCount", kICMCompressionSessionOptionsPropertyID_SourceFrameCount, 8, 250},
    {"ExpectedFrameRate", kICMCompressionSessionOptionsPropertyID_ExpectedFrameRate, 4, 25 << 16},
    {"ScalingMode", kICMCompressionSessionOptionsPropertyID_ScalingMode, 4, kICMScalingMode_Letterbox},
    {"ExtraAspectRatioStretchFactor", kICMCompressionSessionOptionsPropertyID_ExtraAspectRatioStretchFactor, 4, 0x18000},
};

static void all_options(void)
{
    ICMCompressionSessionOptionsRef o = NULL, copy = NULL;
    ICMCompressionSessionOptionsCreate(NULL, &o);
    printf("options type %d kept %d\n", CFGetTypeID(o) == ICMCompressionSessionOptionsGetTypeID(), ICMCompressionSessionOptionsRetain(o) == o);
    ICMCompressionSessionOptionsRelease(o);
    for (unsigned k = 0; k < sizeof options / sizeof options[0]; ++k) {
        long long before = 0, after = 0, in = options[k].value;
        ByteCount used = 99, size = 99;
        ComponentValueType type = 0;
        UInt32 flags = 0;
        OSStatus info = ICMCompressionSessionOptionsGetPropertyInfo(o, kQTPropertyClass_ICMCompressionSessionOptions, options[k].id, &type, &size, &flags);
        OSStatus g = ICMCompressionSessionOptionsGetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions, options[k].id, options[k].size, &before, &used);
        OSStatus s = ICMCompressionSessionOptionsSetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions, options[k].id, options[k].size, &in);
        ICMCompressionSessionOptionsGetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions, options[k].id, options[k].size, &after, &used);
        printf("%s info %ld %s %lu %lx get %ld %llx set %ld %llx\n", options[k].name, (long)info, name(type), (unsigned long)size,
               (unsigned long)flags, (long)g, before, (long)s, after);
    }
    ICMCompressionSessionOptionsCreateCopy(NULL, o, &copy);
    printf("copy %d reordering %d times %d temporal %d durations %d key %ld\n", copy && copy != o,
           ICMCompressionSessionOptionsGetAllowFrameReordering(copy), ICMCompressionSessionOptionsGetAllowFrameTimeChanges(copy),
           ICMCompressionSessionOptionsGetAllowTemporalCompression(copy), ICMCompressionSessionOptionsGetDurationsNeeded(copy),
           (long)ICMCompressionSessionOptionsGetMaxKeyFrameInterval(copy));
    OSStatus a = ICMCompressionSessionOptionsSetAllowFrameReordering(copy, false), b = ICMCompressionSessionOptionsSetAllowFrameTimeChanges(copy, false);
    OSStatus d = ICMCompressionSessionOptionsSetDurationsNeeded(copy, false), e = ICMCompressionSessionOptionsSetMaxKeyFrameInterval(copy, 12);
    printf("set %ld %ld %ld %ld copy %d%d%d %ld first %d%d%d %ld\n", (long)a, (long)b, (long)d, (long)e,
           ICMCompressionSessionOptionsGetAllowFrameReordering(copy), ICMCompressionSessionOptionsGetAllowFrameTimeChanges(copy),
           ICMCompressionSessionOptionsGetDurationsNeeded(copy), (long)ICMCompressionSessionOptionsGetMaxKeyFrameInterval(copy),
           ICMCompressionSessionOptionsGetAllowFrameReordering(o), ICMCompressionSessionOptionsGetAllowFrameTimeChanges(o),
           ICMCompressionSessionOptionsGetDurationsNeeded(o), (long)ICMCompressionSessionOptionsGetMaxKeyFrameInterval(o));
    ICMCompressionSessionOptionsRelease(copy);
    ICMCompressionSessionOptionsRelease(o);
}

static void compress(CodecType type, Boolean durations)
{
    ICMCompressionSessionOptionsRef o = NULL;
    ICMCompressionSessionOptionsCreate(NULL, &o);
    ICMCompressionSessionOptionsSetAllowTemporalCompression(o, true);
    ICMCompressionSessionOptionsSetDurationsNeeded(o, durations);
    ICMEncodedFrameOutputRecord record = {encoded, (void *)7, NULL};
    ICMCompressionSessionRef s = NULL;
    OSStatus err = ICMCompressionSessionCreate(NULL, 16, 16, type, 600, o, NULL, &record, &s);
    printf("session %s %ld", name(type), (long)err);
    if (!s) {
        printf("\n");
        return;
    }
    ComponentValueType vt = 0;
    ByteCount size = 0;
    UInt32 flags = 0;
    err = ICMCompressionSessionGetPropertyInfo(s, kQTPropertyClass_ICMCompressionSession, kICMCompressionSessionPropertyID_TimeScale, &vt, &size, &flags);
    printf(" type %d kept %d scale %ld info %ld %s %lu %lx\n", CFGetTypeID(s) == ICMCompressionSessionGetTypeID(), ICMCompressionSessionRetain(s) == s,
           (long)ICMCompressionSessionGetTimeScale(s), (long)err, name(vt), (unsigned long)size, (unsigned long)flags);
    ICMCompressionSessionRelease(s);
    ICMCompressionFrameOptionsRef fo = NULL, copy = NULL;
    ICMCompressionFrameOptionsCreate(NULL, s, &fo);
    err = ICMCompressionFrameOptionsSetForceKeyFrame(fo, true);
    OSStatus e2 = ICMCompressionFrameOptionsCreateCopy(NULL, fo, &copy);
    printf("frame options %ld copy %ld %d force %d type %ld kept %d id %d", (long)err, (long)e2, copy != fo, ICMCompressionFrameOptionsGetForceKeyFrame(copy),
           (long)ICMCompressionFrameOptionsGetFrameType(copy), ICMCompressionFrameOptionsRetain(copy) == copy,
           CFGetTypeID(copy) == ICMCompressionFrameOptionsGetTypeID());
    ICMCompressionFrameOptionsRelease(copy);
    err = ICMCompressionFrameOptionsGetPropertyInfo(fo, kQTPropertyClass_ICMCompressionFrameOptions, kICMCompressionFrameOptionsPropertyID_ForceKeyFrame, &vt, &size, &flags);
    printf(" info %ld %s %lu %lx\n", (long)err, name(vt), (unsigned long)size, (unsigned long)flags);
    ICMSourceTrackingCallbackRecord track = {tracking, (void *)3};
    CVPixelBufferRef a = pixels(0x40), b = pixels(0x90);
    err = ICMCompressionSessionEncodeFrame(s, a, 0, 100, kICMValidTime_DisplayTimeStampIsValid | kICMValidTime_DisplayDurationIsValid, NULL, &track, (void *)11);
    printf("first %ld\n", (long)err);
    err = ICMCompressionSessionEncodeFrame(s, b, 100, 50, kICMValidTime_DisplayTimeStampIsValid | kICMValidTime_DisplayDurationIsValid, NULL, &track, (void *)12);
    printf("second %ld\n", (long)err);
    err = ICMCompressionSessionEncodeFrame(s, b, 150, 0, kICMValidTime_DisplayTimeStampIsValid, fo, &track, (void *)13);
    printf("third %ld\n", (long)err);
    printf("complete until 100 %ld\n", (long)ICMCompressionSessionCompleteFrames(s, false, 100, 0));
    printf("complete all %ld\n", (long)ICMCompressionSessionCompleteFrames(s, true, 0, 300));
    ImageDescriptionHandle d = NULL;
    err = ICMCompressionSessionGetImageDescription(s, &d);
    printf("description %ld %s\n", (long)err, d ? name((*d)->cType) : "no");
    Boolean done = 9;
    ICMCompressionPassModeFlags mode = 99;
    err = ICMCompressionSessionBeginPass(s, kICMCompressionPassMode_OutputEncodedFrames, 0);
    e2 = ICMCompressionSessionEndPass(s);
    OSStatus e3 = ICMCompressionSessionProcessBetweenPasses(s, 0, &done, &mode);
    printf("pass %ld %ld between %ld %d %lu\n", (long)err, (long)e2, (long)e3, done, (unsigned long)mode);
    CVPixelBufferRelease(a);
    CVPixelBufferRelease(b);
    ICMCompressionFrameOptionsRelease(fo);
    ICMCompressionSessionOptionsRelease(o);
    ICMCompressionSessionRelease(s);
}

static ICMCompressorSessionRef target;

static OSStatus emit(ICMCompressorSourceFrameRef source, UInt32 flags)
{
    TimeValue64 time = 99, length = 99;
    TimeScale scale = 99;
    ICMValidTimeFlags valid = 99;
    OSStatus err = ICMCompressorSourceFrameGetDisplayTimeStampAndDuration(source, &time, &length, &scale, &valid);
    CVPixelBufferRef b = ICMCompressorSourceFrameGetPixelBuffer(source);
    printf("  source frame %ld time %ld %lld+%lld/%ld valid %lx pixels %ld options %d type %d kept %d\n",
           ICMCompressorSourceFrameGetDisplayNumber(source), (long)err, time, length, (long)scale, (unsigned long)valid,
           b ? (long)CVPixelBufferGetWidth(b) : 0, ICMCompressorSourceFrameGetFrameOptions(source) != NULL,
           CFGetTypeID(source) == ICMCompressorSourceFrameGetTypeID(), ICMCompressorSourceFrameRetain(source) == source);
    ICMCompressorSourceFrameRelease(source);
    if (ICMCompressorSourceFrameGetDisplayNumber(source) == 2) {
        err = ICMCompressorSessionDropFrame(target, source);
        printf("  dropped %ld\n", (long)err);
        return err;
    }
    ICMMutableEncodedFrameRef f = NULL;
    err = ICMEncodedFrameCreateMutable(target, source, 64, &f);
    printf("  new frame %ld\n", (long)err);
    show(f);
    memset(ICMEncodedFrameGetDataPtr(f), 5, 64);
    printf("  set size %ld", (long)ICMEncodedFrameSetDataSize(f, 40));
    printf(" type %ld flags %ld similarity %ld", (long)ICMEncodedFrameSetFrameType(f, kICMFrameType_I),
           (long)ICMEncodedFrameSetMediaSampleFlags(f, mediaSampleDoesNotDependOnOthers), (long)ICMEncodedFrameSetSimilarity(f, 0.5f));
    printf(" decode %ld %ld display %ld %ld\n", (long)ICMEncodedFrameSetDecodeTimeStamp(f, time - 20), (long)ICMEncodedFrameSetDecodeDuration(f, 30),
           (long)ICMEncodedFrameSetDisplayTimeStamp(f, time), (long)ICMEncodedFrameSetDisplayDuration(f, 60));
    show(f);
    printf("  valid %ld %lx\n", (long)ICMEncodedFrameSetValidTimeFlags(f, kICMValidTime_DisplayTimeStampIsValid), (unsigned long)ICMEncodedFrameGetValidTimeFlags(f));
    printf("  detach %ld", (long)ICMCompressorSourceFrameDetachPixelBuffer(source));
    printf(" pixels %d\n", ICMCompressorSourceFrameGetPixelBuffer(source) != NULL);
    err = ICMCompressorSessionEmitEncodedFrame(target, f, 1, &source);
    printf("  emitted %ld\n", (long)err);
    ICMEncodedFrameRelease(f);
    return err;
}

static pascal ComponentResult compressor(ComponentParameters *p, Handle storage)
{
    long *a = p->params;
    switch (p->what) {
    case kComponentOpenSelect:
    case kComponentCloseSelect:
    case kComponentTargetSelect:
        return noErr;
    case kComponentVersionSelect:
        return 0x20001;
    case kComponentCanDoSelect: {
        short what = (short)a[0];
        return what == kImageCodecGetCodecInfoSelect || what == kImageCodecPrepareToCompressFramesSelect || what == kImageCodecEncodeFrameSelect ||
               what == kImageCodecCompleteFrameSelect || (what < 0 && what >= kComponentVersionSelect);
    }
    case kImageCodecGetCodecInfoSelect: {
        CodecInfo *i = (CodecInfo *)a[0];
        memset(i, 0, sizeof *i);
        i->version = i->revisionLevel = 1;
        i->vendor = 'test';
        i->compressFlags = codecInfoDoes32;
        i->formatFlags = codecInfoDepth32;
        return noErr;
    }
    case kImageCodecPrepareToCompressFramesSelect: {
        target = (ICMCompressorSessionRef)a[4];
        ImageDescriptionHandle d = (ImageDescriptionHandle)a[2];
        printf("  prepare options %d description %s %dx%d\n", a[3] != 0, name((*d)->cType), (*d)->width, (*d)->height);
        int w = 16;
        SInt32 format = k32ARGBPixelFormat;
        CFNumberRef fn = CFNumberCreate(NULL, kCFNumberSInt32Type, &format), wn = CFNumberCreate(NULL, kCFNumberIntType, &w);
        const void *keys[] = {kCVPixelBufferPixelFormatTypeKey, kCVPixelBufferWidthKey, kCVPixelBufferHeightKey}, *values[] = {fn, wn, wn};
        *(CFDictionaryRef *)a[0] = CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFRelease(fn);
        CFRelease(wn);
        return noErr;
    }
    case kImageCodecEncodeFrameSelect:
        printf("  encode flags %ld\n", a[0]);
        return emit((ICMCompressorSourceFrameRef)a[1], a[0]);
    case kImageCodecCompleteFrameSelect:
        printf("  complete\n");
        return noErr;
    }
    return badComponentSelector;
}

static void decompress(void)
{
    ICMDecompressionSessionOptionsRef o = NULL, copy = NULL;
    ICMDecompressionSessionOptionsCreate(NULL, &o);
    OSStatus err = ICMDecompressionSessionOptionsCreateCopy(NULL, o, &copy);
    ComponentValueType vt = 0;
    ByteCount size = 99, used = 99;
    UInt32 flags = 0;
    printf("decompression options copy %ld %d kept %d id %d\n", (long)err, copy != o, ICMDecompressionSessionOptionsRetain(copy) == copy,
           CFGetTypeID(copy) == ICMDecompressionSessionOptionsGetTypeID());
    ICMDecompressionSessionOptionsRelease(copy);
    const ComponentPropertyID ids[] = {kICMDecompressionSessionOptionsPropertyID_DisplayOrderRequired, kICMDecompressionSessionOptionsPropertyID_DecompressorComponent,
        kICMDecompressionSessionOptionsPropertyID_Accuracy, kICMDecompressionSessionOptionsPropertyID_FieldMode, kICMDecompressionSessionOptionsPropertyID_MaxBufferCount,
        kICMDecompressionSessionOptionsPropertyID_OutputAheadTime, kICMDecompressionSessionOptionsPropertyID_ApertureMode};
    for (int k = 0; k < 7; ++k) {
        size = 99;
        vt = 0;
        err = ICMDecompressionSessionOptionsGetPropertyInfo(o, kQTPropertyClass_ICMDecompressionSessionOptions, ids[k], &vt, &size, &flags);
        printf("  %s info %ld %s %lu %lx\n", name(ids[k]), (long)err, name(vt), (unsigned long)size, (unsigned long)flags);
    }
    ICMDecompressionFrameOptionsRef fo = NULL, fc = NULL;
    err = ICMDecompressionFrameOptionsCreate(NULL, &fo);
    CVPixelBufferRef b = pixels(1), back = NULL;
    OSStatus e1 = ICMDecompressionFrameOptionsSetProperty(fo, kQTPropertyClass_ICMDecompressionFrameOptions, kICMDecompressionFrameOptionsPropertyID_DestinationPixelBuffer, sizeof b, &b);
    OSStatus e2 = ICMDecompressionFrameOptionsCreateCopy(NULL, fo, &fc);
    OSStatus e3 = ICMDecompressionFrameOptionsGetProperty(fc, kQTPropertyClass_ICMDecompressionFrameOptions, kICMDecompressionFrameOptionsPropertyID_DestinationPixelBuffer, sizeof back, &back, &used);
    printf("frame options %ld set %ld copy %ld get %ld same %d used %lu kept %d id %d", (long)err, (long)e1, (long)e2, (long)e3, back == b,
           (unsigned long)used, ICMDecompressionFrameOptionsRetain(fc) == fc, CFGetTypeID(fc) == ICMDecompressionFrameOptionsGetTypeID());
    err = ICMDecompressionFrameOptionsGetPropertyInfo(fo, kQTPropertyClass_ICMDecompressionFrameOptions, kICMDecompressionFrameOptionsPropertyID_DestinationPixelBuffer, &vt, &size, &flags);
    printf(" info %ld %s %lu %lx\n", (long)err, name(vt), (unsigned long)size, (unsigned long)flags);
    ICMDecompressionFrameOptionsRelease(fc);
    ICMDecompressionFrameOptionsRelease(fc);
    ICMDecompressionFrameOptionsRelease(fo);
    ICMDecompressionSessionOptionsRelease(copy);
    ICMDecompressionSessionOptionsRelease(o);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    all_options();
    Handle memory = NewHandleClear(sizeof(Handle));
    *(Handle *)*memory = NewHandle(0);
    Movie m = NewMovie(0);
    SetMovieTimeScale(m, 600);
    Track t = NewMovieTrack(m, 16 << 16, 16 << 16, 0);
    media = NewTrackMedia(t, VideoMediaType, 600, memory, HandleDataHandlerSubType);
    BeginMediaEdits(media);
    compress(kAnimationCodecType, true);
    EndMediaEdits(media);
    printf("media %lld samples %ld\n", GetMediaDisplayDuration(media), GetMediaSampleCount(media));
    media = NULL;
    DisposeMovie(m);
    ComponentDescription d = {compressorComponentType, OURS, 'test', codecInfoDoes32, 0};
    Component c = RegisterComponent(&d, NewComponentRoutineUPP((ComponentRoutineProcPtr)compressor), 0, NULL, NULL, NULL);
    printf("registered %d\n", c != NULL);
    compress(OURS, false);
    decompress();
    return 0;
}
