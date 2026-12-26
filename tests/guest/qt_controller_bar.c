// sdk: 10.6
// The movie controller's visible bar in an offscreen world: drawing it, clicks on its buttons and slider, its pictures,
// its movie by index and a change of port.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

enum { W = 320, H = 100 };
static CGrafPtr world, other;

static Handle memory(void)
{
    Handle bytes = NewHandle(0), ref = NULL;
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

static Movie movie(void)
{
    Movie m = NewMovie(newMovieActive);
    Rect box = {0, 0, 60, W};
    GWorldPtr w;
    QTNewGWorld(&w, k32ARGBPixelFormat, &box, NULL, NULL, 0);
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    SetGWorld(w, NULL);
    RGBColor red = {0xffff, 0, 0};
    RGBForeColor(&red);
    PaintRect(&box);
    SetGWorld(port, device);
    Track t = NewMovieTrack(m, W << 16, 60 << 16, kNoVolume);
    Media media = NewTrackMedia(t, VideoMediaType, 600, memory(), HandleDataHandlerSubType);
    ImageDescriptionHandle d = NULL;
    MakeImageDescriptionForPixMap(GetGWorldPixMap(w), &d);
    BeginMediaEdits(media);
    Handle data = NULL;
    PtrToHand(GetPixBaseAddr(GetGWorldPixMap(w)), &data, QTGetPixMapHandleRowBytes(GetGWorldPixMap(w)) * 60);
    for (int k = 0; k < 10; ++k) AddMediaSample(media, data, 0, GetHandleSize(data), 600, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(t, 0, 0, GetMediaDuration(media), fixed1);
    SetMovieGWorld(m, world, NULL);
    return m;
}

static int inked(GWorldPtr w, int top, int left, int bottom, int right)
{
    PixMapHandle p = GetGWorldPixMap(w);
    int n = 0;
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x) n += (EndianU32_BtoN(((UInt32 *)(void *)(GetPixBaseAddr(p) + y * QTGetPixMapHandleRowBytes(p)))[x]) & 0xffffff) != 0xffffff;
    return n;
}

static int actions[200];
static pascal Boolean filter(MovieController mc, short action, void *params, long refcon)
{
    if (action >= 0 && action < 200) ++actions[action];
    return false;
}

static int bar(WindowRef window, int from, int to)
{
    Rect r = {0, 0, H, W};
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    SetGWorld(other, NULL);
    EraseRect(&r);
    CopyBits(GetPortBitMapForCopyBits(GetWindowPort(window)), GetPortBitMapForCopyBits(other), &r, &r, srcCopy, NULL);
    SetGWorld(port, device);
    return inked(other, 60, from, 76, to);
}

static void click(MovieController mc, WindowRef window, const char *what, int v, int h)
{
    EventRecord e;
    memset(&e, 0, sizeof e);
    memset(actions, 0, sizeof actions);
    e.what = mouseDown;
    e.where.v = v;
    e.where.h = h;
    LocalToGlobal(&e.where);
    e.when = TickCount();
    e.modifiers = btnState;
    TimeRecord t;
    printf("%s: %d", what, MCIsPlayerEvent(mc, &e) != 0);
    printf(" time %ld rate %ld actions", (long)GetMovieTime(MCGetIndMovie(mc, 0), &t), (long)GetMovieRate(MCGetIndMovie(mc, 0)) >> 16);
    for (int k = 2; k < 200; ++k)
        if (actions[k]) printf(" %d", k);
    printf("\n");
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    Rect box = {0, 0, H, W}, place = {100, 100, 100 + H, 100 + W};
    WindowRef window = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowNoAttributes, &place, &window);
    QTNewGWorld(&other, k32ARGBPixelFormat, &box, NULL, NULL, 0);
    world = GetWindowPort(window);
    SetPortWindowPort(window);
    EraseRect(&box);
    Movie m = movie();
    printf("movie lasts %ld error %d\n", (long)GetMovieDuration(m), GetMoviesError());
    Rect where = {0, 0, 76, W}, r = {0};
    MovieController mc = NewMovieController(m, &where, mcScaleMovieToFit);
    printf("controller %d\n", mc != NULL);
    printf("movie by index %d %d", MCGetIndMovie(mc, 1) == m, MCGetIndMovie(mc, 0) == m);
    printf(" port %d", MCGetControllerPort(mc) == world);
    printf(" visible %ld\n", (long)MCGetVisible(mc));
    printf("bounds %ld", (long)MCGetControllerBoundsRect(mc, &r));
    printf(" %d %d %d %d\n", r.top, r.left, r.bottom, r.right);
    MCDoAction(mc, mcActionGetTimeSliderRect, &r);
    printf("slider %d %d %d %d\n", r.top, r.left, r.bottom, r.right);
    printf("draw %ld", (long)MCDraw(mc, window));
    int whole = bar(window, 0, W);
    printf(" bar %d\n", whole > W * 8);
    fprintf(stderr, "bar %d\n", whole);
    MCSetActionFilterWithRefCon(mc, NewMCActionFilterWithRefConUPP(filter), 0);
    click(mc, window, "nothing there", 90, 100);
    click(mc, window, "step forward", 68, W - 8);
    click(mc, window, "step back", 68, W - 24);
    click(mc, window, "slider", 68, W / 2);
    click(mc, window, "play", 68, 8);
    click(mc, window, "stop", 68, 8);
    click(mc, window, "movie", 30, 100);
    MCDoAction(mc, mcActionPlay, 0);
    Point at = {68, W - 8};
    memset(actions, 0, sizeof actions);
    printf("click %ld", (long)MCClick(mc, window, at, TickCount(), 0));
    printf(" steps %d\n", actions[mcActionStep]);
    printf("set port %ld", (long)MCSetControllerPort(mc, other));
    printf(" %d", MCGetControllerPort(mc) == other);
    CGrafPtr port;
    GDHandle device;
    GetMovieGWorld(m, &port, &device);
    printf(" movie's %d\n", port == other);
    static const long parts[] = {1, 2, 3, 4, 5, 6, 7, 128, 129, 256};
    for (int k = 0; k < 10; ++k) {
        void *part = NULL;
        printf("interface element %ld: %ld", parts[k], (long)MCGetInterfaceElement(mc, parts[k], &part));
        printf(" %d", part != NULL);
        if (part && k != 9) {
            Rect frame = (**(PicHandle)part).picFrame;
            printf(" %d by %d", (short)EndianS16_BtoN(frame.right) - (short)EndianS16_BtoN(frame.left), (short)EndianS16_BtoN(frame.bottom) - (short)EndianS16_BtoN(frame.top));
        }
        printf("\n");
    }
    DisposeMovieController(mc);
    DisposeMovie(m);
    return 0;
}
