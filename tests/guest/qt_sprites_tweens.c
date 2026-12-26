// sdk: 10.6
// The Sprite Toolbox, tweens, the effects list and parameter dialog, wired actions, QTML mutexes and the
// component callbacks' exported Invoke functions (docs/specs/quicktime-rest.md, Phase 8). Expected results
// come from documentation only:
// - QuickTime 4 Reference, Sprite Toolbox: NewSpriteWorld ("not ... nil for both" background colour and
//   GWorld; the background GWorld must match the sprite layer, gWorldsNotSameDepthAndSizeErr -2066),
//   SpriteWorldIdle ("the only function that causes drawing to occur"; kSpriteWorldDidDraw,
//   kSpriteWorldPreflight, kSpriteWorldNeedsToDraw), NewSprite ("Sprites with lower layer values appear in
//   front"), SetSpriteProperty (values for Visible and Layer cast to void*; property changes invalidate;
//   invalidSpritePropertyErr -2065), GetSpriteProperty (copies into *propertyValue), SpriteWorldHitTest
//   (the frontmost sprite; hit testing "does not occur unless you pass" spriteHitTestBounds or
//   spriteHitTestImage), SpriteHitTest, InvalidateSpriteWorld (nil means the whole world).
// - QuickTime 4 Reference, Tween Components: the tween container (kTweenEntry, kTweenType, kTweenData,
//   kTweenStartOffset, kTweenDuration) and the native tween types, "linear interpolations" between two
//   values; What's New in QuickTime 6: QTDoTweenPtr.
// - QuickTime 4 Reference, Effects: QTGetEffectsList (a kEffectNameAtom/kEffectTypeAtom pair per effect;
//   elOptionsIncludeNoneInList), QTCreateStandardParameterDialog (noCodecErr -8961 for an invalid list),
//   QTIsStandardParameterDialogEvent (featureUnsupported -2053 when the event is not handled).
// - Movies.h (10.6 SDK) and TN2111: wired action atoms (kAction 'actn', kWhichAction 'whic', kActionParameter
//   'parm'), kActionMovieGoToTime, kActionMovieSetVolume, movieExecuteWiredActionDontExecute.
// - QuickTime for Windows reference (QTML): QTMLTryGrabMutex ("Returns TRUE if you are able to immediately
//   grab the mutex ... without having to wait"; "determine if you can grab the mutex, without actually
//   grabbing it"), QTMLYieldCPUTime.
// - The UPP rule (carbon-core.md): the exported Invoke...UPP functions call the routine.
// - Decisions in docs/specs/quicktime-rest.md: big-endian tween data and native results, clamping outside
//   the tween's duration, recursive QTML mutexes, the empty effects list, paramErr for unknown wired
//   action procs.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static const UInt8 RED[4] = {0xFF, 0xE0, 0x10, 0x10}, BLUE[4] = {0xFF, 0x10, 0x10, 0xE0};

static GWorldPtr world(int size)
{
    Rect r = {0, 0, (short)size, (short)size};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    return gw;
}

static char pixel(GWorldPtr gw, int x, int y)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    const UInt8 *p = (const UInt8 *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm) + 4 * x;
    if (p[1] > 0xC0 && p[2] > 0xC0 && p[3] > 0xC0) return 'W';
    if (p[1] > 0xC0 && p[3] < 0x40) return 'R';
    if (p[3] > 0xC0 && p[1] < 0x40) return 'B';
    return '?';
}

static ImageDescriptionHandle image(const UInt8 colour[4], Ptr *data)
{
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 2;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    (*d)->dataSize = 16;
    *data = NewPtr(16);
    for (int k = 0; k < 4; ++k) memcpy(*data + 4 * k, colour, 4);
    return d;
}

static long idle(SpriteWorld sw, long in)
{
    long out = -1;
    OSErr err = SpriteWorldIdle(sw, in, &out);
    return err ? err : out;
}

static void sprites(void)
{
    GWorldPtr dest = world(8), layer = world(8), odd = world(4);
    RGBColor white = {0xFFFF, 0xFFFF, 0xFFFF};
    SpriteWorld sw = NULL, bad = (SpriteWorld)1;
    printf("no background %d mismatched %d\n", NewSpriteWorld(&bad, dest, layer, NULL, NULL),
           NewSpriteWorld(&bad, dest, layer, NULL, odd));
    OSErr err = NewSpriteWorld(&sw, dest, layer, &white, NULL);
    Ptr red = NULL, blue = NULL;
    ImageDescriptionHandle rd = image(RED, &red), bd = image(BLUE, &blue);
    MatrixRecord m;
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, 2 << 16, 2 << 16);
    Sprite s = NULL, s2 = NULL;
    OSErr e2 = NewSprite(&s, sw, rd, red, &m, true, 0);
    printf("world %d sprite %d first idle %ld pixels %c %c\n", err, e2, idle(sw, 0), pixel(dest, 3, 3), pixel(dest, 0, 0));
    printf("second idle %ld\n", idle(sw, 0));
    InvalidateSpriteWorld(sw, NULL);
    printf("preflight %ld then %ld\n", idle(sw, kSpriteWorldPreflight), idle(sw, 0));
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, 5 << 16, 5 << 16);
    SetSpriteProperty(s, kSpritePropertyMatrix, &m);
    printf("moved idle %ld pixels %c %c\n", idle(sw, 0), pixel(dest, 6, 6), pixel(dest, 3, 3));
    Point inside = {6, 6}, outside = {1, 1};
    Sprite hit = (Sprite)1, miss = (Sprite)1, untested = (Sprite)1;
    SpriteWorldHitTest(sw, spriteHitTestBounds, inside, &hit);
    SpriteWorldHitTest(sw, spriteHitTestBounds, outside, &miss);
    OSErr no_flags = SpriteWorldHitTest(sw, 0, inside, &untested);
    Boolean was = 0;
    SpriteHitTest(s, spriteHitTestBounds, inside, &was);
    printf("hit %d miss %d no flags %d untouched %d sprite hit %d\n", hit == s, miss == NULL, no_flags, untested == (Sprite)1, was);
    NewSprite(&s2, sw, bd, blue, &m, true, -1);
    printf("blue in front idle %ld pixel %c\n", idle(sw, 0), pixel(dest, 6, 6));
    SetSpriteProperty(s, kSpritePropertyLayer, (void *)(long)-2);
    short layer_value = 0;
    GetSpriteProperty(s, kSpritePropertyLayer, &layer_value);
    printf("red to front idle %ld pixel %c layer %d\n", idle(sw, 0), pixel(dest, 6, 6), layer_value);
    SetSpriteProperty(s, kSpritePropertyVisible, (void *)(long)false);
    hit = (Sprite)1;
    SpriteWorldHitTest(sw, spriteHitTestBounds, inside, &hit);
    printf("red hidden idle %ld pixel %c hit blue %d\n", idle(sw, 0), pixel(dest, 6, 6), hit == s2);
    printf("bad property %d\n", SetSpriteProperty(s, 77, NULL));
    DisposeSprite(s2);
    printf("after dispose idle %ld pixel %c\n", idle(sw, 0), pixel(dest, 6, 6));
    DisposeAllSprites(sw);
    DisposeSpriteWorld(sw);
    DisposeSpriteWorld(NULL);
    DisposeGWorld(dest);
    DisposeGWorld(layer);
    DisposeGWorld(odd);
}

static QTAtomContainer tween(UInt32 type, const void *data, long size, long duration, long start)
{
    QTAtomContainer c = NULL;
    QTNewAtomContainer(&c);
    QTAtom entry = 0;
    QTInsertChild(c, kParentAtomIsContainer, kTweenEntry, 1, 0, 0, NULL, &entry);
    UInt32 t = EndianU32_NtoB(type);
    QTInsertChild(c, entry, kTweenType, 1, 0, 4, &t, NULL);
    QTInsertChild(c, entry, kTweenData, 1, 0, size, (void *)data, NULL);
    if (duration) {
        UInt32 d = EndianU32_NtoB((UInt32)duration);
        QTInsertChild(c, entry, kTweenDuration, 1, 0, 4, &d, NULL);
    }
    if (start) {
        UInt32 s = EndianU32_NtoB((UInt32)start);
        QTInsertChild(c, entry, kTweenStartOffset, 1, 0, 4, &s, NULL);
    }
    return c;
}

static void tweens(void)
{
    short shorts[2] = {(short)EndianU16_NtoB(0), (short)EndianU16_NtoB(100)};
    QTAtomContainer c = tween(kTweenTypeShort, shorts, 4, 0, 0);
    QTAtom entry = QTFindChildByID(c, kParentAtomIsContainer, kTweenEntry, 1, NULL);
    QTTweener tw = NULL;
    OSErr err = QTNewTween(&tw, c, entry, 10);
    Handle result = NewHandle(0);
    long size = 0;
    OSErr d = QTDoTween(tw, 5, result, &size, NULL, NULL);
    short v5 = size == 2 && GetHandleSize(result) >= 2 ? *(short *)*result : -1;
    QTDoTween(tw, 0, result, &size, NULL, NULL);
    short v0 = GetHandleSize(result) >= 2 ? *(short *)*result : -1;
    QTDoTween(tw, 10, result, &size, NULL, NULL);
    short v10 = GetHandleSize(result) >= 2 ? *(short *)*result : -1;
    QTDoTween(tw, 20, result, &size, NULL, NULL);
    short v20 = GetHandleSize(result) >= 2 ? *(short *)*result : -1;
    short ptr = -1;
    OSErr p = QTDoTweenPtr(tw, 2, (Ptr)&ptr, sizeof(ptr));
    char tiny = 0;
    printf("short tween new %d do %d size %ld values %d %d %d %d ptr %d %d small %d\n", err, d, size, v0, v5, v10, v20, p,
           ptr, QTDoTweenPtr(tw, 2, &tiny, 1));
    QTDisposeTween(tw);
    QTDisposeAtomContainer(c);

    Fixed fixeds[2] = {(Fixed)EndianU32_NtoB(0), (Fixed)EndianU32_NtoB(0x10000)};
    c = tween(kTweenTypeFixed, fixeds, 8, 20, 0);
    tw = NULL;
    QTNewTween(&tw, c, QTFindChildByID(c, kParentAtomIsContainer, kTweenEntry, 1, NULL), 10);
    Fixed f = 0;
    QTDoTweenPtr(tw, 10, (Ptr)&f, sizeof(f));
    printf("fixed tween with duration 20 at 10: %lx\n", (unsigned long)f);
    QTDisposeTween(tw);
    QTDisposeAtomContainer(c);

    short points[4] = {(short)EndianU16_NtoB(0), (short)EndianU16_NtoB(0), (short)EndianU16_NtoB(10),
                       (short)EndianU16_NtoB(20)};
    c = tween(kTweenTypePoint, points, 8, 0, 5);
    tw = NULL;
    QTNewTween(&tw, c, QTFindChildByID(c, kParentAtomIsContainer, kTweenEntry, 1, NULL), 15);
    Point pt = {-1, -1}, pt2 = {-1, -1};
    QTDoTweenPtr(tw, 5, (Ptr)&pt, sizeof(pt));
    QTDoTweenPtr(tw, 10, (Ptr)&pt2, sizeof(pt2));
    printf("point tween start 5: at 5 %d,%d at 10 %d,%d\n", pt.v, pt.h, pt2.v, pt2.h);
    QTDisposeTween(tw);
    QTDisposeAtomContainer(c);

    c = tween('3sca', shorts, 4, 0, 0);
    tw = (QTTweener)1;
    err = QTNewTween(&tw, c, QTFindChildByID(c, kParentAtomIsContainer, kTweenEntry, 1, NULL), 10);
    printf("unsupported tween %d tweener %d\n", err, tw == NULL);
    QTDisposeAtomContainer(c);
}

static void effects(void)
{
    QTAtomContainer list = NULL, with_none = NULL;
    OSErr e1 = QTGetEffectsList(&list, -1, -1, 0);
    OSErr e2 = QTGetEffectsList(&with_none, -1, -1, elOptionsIncludeNoneInList);
    printf("effects list %d container %d names %d with none %d names %d types %d\n", e1, list != NULL,
           list ? QTCountChildrenOfType(list, kParentAtomIsContainer, kEffectNameAtom) : -1, e2,
           with_none ? QTCountChildrenOfType(with_none, kParentAtomIsContainer, kEffectNameAtom) : -1,
           with_none ? QTCountChildrenOfType(with_none, kParentAtomIsContainer, kEffectTypeAtom) : -1);
    QTAtomContainer ext = NULL;
    OSErr e3 = QTGetEffectsListExtended(&ext, -1, -1, 0, 0, 0, NULL, NULL);
    printf("extended list %d names %d\n", e3, ext ? QTCountChildrenOfType(ext, kParentAtomIsContainer, kEffectNameAtom) : -1);
    QTAtomContainer params = NULL;
    QTNewAtomContainer(&params);
    Fixed fps = 99;
    QTParameterDialog dlg = 5;
    EventRecord ev;
    memset(&ev, 0, sizeof(ev));
    printf("speed %d %lx dialog %d %ld event %d dismiss %d action %d\n", QTGetEffectSpeed(params, &fps),
           (unsigned long)fps, QTCreateStandardParameterDialog(NULL, params, 0, &dlg), (long)dlg,
           QTIsStandardParameterDialogEvent(&ev, 0), QTDismissStandardParameterDialog(0),
           QTStandardParameterDialogDoAction(0, pdActionSetDialogTitle, NULL));
}

static int wired_calls;
static pascal OSErr wired(Movie m, void *refcon, long flags, QTAtomContainer actions)
{
    ++wired_calls;
    printf("  wired proc %ld flags %ld actions %d\n", (long)refcon, flags,
           QTCountChildrenOfType(actions, kParentAtomIsContainer, kAction));
    return noErr;
}

static QTAtomContainer action(long which, const void *param, long size)
{
    QTAtomContainer c = NULL;
    QTNewAtomContainer(&c);
    QTAtom a = 0;
    QTInsertChild(c, kParentAtomIsContainer, kAction, 1, 0, 0, NULL, &a);
    long w = EndianS32_NtoB(which);
    QTInsertChild(c, a, kWhichAction, 1, 0, 4, &w, NULL);
    if (param) QTInsertChild(c, a, kActionParameter, 1, 0, size, (void *)param, NULL);
    return c;
}

static void wired_actions(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track t = NewMovieTrack(movie, 0, 0, 0x100);
    Media md = NewTrackMedia(t, VideoMediaType, 600, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 2;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle frame = NewHandleClear(16);
    BeginMediaEdits(md);
    AddMediaSample(md, frame, 0, 16, 1800, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(md);
    InsertMediaIntoTrack(t, 0, 0, 1800, fixed1);
    MovieExecuteWiredActionsUPP upp = NewMovieExecuteWiredActionsUPP(wired);
    OSErr a1 = AddMovieExecuteWiredActionsProc(movie, upp, (void *)1);
    OSErr a2 = AddMovieExecuteWiredActionsProc(movie, upp, (void *)2);
    printf("add procs %d %d\n", a1, a2);
    long when = EndianS32_NtoB(1200);
    QTAtomContainer go = action(kActionMovieGoToTime, &when, 4);
    OSErr err = MovieExecuteWiredActions(movie, 0, go);
    printf("handled by a proc err %d time %ld\n", err, (long)GetMovieTime(movie, NULL));
    RemoveMovieExecuteWiredActionsProc(movie, upp, (void *)1);
    RemoveMovieExecuteWiredActionsProc(movie, upp, (void *)2);
    err = MovieExecuteWiredActions(movie, 0, go);
    printf("nothing handles it err %d time %ld\n", err, (long)GetMovieTime(movie, NULL));
    SetMovieGWorld(movie, world(8), NULL);
    Rect box = {0, 0, 8, 8};
    MovieController mc = NewMovieController(movie, &box, mcTopLeftMovie | mcNotVisible);
    err = MovieExecuteWiredActions(movie, 0, go);
    printf("go to time err %d time %ld\n", err, (long)GetMovieTime(movie, NULL));
    long early = EndianS32_NtoB(600);
    QTAtomContainer go2 = action(kActionMovieGoToTime, &early, 4);
    err = MovieExecuteWiredActions(movie, movieExecuteWiredActionDontExecute, go2);
    printf("dont execute err %d time %ld\n", err, (long)GetMovieTime(movie, NULL));
    short vol = (short)EndianS16_NtoB(0x80);
    QTAtomContainer setvol = action(kActionMovieSetVolume, &vol, 2);
    err = MovieExecuteWiredActions(movie, 0, setvol);
    OSErr r2 = RemoveMovieExecuteWiredActionsProc(movie, upp, (void *)1);
    printf("volume err %d volume %x remove a missing proc %d\n", err, GetMovieVolume(movie), r2);
    MovieExecuteWiredActions(movie, 0, action(kActionMovieGoToEnd, NULL, 0));
    long end = GetMovieTime(movie, NULL);
    MovieExecuteWiredActions(movie, 0, action(kActionMovieStepBackward, NULL, 0));
    long back = GetMovieTime(movie, NULL);
    printf("end %ld step back %ld\n", end, back);
    QTAtomContainer unknown = action(99999, NULL, 0);
    err = MovieExecuteWiredActions(movie, 0, unknown);
    printf("unknown action %d calls %d\n", err, wired_calls);
    DisposeMovieController(mc);
    DisposeMovie(movie);
}

static QTMLMutex shared;
static Boolean other_try;
static void *try_from_other(void *unused)
{
    other_try = QTMLTryGrabMutex(shared);
    return NULL;
}

static void qtml(void)
{
    shared = QTMLCreateMutex();
    printf("mutex %d", shared != NULL);
    QTMLGrabMutex(shared);
    Boolean mine = QTMLTryGrabMutex(shared);
    pthread_t th;
    other_try = 7;
    pthread_create(&th, NULL, try_from_other, NULL);
    pthread_join(th, NULL);
    Boolean held = other_try;
    QTMLReturnMutex(shared);
    other_try = 7;
    pthread_create(&th, NULL, try_from_other, NULL);
    pthread_join(th, NULL);
    printf(" owner try %d other while held %d other after return %d\n", mine, held, other_try);
    QTMLDestroyMutex(shared);
    struct timeval a, b;
    gettimeofday(&a, NULL);
    QTMLYieldCPU();
    QTMLYieldCPUTime(20, 0);
    gettimeofday(&b, NULL);
    long ms = (b.tv_sec - a.tv_sec) * 1000 + (b.tv_usec - a.tv_usec) / 1000;
    printf("yield waited %d\n", ms >= 19);
}

static pascal OSErr export_property(void *refcon, long track, OSType type, void *value)
{
    printf("  export property refcon %ld track %ld\n", (long)refcon, track);
    return 11;
}

static pascal void tune_status(const TuneStatus *status, long refcon)
{
    printf("  tune callback refcon %ld\n", refcon);
}

static pascal void time_trigger(void *refcon)
{
    printf("  time trigger refcon %ld\n", (long)refcon);
}

static pascal OSErr movie_progress(Movie m, short message, short op, Fixed percent, long refcon)
{
    printf("  progress message %d percent %lx refcon %ld\n", message, (unsigned long)percent, refcon);
    return 13;
}

static pascal OSErr icm_progress(short message, Fixed completeness, long refcon)
{
    printf("  icm progress %d refcon %ld\n", message, refcon);
    return 17;
}

static void callbacks(void)
{
    printf("export property result %d\n",
           (InvokeMovieExportGetPropertyUPP)((void *)3, 2, 'xxxx', NULL, (MovieExportGetPropertyUPP)export_property));
    (InvokeTuneCallBackUPP)(NULL, 4, (TuneCallBackUPP)tune_status);
    (InvokeImageCodecTimeTriggerUPP)((void *)6, (ImageCodecTimeTriggerUPP)time_trigger);
    printf("movie progress result %d\n",
           (InvokeMovieProgressUPP)(NULL, movieProgressUpdatePercent, progressOpFlatten, 0x8000, 8,
                                    (MovieProgressUPP)movie_progress));
    printf("icm progress result %d\n", (InvokeICMProgressUPP)(codecProgressOpen, 0, 9, (ICMProgressUPP)icm_progress));
}

int main(void)
{
    EnterMovies();
    sprites();
    tweens();
    effects();
    wired_actions();
    qtml();
    callbacks();
    printf("done\n");
    return 0;
}
