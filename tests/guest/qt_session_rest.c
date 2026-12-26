// sdk: 10.6
// Rarely used calls of decompression sessions and sequences: flushing, display time and direction, property information,
// multipass storage kept by the program, locking, shielding, async completion; and the component calls of controllers,
// exporters and importers that only take a setting.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static int emitted, dropped, stored, released;
static void *last;

static void tracked(void *refcon, OSStatus result, ICMDecompressionTrackingFlags flags, CVPixelBufferRef pixels, TimeValue64 time, TimeValue64 duration,
                    ICMValidTimeFlags valid, void *reserved, void *frame)
{
    if (flags & kICMDecompressionTracking_EmittingFrame) ++emitted, last = frame;
    if (flags & kICMDecompressionTracking_FrameDropped) ++dropped;
}

static OSStatus put(void *refcon, TimeValue64 at, long index, CFDataRef data) { return ++stored, noErr; }
static OSStatus stamp(void *refcon, TimeValue64 from, ICMMultiPassStorageStep step, TimeValue64 *out) { return *out = from + 1, noErr; }
static OSStatus copy(void *refcon, TimeValue64 at, long index, CFMutableDataRef *out)
{
    *out = CFDataCreateMutable(NULL, 0);
    CFDataSetLength(*out, (CFIndex)at);
    return noErr;
}
static OSStatus gone(void *refcon) { return ++released, noErr; }

static int completed;
static short completed_flags;
static pascal void complete(OSErr err, short flags, long refcon) { ++completed, completed_flags = flags; }

static pascal Boolean action(MovieController mc, short what, void *params, long refcon) { return false; }
static pascal OSErr progress(Movie m, short message, short what, Fixed percent, long refcon) { return noErr; }

#define SAY(text, call) printf(text " %ld\n", (long)(call))

static void sessions(void)
{
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*desc)->idSize = sizeof(ImageDescription);
    (*desc)->cType = kRawCodecType;
    (*desc)->width = (*desc)->height = 4;
    (*desc)->hRes = (*desc)->vRes = 72 << 16;
    (*desc)->frameCount = 1;
    (*desc)->depth = 32;
    (*desc)->clutID = -1;
    ICMDecompressionTrackingCallbackRecord track = {tracked, NULL};
    ICMDecompressionSessionRef s = NULL;
    printf("session %ld", (long)ICMDecompressionSessionCreate(NULL, desc, NULL, NULL, &track, &s));
    printf(" retain %d", ICMDecompressionSessionRetain(s) == s);
    ICMDecompressionSessionRelease(s);
    printf(" type %d\n", ICMDecompressionSessionGetTypeID() != 0 && ICMDecompressionSessionGetTypeID() == CFGetTypeID(s));
    static const struct {
        const char *name;
        ComponentPropertyID id;
    } props[] = {{"direction", kICMDecompressionSessionPropertyID_NonScheduledDisplayDirection}, {"time", kICMDecompressionSessionPropertyID_NonScheduledDisplayTime},
                 {"pool", kICMDecompressionSessionPropertyID_PixelBufferPool}, {"shared", kICMDecompressionSessionPropertyID_PixelBufferPoolIsShared}, {"nothing", 'none'}};
    for (int k = 0; k < 5; ++k) {
        ComponentValueType type = 0;
        ByteCount size = 0;
        UInt32 flags = 0;
        printf("property %s: %ld", props[k].name, (long)ICMDecompressionSessionGetPropertyInfo(s, kQTPropertyClass_ICMDecompressionSession, props[k].id, &type, &size, &flags));
        printf(" %c%c%c%c %lu %lx\n", type ? (char)(type >> 24) : '-', type ? (char)(type >> 16) : '-', type ? (char)(type >> 8) : '-', type ? (char)type : '-', size, flags);
    }
    SAY("set direction", ICMDecompressionSessionSetNonScheduledDisplayDirection(s, -fixed1));
    UInt8 pixels[64] = {0};
    for (int k = 0; k < 3; ++k) {
        ICMFrameTimeRecord t = {{0}};
        t.recordSize = sizeof t;
        t.value.lo = 100 * k;
        t.scale = 600;
        t.duration = 100;
        t.rate = fixed1;
        printf("decode %d: %ld", k, (long)ICMDecompressionSessionDecodeFrame(s, pixels, sizeof pixels, NULL, k ? &t : NULL, (void *)(long)(k + 1)));
        printf(" emitted %d\n", emitted);
    }
    SAY("set time", ICMDecompressionSessionSetNonScheduledDisplayTime(s, 100, 600, 0));
    printf("emitted %d last %ld\n", emitted, (long)last);
    SAY("flush", ICMDecompressionSessionFlush(s));
    printf("emitted %d dropped %d last %ld\n", emitted, dropped, (long)last);
    ICMDecompressionSessionRelease(s);

    ICMMultiPassStorageCallbacks calls = {kICMMultiPassStorageCallbacksVersionOne, NULL, put, stamp, copy, gone};
    ICMMultiPassStorageRef storage = NULL;
    printf("own storage %ld", (long)ICMMultiPassStorageCreateWithCallbacks(NULL, &calls, &storage));
    printf(" %d\n", storage != NULL);
    if (storage) {
        CFDataRef data = CFDataCreate(NULL, (const UInt8 *)"abc", 3);
        printf("set %ld", (long)ICMMultiPassStorageSetDataAtTimeStamp(storage, 5, 1, data));
        printf(" stored %d", stored);
        TimeValue64 at = 0;
        printf(" next %ld", (long)ICMMultiPassStorageGetTimeStamp(storage, 5, kICMMultiPassStorage_GetNextTimeStamp, &at));
        printf(" %d", (int)at);
        CFMutableDataRef back = NULL;
        printf(" copy %ld", (long)ICMMultiPassStorageCopyDataAtTimeStamp(storage, 9, 1, &back));
        printf(" %d\n", back ? (int)CFDataGetLength(back) : -1);
        if (back) CFRelease(back);
        ICMMultiPassStorageRelease(storage);
        printf("released %d\n", released);
        CFRelease(data);
    }

    Rect box = {0, 0, 4, 4};
    GWorldPtr world;
    QTNewGWorld(&world, k32ARGBPixelFormat, &box, NULL, NULL, 0);
    ImageSequence seq = 0;
    printf("sequence %ld\n", (long)DecompressSequenceBeginS(&seq, desc, (Ptr)pixels, sizeof pixels, world, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality, NULL));
    SAY("lock", ICMSequenceLockBits(seq, *GetGWorldPixMap(world), 0));
    SAY("unlock", ICMSequenceUnlockBits(seq, 0));
    SAY("shield", ICMShieldSequenceCursor(seq));
    ICMCompletionProcRecord done = {NewICMCompletionUPP(complete), 0};
    printf("complete %ld", (long)ICMDecompressCompleteS(seq, noErr, codecCompletionDest | codecCompletionSource, &done));
    printf(" %d %x\n", completed, completed_flags);
    ICMDecompressComplete(seq, noErr, codecCompletionDest, &done);
    printf("complete again %d %x\n", completed, completed_flags);
    CDSequenceEnd(seq);
    DisposeGWorld(world);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    sessions();
    Movie m = NewMovie(newMovieActive);
    MovieController mc = OpenDefaultComponent(MovieControllerComponentType, 0);
    Point at = {0, 0};
    SAY("controller movie", MCSetMovie(mc, m, NULL, at));
    SAY("filter", MCSetActionFilter(mc, NULL));
    DoMCActionUPP doer = NULL;
    long refcon = 0;
    printf("actions proc %ld", (long)MCGetDoActionsProc(mc, &doer, &refcon));
    printf(" %d\n", doer != NULL);
    if (doer) {
        Boolean handled = 9, looping = 9;
        printf("looping through it %d", InvokeDoMCActionUPP((void *)refcon, mcActionSetLooping, (void *)1, &handled, doer));
        printf(" handled %d", handled);
        MCDoAction(mc, mcActionGetLooping, &looping);
        printf(" now %d\n", looping);
    }
    SAY("remove movie", MCRemoveMovie(mc));
    printf("movie then %d\n", MCGetIndMovie(mc, 0) != NULL);
    CloseComponent(mc);
    MovieExportComponent out = OpenDefaultComponent(MovieExportType, 'WAVE');
    SAY("export progress", MovieExportSetProgressProc(out, NewMovieProgressUPP(progress), 0));
    SoundDescriptionHandle sound = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (**sound).descSize = sizeof(SoundDescription);
    (**sound).dataFormat = 'sowt';
    (**sound).numChannels = 1;
    (**sound).sampleSize = 16;
    (**sound).sampleRate = 22050u << 16;
    SAY("export description", MovieExportSetSampleDescription(out, (SampleDescriptionHandle)sound, SoundMediaType));
    SAY("export property proc", MovieExportSetGetMoviePropertyProc(out, NULL, NULL));
    OSType type = 0;
    Handle extra = NewHandle(0);
    SAY("export auxiliary", MovieExportGetAuxiliaryData(out, extra, &type));
    CloseComponent(out);
    MovieImportComponent in = OpenDefaultComponent(MovieImportType, 'WAVE');
    SAY("import description", MovieImportSetSampleDescription(in, (SampleDescriptionHandle)sound, SoundMediaType));
    SampleDescriptionHandle got = NULL;
    printf("import description back %ld", (long)MovieImportGetSampleDescription(in, &got, &type));
    printf(" %d\n", got != NULL);
    SAY("import auxiliary", MovieImportSetAuxiliaryData(in, extra, 'styl'));
    SAY("import idle manager", MovieImportSetIdleManager(in, NULL));
    SAY("import media ref", MovieImportSetMediaDataRef(in, extra, HandleDataHandlerSubType));
    QTAtomContainer settings = NULL;
    QTNewAtomContainer(&settings);
    SAY("import settings", MovieImportSetSettingsFromAtomContainer(in, settings));
    TimeRecord when;
    SAY("import estimate", MovieImportEstimateCompletionTime(in, &when));
    CloseComponent(in);
    DisposeMovie(m);
    return 0;
}
