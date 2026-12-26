// sdk: 10.6
// The standard compression component without its dialog: settings, images, pictures and sequences; sprite worlds with a
// clip, a matrix and a transfer mode; clocks, listeners and levels of a movie.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static const char *code(OSType t)
{
    static char text[4][5];
    static int n;
    char *out = text[n++ & 3];
    for (int k = 0; k < 4; ++k) {
        char c = (char)(t >> (24 - 8 * k));
        out[k] = c >= 32 && c < 127 ? c : '.';
    }
    return out;
}

static GWorldPtr world(int w, int h, UInt32 color)
{
    GWorldPtr gw = NULL;
    Rect r = {0, 0, h, w};
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    PixMapHandle pm = GetGWorldPixMap(gw);
    LockPixels(pm);
    for (int y = 0; y < h; ++y) {
        UInt32 *row = (UInt32 *)(GetPixBaseAddr(pm) + y * GetPixRowBytes(pm));
        for (int x = 0; x < w; ++x) row[x] = CFSwapInt32HostToBig(color);
    }
    return gw;
}

static UInt32 pixel(GWorldPtr gw, int x, int y)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    return CFSwapInt32BigToHost(((UInt32 *)(GetPixBaseAddr(pm) + y * GetPixRowBytes(pm)))[x]) & 0xffffff;
}

static ComponentInstance standard(void)
{
    ComponentInstance ci = NULL;
    OpenADefaultComponent(StandardCompressionType, StandardCompressionSubType, &ci);
    return ci;
}

static void show(const char *what, ComponentInstance ci)
{
    SCSpatialSettings s = {0};
    SCTemporalSettings t = {0};
    SCDataRateSettings d = {0};
    long e1 = SCGetInfo(ci, scSpatialSettingsType, &s), e2 = SCGetInfo(ci, scTemporalSettingsType, &t);
    SCGetInfo(ci, scDataRateSettingsType, &d);
    printf("%s %ld %s depth %d quality %lx temporal %ld %lx %lx %ld rate %ld\n", what, e1, code(s.codecType), s.depth, s.spatialQuality, e2,
           t.temporalQuality, t.frameRate, t.keyFrameRate, d.dataRate);
}

static void settings(void)
{
    ComponentInstance ci = standard();
    GWorldPtr gw = world(64, 48, 0xff3060c0);
    PixMapHandle pm = GetGWorldPixMap(gw);
    long err = SCDefaultPixMapSettings(ci, pm, false);
    printf("still %ld\n", err);
    SCSpatialSettings first;
    SCGetInfo(ci, scSpatialSettingsType, &first);
    printf("  %s depth %d quality %lx\n", code(first.codecType), first.depth, first.spatialQuality);
    err = SCDefaultPixMapSettings(ci, pm, true);
    printf("motion %ld\n", err);
    show("motion", ci);
    long flags = -1;
    err = SCGetCompressFlags(ci, &flags);
    long e2 = SCSetCompressFlags(ci, codecFlagUpdatePrevious);
    long now = -1;
    SCGetCompressFlags(ci, &now);
    printf("flags %ld %lx set %ld %lx\n", err, flags, e2, now);
    Rect r = {0, 0, 0, 0};
    err = SCGetBestDeviceRect(ci, &r);
    printf("device rect %ld %d\n", err, r.right > r.left && r.bottom > r.top);
    Rect test = {0, 0, 48, 64};
    printf("test image %ld", (long)SCSetTestImagePixMap(ci, pm, &test, scPreferScalingAndCropping));
    printf(" none %ld\n", (long)SCSetTestImagePixMap(ci, NULL, NULL, 0));

    SCSpatialSettings s = {kJPEGCodecType, NULL, 24, codecHighQuality};
    err = SCSetInfo(ci, scSpatialSettingsType, &s);
    ImageDescriptionHandle desc = NULL;
    Handle data = NULL;
    e2 = SCCompressImage(ci, pm, NULL, &desc, &data);
    printf("compress %ld %ld", err, e2);
    if (!e2) {
        printf(" %s %dx%d depth %d data %d size %d", code((*desc)->cType), (*desc)->width, (*desc)->height, (*desc)->depth,
               GetHandleSize(data) > 100, (*desc)->dataSize == GetHandleSize(data));
    }
    Rect part = {8, 8, 24, 40};
    desc = NULL;
    data = NULL;
    err = SCCompressImage(ci, pm, &part, &desc, &data);
    printf(" part %ld %dx%d\n", err, desc ? (*desc)->width : 0, desc ? (*desc)->height : 0);

    s.codecType = kAnimationCodecType;
    s.depth = 32;
    s.spatialQuality = codecLosslessQuality;
    SCSetInfo(ci, scSpatialSettingsType, &s);
    SCTemporalSettings t = {codecLosslessQuality, 15 << 16, 3};
    err = SCSetInfo(ci, scTemporalSettingsType, &t);
    desc = NULL;
    data = NULL;
    e2 = SCCompressSequenceBegin(ci, pm, NULL, &desc);
    printf("sequence %ld %ld %s", err, e2, desc ? code((*desc)->cType) : "none");
    for (int k = 0; k < 5; ++k) {
        long size = -1;
        short not_sync = -1;
        ((UInt32 *)GetPixBaseAddr(pm))[k] = 0;
        err = SCCompressSequenceFrame(ci, pm, NULL, &data, &size, &not_sync);
        printf(" %ld:%s:%d", err, size > 100 ? "big" : size > 0 ? "small" : "none", (UInt16)not_sync);
    }
    printf(" end %ld\n", (long)SCCompressSequenceEnd(ci));

    Rect big = {0, 0, 20, 30};
    GWorldPtr made = NULL;
    err = SCNewGWorld(ci, &made, &big, 0);
    printf("world %ld", err);
    if (made) {
        Rect b;
        GetPixBounds(GetGWorldPixMap(made), &b);
        printf(" %dx%d depth %d", b.right, b.bottom, GetPixDepth(GetGWorldPixMap(made)));
        DisposeGWorld(made);
    }
    OpenCPicParams open = {{0, 0, 48, 64}, 72 << 16, 72 << 16, -2, 0, 0};
    SetGWorld(gw, NULL);
    PicHandle from = OpenCPicture(&open), to = (PicHandle)NewHandle(0);
    PaintRect(&test);
    ClosePicture();
    err = SCDefaultPictHandleSettings(ci, from, false);
    e2 = SCCompressPicture(ci, from, to);
    printf(" picture %ld %ld %d\n", err, e2, GetHandleSize((Handle)to) > 20);
    SCSetInfo(ci, scSpatialSettingsType, &s);
    SCSetInfo(ci, scTemporalSettingsType, &t);
    Handle state = NULL;
    err = SCGetInfo(ci, scSettingsStateType, &state);
    ComponentInstance other = standard();
    e2 = SCSetInfo(other, scSettingsStateType, &state);
    printf("state %ld %ld\n", err, e2);
    show("copied", other);
    QTAtomContainer atoms = NULL;
    err = SCGetSettingsAsAtomContainer(ci, &atoms);
    ComponentInstance third = standard();
    e2 = SCSetSettingsFromAtomContainer(third, atoms);
    printf("atoms %ld %ld\n", err, e2);
    show("from atoms", third);
    Handle text = NULL;
    err = SCGetSettingsAsText(ci, &text);
    printf("text %ld %d\n", err, text && GetHandleSize(text) > 10);
    CloseComponent(ci);
    CloseComponent(other);
    CloseComponent(third);
    DisposeGWorld(gw);
}

static void grid(const char *what, GWorldPtr gw)
{
    printf("%s:", what);
    for (int y = 4; y < 40; y += 8) {
        printf(" ");
        for (int x = 4; x < 48; x += 8) {
            UInt32 p = pixel(gw, x, y);
            printf("%c", p == 0 ? '.' : p == 0xff0000 ? 'R' : p == 0x0000ff ? 'B' : p == 0xffffff ? 'W' : p == 0xff00ff ? 'M' : p == 0x800080 ? 'h' : '?');
        }
    }
    printf("\n");
}

static void sprites(void)
{
    GWorldPtr dest = world(48, 40, 0xff0000ff), layer = world(48, 40, 0xff0000ff), image = world(16, 16, 0xffff0000);
    SpriteWorld w = NULL;
    long err = NewSpriteWorld(&w, dest, layer, NULL, NULL);
    ImageDescriptionHandle desc = NULL;
    MakeImageDescriptionForPixMap(GetGWorldPixMap(image), &desc);
    MatrixRecord m;
    SetIdentityMatrix(&m);
    Sprite s = NULL;
    long e2 = NewSprite(&s, w, desc, GetPixBaseAddr(GetGWorldPixMap(image)), &m, true, 0);
    printf("world %ld sprite %ld\n", err, e2);
    long out = 0;
    err = SpriteWorldIdle(w, 0, &out);
    printf("idle %ld flags %ld\n", err, out);
    grid("plain", dest);
    RgnHandle clip = NewRgn();
    SetRectRgn(clip, 0, 0, 8, 40);
    printf("clip %d", SetSpriteWorldClip(w, clip));
    InvalidateSpriteWorld(w, NULL);
    SpriteWorldIdle(w, 0, &out);
    printf(" idle %ld\n", out);
    grid("clipped", dest);
    printf("no clip %d matrix", SetSpriteWorldClip(w, NULL));
    TranslateMatrix(&m, 16 << 16, 16 << 16);
    printf(" %d", SetSpriteWorldMatrix(w, &m));
    InvalidateSpriteWorld(w, NULL);
    SpriteWorldIdle(w, 0, &out);
    printf(" idle %ld\n", out);
    grid("moved", dest);
    SetIdentityMatrix(&m);
    SetSpriteWorldMatrix(w, &m);
    RGBColor gray = {0x8000, 0x8000, 0x8000};
    printf("mode %d\n", SetSpriteWorldGraphicsMode(w, srcCopy, &gray));
    printf("flags %d", SetSpriteWorldFlags(w, kSpriteWorldDontAutoInvalidate, kSpriteWorldDontAutoInvalidate));
    InvalidateSpriteWorld(w, NULL);
    SpriteWorldIdle(w, 0, &out);
    Boolean visible = false;
    SetSpriteProperty(s, kSpritePropertyVisible, (void *)(long)visible);
    out = 0;
    SpriteWorldIdle(w, 0, &out);
    printf(" idle after hiding %ld", out);
    InvalidateSprite(s);
    SpriteWorldIdle(w, 0, &out);
    printf(" invalidated %ld\n", out);
    grid("hidden", dest);
    DisposeSprite(s);
    DisposeSpriteWorld(w);
    DisposeRgn(clip);
    DisposeGWorld(dest);
    DisposeGWorld(layer);
    DisposeGWorld(image);
}

static int heard;

static pascal void track_heard(Track t, QTPropertyClass c, QTPropertyID id, void *data)
{
    ++heard;
}

static void movie(void)
{
    Movie m = NewMovie(newMovieActive);
    Track t = NewMovieTrack(m, 0, 0, kFullVolume);
    NewTrackMedia(t, SoundMediaType, 22050, NULL, 0);
    ComponentDescription d = {clockComponentType, systemMicrosecondClock, 0, 0, 0};
    Component clock = FindNextComponent(NULL, &d);
    TimeBase tb = GetMovieTimeBase(m), other = NewTimeBase();
    SetMovieMasterClock(m, clock, NULL);
    printf("master clock %d %d", GetMoviesError(), GetTimeBaseMasterClock(tb) != NULL);
    SetMovieMasterTimeBase(m, other, NULL);
    printf(" time base %d %d\n", GetMoviesError(), GetTimeBaseMasterTimeBase(tb) == other);
    SetMovieVideoOutput(m, NULL);
    printf("video output %d\n", GetMoviesError());
    long err = QTAddTrackPropertyListener(t, kQTPropertyClass_Audio, kQTAudioPropertyID_Gain, NewQTTrackPropertyListenerUPP(track_heard), NULL);
    printf("track listener %ld", err);
    err = QTRemoveTrackPropertyListener(t, kQTPropertyClass_Audio, kQTAudioPropertyID_Gain, NewQTTrackPropertyListenerUPP(track_heard), NULL);
    printf(" remove %ld\n", err);
    IdleManager im = QTIdleManagerOpen();
    TimeRecord when = {{1, 0}, 600, NULL};
    printf("idle manager %d\n", QTIdleManagerSetNextIdleTime(im, &when));
    DisposeMovie(m);
    DisposeTimeBase(other);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    settings();
    sprites();
    movie();
    return 0;
}
