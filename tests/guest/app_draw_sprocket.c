// sdk: 10.6
// framework: Carbon
// framework: DrawSprocket
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <DrawSprocket/DrawSprocket.h>
#include <stdio.h>
#include <string.h>

static DSpContextAttributes wish(int width, int height, int depth)
{
    DSpContextAttributes a;
    memset(&a, 0, sizeof(a));
    a.displayWidth = width, a.displayHeight = height;
    a.displayBestDepth = a.backBufferBestDepth = a.displayDepthMask = a.backBufferDepthMask = depth;
    a.colorNeeds = kDSpColorNeeds_Require;
    a.pageCount = 2;
    return a;
}

static void show(const char *name, OSStatus e, DSpContextReference c)
{
    DSpContextAttributes a;
    printf("%s: %d", name, (int)e);
    if (e == noErr && DSpContext_GetAttributes(c, &a) == noErr)
        printf(" %x Hz needs %d options %d masks %x %x depths %d %d pages %d", (int)a.frequency, (int)a.colorNeeds, (int)a.contextOptions,
               (int)a.backBufferDepthMask, (int)a.displayDepthMask, (int)a.backBufferBestDepth, (int)a.displayBestDepth, (int)a.pageCount);
    printf("\n");
}

static void buffer(const char *name, OSStatus e, CGrafPtr port)
{
    Rect r;
    printf("%s: %d", name, (int)e);
    if (e == noErr && port) {
        GetPortBounds(port, &r);
        printf(" %d %d %d %d depth %d", r.left, r.top, r.right, r.bottom, GetPixDepth(GetPortPixMap(port)));
    }
    printf("\n");
}

static unsigned pixel(CGrafPtr port, int x, int y)
{
    PixMapHandle m = GetPortPixMap(port);
    char *at = GetPixBaseAddr(m) + y * GetPixRowBytes(m);
    return GetPixDepth(m) == 32 ? ((unsigned *)(void *)at)[x] & 0xffffff : GetPixDepth(m) == 16 ? ((unsigned short *)(void *)at)[x]
                                                                                              : ((unsigned char *)at)[x];
}

static void picture(DSpContextReference c, int depth)
{
    CGrafPtr back = NULL, front = NULL, before;
    GDHandle device;
    DSpContextState state = 9;
    Boolean busy = 7;
    printf("active %d", (int)DSpContext_SetState(c, kDSpContextState_Active));
    DSpContext_GetState(c, &state);
    printf(" state %d display %dx%d menu bar %d\n", (int)state, (int)CGDisplayPixelsWide(CGMainDisplayID()), (int)CGDisplayPixelsHigh(CGMainDisplayID()),
           IsMenuBarVisible());
    buffer("back", DSpContext_GetBackBuffer(c, kDSpBufferKind_Normal, &back), back);
    OSStatus e = DSpContext_GetFrontBuffer(c, &front);
    Rect r;
    GetPortBounds(front, &r);
    printf("front: %d %d %d %d %d\n", (int)e, r.left, r.top, r.right, r.bottom);
    GetGWorld(&before, &device);
    SetGWorld(back, NULL);
    RGBColor red = {0xffff, 0, 0};
    RGBForeColor(&red);
    SetRect(&r, 0, 0, 640, 480);
    PaintRect(&r);
    if (depth == 8) memset(GetPixBaseAddr(GetPortPixMap(back)) + 5 * GetPixRowBytes(GetPortPixMap(back)), 40, 640);
    SetGWorld(before, device);
    printf("swap %d", (int)DSpContext_SwapBuffers(c, NULL, NULL));
    DSpContext_IsBusy(c, &busy);
    printf(" busy %d back %x front %06x\n", busy, pixel(back, 100, 100), pixel(front, 100, 100));
    DSpContextReference other = NULL;
    printf("current %d %d\n", (int)DSpGetCurrentContext((DisplayIDType)CGMainDisplayID(), &other), other == c);
    Point p = {3, 4};
    DSpContext_LocalToGlobal(c, &p);
    printf("global %d %d", p.h, p.v);
    DSpContext_GlobalToLocal(c, &p);
    printf(" local %d %d\n", p.h, p.v);
    ColorSpec colors[256];
    e = DSpContext_GetCLUTEntries(c, colors, 0, 255);
    printf("colors %d", (int)e);
    if (e == noErr) printf(" %d %04x %04x", colors[40].value, colors[0].rgb.red, colors[255].rgb.red);
    colors[0].rgb.red = 0, colors[0].rgb.green = 0xffff, colors[0].rgb.blue = 0x8080;
    printf("\nset one color %d", (int)DSpContext_SetCLUTEntries(c, colors, 40, 40));
    printf(" the screen follows: %06x\n", pixel(front, 100, 5) == 0x00ff80);
    DSpContext_FadeGamma(c, 50, NULL);
    EventRecord event = {osEvt, suspendResumeMessage << 24};
    busy = 7;
    e = DSpProcessEvent(&event, &busy);
    DSpContext_GetState(c, &state);
    printf("the program is left: %d %d state %d menu bar %d\n", (int)e, busy, (int)state, IsMenuBarVisible());
    event.message |= resumeFlag;
    e = DSpProcessEvent(&event, &busy);
    DSpContext_GetState(c, &state);
    printf("and used again: %d %d state %d menu bar %d\n", (int)e, busy, (int)state, IsMenuBarVisible());
}

int main(void)
{
    DisplayIDType display = (DisplayIDType)CGMainDisplayID();
    DSpContextReference c = NULL, d = NULL, none = NULL;
    int counts[33] = {0}, wide = (int)CGDisplayPixelsWide(CGMainDisplayID());
    NumVersion version = DSpGetVersion();
    printf("version %x startup %d\n", version.majorRev, (int)DSpStartup());
    OSStatus e = DSpGetFirstContext(display, &c);
    show("first", e, c);
    while (e == noErr) {
        DSpContextAttributes a;
        DSpContext_GetAttributes(c, &a);
        ++counts[a.displayBestDepth];
        e = DSpGetNextContext(c, &c);
    }
    printf("after the last %d, as many of 8, 16 and 32 bits: %d\n", (int)e, counts[8] > 0 && counts[8] == counts[16] && counts[16] == counts[32]);
    printf("no display %d\n", (int)DSpGetFirstContext(0, &d));

    int depths[] = {32, 16, 8, 1, 0};
    for (int k = 0; k < 5; ++k) {
        char name[40];
        DSpContextAttributes a = wish(0, 0, depths[k]);
        sprintf(name, "best of %d bits", depths[k]);
        show(name, DSpFindBestContext(&a, &c), c);
    }
    DSpContextAttributes a = wish(30000, 20000, 32);
    printf("too large %d\n", (int)DSpFindBestContext(&a, &c));
    a = wish(0, 0, 32);
    a.contextOptions = 0xff;
    printf("unknown options %d\n", (int)DSpFindBestContextOnDisplayID(&a, &c, display));

    a = wish(0, 0, 32);
    DSpFindBestContext(&a, &c);
    DisplayIDType id = 0;
    printf("display %d %d\n", (int)DSpContext_GetDisplayID(c, &id), id == display);
    printf("not reserved: state %d release %d\n", (int)DSpContext_SetState(c, kDSpContextState_Active), (int)DSpContext_Release(c));
    printf("no context: %d %d %d %d\n", (int)DSpContext_Reserve(none, &a), (int)DSpContext_Release(none), (int)DSpContext_SwapBuffers(none, NULL, NULL),
           (int)DSpContext_GetAttributes(none, &a));
    a = wish(30000, 20000, 32);
    printf("reserve too large %d", (int)DSpContext_Reserve(c, &a));
    a = wish(0, 0, 16);
    printf(" of another depth %d\n", (int)DSpContext_Reserve(c, &a));
    DSpContext_GetAttributes(c, &a);
    e = DSpContext_Reserve(c, &a);
    printf("reserve %d", (int)e);
    printf(" again %d\n", (int)DSpContext_Reserve(c, &a));
    DSpContextState state = 9;
    e = DSpContext_GetState(c, &state);
    printf("state %d %d unknown state %d\n", (int)e, (int)state, (int)DSpContext_SetState(c, 9));
    Boolean busy = 7;
    e = DSpContext_IsBusy(c, &busy);
    printf("busy %d %d swap %d\n", (int)e, busy, (int)DSpContext_SwapBuffers(c, NULL, NULL));
    Point p = {0, 0};
    e = DSpFindContextFromPoint(p, &d);
    printf("at 0, 0: %d %d", (int)e, d == c);
    p.h = p.v = 32000;
    e = DSpFindContextFromPoint(p, &d);
    printf(" far away: %d %d mouse %d\n", (int)e, d != NULL, (int)DSpGetMouse(&p));
    d = c;
    e = DSpGetCurrentContext(display, &d);
    printf("nothing is shown: %d %d\n", (int)e, d != NULL);
    RGBColor blue = {0, 0, 0xffff};
    printf("blanking %d fades %d %d %d debug %d\n", (int)DSpSetBlankingColor(&blue), (int)DSpContext_FadeGammaOut(NULL, NULL),
           (int)DSpContext_FadeGammaIn(c, &blue), (int)DSpContext_FadeGamma(c, 50, NULL), (int)DSpSetDebugMode(true));

    for (int k = 0; k < 3; ++k) {
        a = wish(640, 480, depths[k]);
        printf("640x480 of %d bits\n", depths[k]);
        if (DSpFindBestContext(&a, &d) != noErr) continue;
        if (d == c) printf("release %d\n", (int)DSpContext_Release(c));
        printf("reserve %d\n", (int)DSpContext_Reserve(d, &a));
        picture(d, depths[k]);
        printf("inactive %d\n", (int)DSpContext_SetState(d, kDSpContextState_Inactive));
        printf("release %d display back %d menu bar %d\n", (int)DSpContext_Release(d), CGDisplayPixelsWide(CGMainDisplayID()) == (unsigned)wide, IsMenuBarVisible());
    }
    return 0;
}
