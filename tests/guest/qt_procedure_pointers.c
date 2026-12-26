// sdk: 10.6
// Every kind of QuickTime procedure pointer made, called and disposed of, with the words a procedure receives.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wint-to-pointer-cast"
#include <stdarg.h>
#include <stdio.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static int count;
static long seen;

static long any(long first, ...)
{
    va_list more;
    va_start(more, first);
    seen = first;
    for (int k = 1; k < count; ++k) seen = seen * 10 + va_arg(more, long);
    va_end(more);
    return 1;
}

#define V(name, words, args)                                               \
    do {                                                                   \
        name##UPP u = New##name##UPP((void *)any);                         \
        count = words;                                                     \
        long back = Invoke##name##UPP args;                                \
        printf("%s %d %ld %ld\n", #name, u == (name##UPP)any, seen, back); \
        Dispose##name##UPP(u);                                             \
    } while (0)
#define N(name, words, args)                                     \
    do {                                                         \
        name##UPP u = New##name##UPP((void *)any);               \
        count = words;                                           \
        Invoke##name##UPP args;                                  \
        printf("%s %d %ld\n", #name, u == (name##UPP)any, seen); \
        Dispose##name##UPP(u);                                   \
    } while (0)
#define P(name)                                     \
    do {                                            \
        name##UPP u = New##name##UPP((void *)any);  \
        printf("%s %d\n", #name, u == (void *)any); \
        Dispose##name##UPP(u);                      \
    } while (0)

int main(void)
{
    V(Actions, 4, ((void *)1, (Track)2, 3, (QTEventRecordPtr)4, u));
    V(CDataHandler, 2, ((const char *)1, 2, u));
    V(CharDataHandler, 2, ((const char *)1, 2, u));
    V(CommentHandler, 2, ((const char *)1, 2, u));
    N(DataHCompletion, 3, ((Ptr)1, 2, 3, u));
    V(DoMCAction, 4, ((void *)1, 2, (void *)3, (Boolean *)4, u));
    V(EndDocumentHandler, 1, (1, u));
    V(EndElementHandler, 2, ((const char *)1, 2, u));
    V(GetMovie, 4, (1, 2, (void *)3, (void *)4, u));
    N(ICMAlignment, 2, ((Rect *)1, 2, u));
    N(ICMCompletion, 3, (1, 2, 3, u));
    V(ICMConvertDataFormat, 8, ((void *)1, 2, (Handle)3, (Handle)4, (void *)5, 6, (void **)7, (long *)8, u));
    N(ICMCursorShielded, 3, ((const Rect *)1, (void *)2, 3, u));
    V(ICMData, 3, ((Ptr *)1, 2, 3, u));
    V(ICMFlush, 3, ((Ptr)1, 2, 3, u));
    N(ICMMemoryDisposed, 2, ((Ptr)1, (void *)2, u));
    P(ICMProgress);
    N(ImageCodecDrawBandComplete, 3, ((void *)1, (ComponentResult)2, (UInt32)3, u));
    V(ImageCodecMPDrawBand, 2, ((void *)1, (ImageSubCodecDecompressRecord *)2, u));
    P(ImageCodecTimeTrigger);
    V(MCActionFilter, 3, ((MovieController)1, (short *)2, (void *)3, u));
    V(MCActionFilterWithRefCon, 4, ((MovieController)1, 2, (void *)3, 4, u));
    V(MCActionNotification, 6, ((MovieController)1, 2, (void *)3, (UInt32)4, (UInt32 *)5, (void *)6, u));
    V(MovieDrawingComplete, 2, ((Movie)1, 2, u));
    V(MovieExecuteWiredActions, 4, ((Movie)1, (void *)2, 3, (QTAtomContainer)4, u));
    V(MovieExportGetData, 2, ((void *)1, (MovieExportGetDataParams *)2, u));
    P(MovieExportGetProperty);
    V(MovieExportStageReachedCallback, 6, ((OSType)1, (Movie)2, (ComponentInstance)3, (Handle)4, (OSType)5, (void *)6, u));
    N(MoviePrePrerollComplete, 3, ((Movie)1, 2, (void *)3, u));
    V(MoviePreviewCallOut, 1, (1, u));
    P(MovieProgress);
    V(MovieRgnCover, 3, ((Movie)1, (RgnHandle)2, 3, u));
    N(MoviesError, 2, (1, 2, u));
    V(MusicMIDISend, 3, ((ComponentInstance)1, 2, (MusicMIDIPacket *)3, u));
    V(MusicOfflineData, 3, ((Ptr)1, 2, 3, u));
    N(PrePrerollComplete, 3, ((MediaHandler)1, 2, (void *)3, u));
    V(PreprocessInstructionHandler, 3, ((const char *)1, (const char *const *)2, 3, u));
    N(QDPix, 8, ((PixMap *)1, (Rect *)2, (MatrixRecord *)3, 4, (RgnHandle)5, (PixMap *)6, (Rect *)7, 8, u));
    V(QTBandwidthNotification, 3, (1, (void *)2, (void *)3, u));
    N(QTCallBack, 2, ((QTCallBack)1, 2, u));
    V(QTComponentPropertyListenerFilter, 8, ((QTComponentPropertyListenersRef)1, (const QTComponentPropertyListenerCollectionContext *)2, (ComponentInstance)3, (ComponentPropertyClass)4, (ComponentPropertyID)5, (QTComponentPropertyListenerUPP)6, (const void *)7, (const void *)8, u));
    N(QTComponentPropertyListener, 4, ((ComponentInstance)1, (ComponentPropertyClass)2, (ComponentPropertyID)3, (void *)4, u));
    V(QTEffectListFilter, 6, ((Component)1, 2, 3, (OSType)4, (OSType)5, (void *)6, u));
    N(QTMoviePropertyListener, 4, ((Movie)1, (QTPropertyClass)2, (QTPropertyID)3, (void *)4, u));
    N(QTNextTaskNeededSoonerCallback, 3, ((TimeValue)1, (unsigned long)2, (void *)3, u));
    V(QTSModalFilter, 4, ((DialogPtr)1, (const EventRecord *)2, (SInt16 *)3, (void *)4, u));
    V(QTSPanelFilter, 2, ((QTSPanelFilterParams *)1, (void *)2, u));
    N(QTSyncTask, 1, ((void *)1, u));
    N(QTTrackPropertyListener, 4, ((Track)1, (QTPropertyClass)2, (QTPropertyID)3, (void *)4, u));
    V(QTVRBackBufferImaging, 6, ((QTVRInstance)1, (Rect *)2, (UInt16)3, (UInt32)4, (UInt32 *)5, (SInt32)6, u));
    V(QTVRImagingComplete, 2, ((QTVRInstance)1, (SInt32)2, u));
    N(QTVRIntercept, 4, ((QTVRInstance)1, (QTVRInterceptPtr)2, (SInt32)3, (Boolean *)4, u));
    V(QTVRLeavingNode, 5, ((QTVRInstance)1, (UInt32)2, (UInt32)3, (Boolean *)4, (SInt32)5, u));
    V(QTVRMouseOverHotSpot, 4, ((QTVRInstance)1, (UInt32)2, (UInt32)3, (SInt32)4, u));
    N(RTPMPDataRelease, 2, ((UInt8 *)1, (void *)2, u));
    N(RTPPBCallback, 3, ((OSType)1, (void *)2, (void *)3, u));
    V(SCModalFilter, 4, ((DialogRef)1, (EventRecord *)2, (short *)3, 4, u));
    V(SCModalHook, 4, ((DialogRef)1, 2, (void *)3, 4, u));
    V(SGAddFrameBottle, 6, ((SGChannel)1, 2, (TimeValue)3, (TimeScale)4, (const SGCompressInfo *)5, 6, u));
    V(SGCompressBottle, 3, ((SGChannel)1, 2, 3, u));
    V(SGCompressCompleteBottle, 5, ((SGChannel)1, 2, (Boolean *)3, (SGCompressInfo *)4, 5, u));
    V(SGData, 8, ((SGChannel)1, (Ptr)2, 3, (long *)4, 5, (TimeValue)6, 7, 8, u));
    V(SGDisplayBottle, 5, ((SGChannel)1, 2, (MatrixRecord *)3, (RgnHandle)4, 5, u));
    V(SGDisplayCompressBottle, 6, ((SGChannel)1, (Ptr)2, (ImageDescriptionHandle)3, (MatrixRecord *)4, (RgnHandle)5, 6, u));
    V(SGGrabBottle, 3, ((SGChannel)1, 2, 3, u));
    V(SGGrabCompleteBottle, 4, ((SGChannel)1, 2, (Boolean *)3, 4, u));
    V(SGGrabCompressCompleteBottle, 5, ((SGChannel)1, (UInt8 *)2, (SGCompressInfo *)3, (TimeRecord *)4, 5, u));
    V(SGModalFilter, 4, ((DialogRef)1, (const EventRecord *)2, (short *)3, 4, u));
    V(SGTransferFrameBottle, 5, ((SGChannel)1, 2, (MatrixRecord *)3, (RgnHandle)4, 5, u));
    V(StartDocumentHandler, 1, (1, u));
    V(StartElementHandler, 3, ((const char *)1, (const char **)2, 3, u));
    N(StdPix, 8, ((PixMap *)1, (Rect *)2, (MatrixRecord *)3, 4, (RgnHandle)5, (PixMap *)6, (Rect *)7, 8, u));
    V(TextMedia, 4, ((Handle)1, (Movie)2, (short *)3, 4, u));
    V(TrackTransfer, 2, ((Track)1, 2, u));
    P(TuneCallBack);
    N(TunePlayCallBack, 3, ((unsigned long *)1, 2, 3, u));
    V(TweenerData, 8, ((TweenRecord *)1, (void *)2, 3, 4, (Handle)5, (ICMCompletionProcRecordPtr)6, (UniversalProcPtr)7, (void *)8, u));
    N(VdigInt, 2, (1, 2, u));
    return 0;
}
