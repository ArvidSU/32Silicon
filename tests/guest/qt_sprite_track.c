// sdk: 10.6
// A sprite track: key frame and override samples made with atoms, then asked through its media handler: counts, names,
// properties, hit testing, variables, new sprites and images, and what it draws.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static void add_long(QTAtomContainer c, QTAtom parent, OSType type, QTAtomID id, UInt32 v)
{
    v = EndianU32_NtoB(v);
    QTInsertChild(c, parent, type, id, 0, 4, &v, NULL);
}

static void add_short(QTAtomContainer c, QTAtom parent, OSType type, QTAtomID id, UInt16 v)
{
    v = EndianU16_NtoB(v);
    QTInsertChild(c, parent, type, id, 0, 2, &v, NULL);
}

static void add_name(QTAtomContainer c, QTAtom parent, const char *name)
{
    Str255 p;
    p[0] = strlen(name);
    memcpy(p + 1, name, p[0]);
    QTInsertChild(c, parent, kSpriteNameAtomType, 1, 1, p[0] + 1, p, NULL);
}

static void add_place(QTAtomContainer c, QTAtom sprite, int h, int v)
{
    MatrixRecord m;
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, h << 16, v << 16);
    for (int k = 0; k < 9; ++k) (&m.matrix[0][0])[k] = EndianS32_NtoB((&m.matrix[0][0])[k]);
    QTInsertChild(c, sprite, kSpritePropertyMatrix, 1, 1, sizeof m, &m, NULL);
}

static Handle image_of(int width, int height, const RGBColor *color)
{
    Rect r = {0, 0, height, width};
    GWorldPtr gw = NULL;
    NewGWorld(&gw, 32, &r, NULL, NULL, 0);
    CGrafPtr port;
    GDHandle gd;
    GetGWorld(&port, &gd);
    SetGWorld(gw, NULL);
    LockPixels(GetGWorldPixMap(gw));
    RGBForeColor(color);
    PaintRect(&r);
    long size = 0;
    GetMaxCompressionSize(GetGWorldPixMap(gw), &r, 32, codecLosslessQuality, kAnimationCodecType, anyCodec, &size);
    Handle data = NewHandle(size), out = NewHandle(0);
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(4);
    HLock(data);
    OSErr err = CompressImage(GetGWorldPixMap(gw), &r, codecLosslessQuality, kAnimationCodecType, desc, *data);
    if (err) printf("compress %d\n", err);
    size = (**desc).dataSize;
    ImageDescriptionHandle big = desc;
    HandToHand((Handle *)&big);
    SetGWorld(port, gd);

    /* The description goes in big-endian. */
    ImageDescription *d = *big;
    d->idSize = EndianS32_NtoB(d->idSize);
    d->cType = EndianU32_NtoB(d->cType);
    d->version = EndianS16_NtoB(d->version);
    d->revisionLevel = EndianS16_NtoB(d->revisionLevel);
    d->vendor = EndianS32_NtoB(d->vendor);
    d->temporalQuality = EndianU32_NtoB(d->temporalQuality);
    d->spatialQuality = EndianU32_NtoB(d->spatialQuality);
    d->width = EndianS16_NtoB(d->width);
    d->height = EndianS16_NtoB(d->height);
    d->hRes = EndianS32_NtoB(d->hRes);
    d->vRes = EndianS32_NtoB(d->vRes);
    d->dataSize = EndianS32_NtoB(d->dataSize);
    d->frameCount = EndianS16_NtoB(d->frameCount);
    d->depth = EndianS16_NtoB(d->depth);
    d->clutID = EndianS16_NtoB(d->clutID);
    HandAndHand((Handle)big, out);
    PtrAndHand(*data, out, size);
    DisposeHandle(data);
    DisposeGWorld(gw);
    return out;
}

static MediaHandler mh;

static void sprites(const char *when)
{
    short count = -1, images = -1;
    long sample = -1;
    printf("%s: %ld", when, (long)SpriteMediaCountSprites(mh, &count));
    printf(" %d sprites %ld", count, (long)SpriteMediaCountImages(mh, &images));
    printf(" %d images %ld", images, (long)SpriteMediaGetDisplayedSampleNumber(mh, &sample));
    printf(" sample %ld\n", sample);
}

static void properties(QTAtomID id)
{
    MatrixRecord m;
    memset(&m, 0, sizeof m);
    Boolean visible = 9;
    short layer = -1, image = -1;
    ModifierTrackGraphicsModeRecord mode;
    memset(&mode, 0xff, sizeof mode);
    long e1 = SpriteMediaGetSpriteProperty(mh, id, kSpritePropertyMatrix, &m), e2 = SpriteMediaGetSpriteProperty(mh, id, kSpritePropertyVisible, &visible),
         e3 = SpriteMediaGetSpriteProperty(mh, id, kSpritePropertyLayer, &layer), e4 = SpriteMediaGetSpriteProperty(mh, id, kSpritePropertyImageIndex, &image),
         e5 = SpriteMediaGetSpriteProperty(mh, id, kSpritePropertyGraphicsMode, &mode);
    printf("sprite %ld: %ld at %ld %ld, %ld visible %d, %ld layer %d, %ld image %d, %ld mode %ld\n", id, e1, m.matrix[2][0] >> 16, m.matrix[2][1] >> 16, e2,
           visible, e3, layer, e4, image, e5, mode.graphicsMode);
}

static void pixel(GWorldPtr gw, int h, int v)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    const UInt8 *p = (UInt8 *)GetPixBaseAddr(pm) + v * GetPixRowBytes(pm) + 4 * h;
    printf(" %d,%d %02x%02x%02x", h, v, p[1], p[2], p[3]);
}

static void drawn(Movie movie, GWorldPtr gw, const char *what)
{
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    printf("%s:", what);
    pixel(gw, 5, 5);
    pixel(gw, 15, 15);
    pixel(gw, 45, 45);
    pixel(gw, 70, 70);
    printf("\n");
}

static Handle memory(void)
{
    Handle bytes = NewHandle(0), ref = NULL;
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    Rect box = {0, 0, 100, 100};
    GWorldPtr gw = NULL;
    NewGWorld(&gw, 32, &box, NULL, NULL, 0);
    SetGWorld(gw, NULL);
    LockPixels(GetGWorldPixMap(gw));
    EraseRect(&box);
    static const RGBColor red = {0xffff, 0, 0}, blue = {0, 0, 0xffff};

    QTAtomContainer key = NULL, change = NULL;
    QTNewAtomContainer(&key);
    QTAtom shared, images, image, sprite;
    QTInsertChild(key, kParentAtomIsContainer, kSpriteSharedDataAtomType, 1, 1, 0, NULL, &shared);
    QTInsertChild(key, shared, kSpriteImagesContainerAtomType, 1, 1, 0, NULL, &images);
    static const char *const names[] = {"red", "blue"};
    for (int k = 0; k < 2; ++k) {
        Handle h = image_of(20, 20, k ? &blue : &red);
        QTInsertChild(key, images, kSpriteImageAtomType, k + 1, k + 1, 0, NULL, &image);
        HLock(h);
        QTInsertChild(key, image, kSpriteImageDataAtomType, 1, 1, GetHandleSize(h), *h, NULL);
        add_name(key, image, names[k]);
        DisposeHandle(h);
    }
    for (int k = 0; k < 2; ++k) {
        QTInsertChild(key, kParentAtomIsContainer, kSpriteAtomType, 10 * (k + 1), k + 1, 0, NULL, &sprite);
        add_name(key, sprite, k ? "second" : "first");
        add_place(key, sprite, k ? 40 : 10, k ? 40 : 10);
        add_short(key, sprite, kSpritePropertyVisible, 1, 1);
        add_short(key, sprite, kSpritePropertyLayer, 1, k ? 2 : -1);
        add_short(key, sprite, kSpritePropertyImageIndex, 1, k + 1);
    }
    QTNewAtomContainer(&change);
    QTInsertChild(change, kParentAtomIsContainer, kSpriteAtomType, 10, 1, 0, NULL, &sprite);
    add_place(change, sprite, 60, 60);
    add_short(change, sprite, kSpritePropertyImageIndex, 1, 2);

    Movie movie = NewMovie(newMovieActive);
    Track track = NewMovieTrack(movie, 100 << 16, 100 << 16, kNoVolume);
    Media media = NewTrackMedia(track, SpriteMediaType, 600, memory(), HandleDataHandlerSubType);
    printf("media %d %d\n", media != NULL, GetMoviesError());
    SampleDescriptionHandle desc = (SampleDescriptionHandle)NewHandleClear(sizeof(SampleDescription));
    (**desc).descSize = sizeof(SampleDescription);
    (**desc).dataFormat = SpriteMediaType;
    (**desc).dataRefIndex = 1;
    BeginMediaEdits(media);
    printf("add %d", AddMediaSample(media, key, 0, GetHandleSize(key), 300, desc, 1, 0, NULL));
    printf(" %d\n", AddMediaSample(media, change, 0, GetHandleSize(change), 300, desc, 1, mediaSampleNotSync, NULL));
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 600, fixed1);
    QTAtomContainer props = NULL;
    QTNewAtomContainer(&props);
    RGBColor back = {EndianU16_NtoB(0), EndianU16_NtoB(0xffff), EndianU16_NtoB(0)};
    QTInsertChild(props, 0, kSpriteTrackPropertyBackgroundColor, 1, 1, sizeof back, &back, NULL);
    add_long(props, 0, kSpriteTrackPropertyQTIdleEventsFrequency, 1, (UInt32)kNoQTIdleEvents);
    printf("properties %d\n", SetMediaPropertyAtom(media, props));
    mh = GetMediaHandler(media);
    SetMovieGWorld(movie, gw, NULL);
    SetMovieBox(movie, &box);
    sprites("before a time is set");
    SetMovieTimeValue(movie, 0);
    MoviesTask(movie, 0);
    sprites("first sample");
    drawn(movie, gw, "drawn");
    for (int k = 1; k <= 2; ++k) {
        QTAtomID id = -1;
        printf("index %d: %ld", k, (long)SpriteMediaSpriteIndexToID(mh, k, &id));
        short index = -1;
        printf(" id %ld, %ld", id, (long)SpriteMediaSpriteIDToIndex(mh, id, &index));
        Str255 name = "";
        printf(" index %d, %ld", index, (long)SpriteMediaGetSpriteName(mh, id, name));
        printf(" \"%.*s\"\n", name[0], name + 1);
        properties(id);
    }
    QTAtomID none = -1;
    printf("no such index %ld", (long)SpriteMediaSpriteIndexToID(mh, 9, &none));
    printf(" id %ld\n", (long)SpriteMediaGetSpriteProperty(mh, 99, kSpritePropertyVisible, &none));
    for (int k = 1; k <= 2; ++k) {
        QTAtomID id = -1;
        short index = -1;
        Str255 name = "";
        printf("image %d: %ld", k, (long)SpriteMediaImageIndexToID(mh, k, &id));
        printf(" id %ld, %ld", id, (long)SpriteMediaImageIDToIndex(mh, id, &index));
        printf(" index %d, %ld", index, (long)SpriteMediaGetImageName(mh, k, name));
        printf(" \"%.*s\"", name[0], name + 1);
        ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandle(0);
        printf(" %ld", (long)SpriteMediaGetIndImageDescription(mh, k, d));
        if (GetHandleSize((Handle)d) >= 86) printf(" %.4s %dx%d", (char *)&(UInt32){EndianU32_NtoB((**d).cType)}, (**d).width, (**d).height);
        FixedPoint at = {-1, -1};
        printf(" registration %ld", (long)SpriteMediaGetIndImageProperty(mh, k, kSpriteImagePropertyRegistrationPoint, &at));
        printf(" %ld %ld\n", at.x, at.y);
        DisposeHandle((Handle)d);
    }
    static const Point spots[] = {{15, 15}, {45, 45}, {5, 5}};
    for (int k = 0; k < 3; ++k) {
        QTAtomID id = -1;
        short index = -1;
        Boolean hit = 9;
        printf("hit %d,%d: %ld", spots[k].h, spots[k].v, (long)SpriteMediaHitTestAllSprites(mh, spriteHitTestBounds, spots[k], &id));
        printf(" id %ld, %ld", id, (long)SpriteMediaHitTestSprites(mh, spriteHitTestImage, spots[k], &index));
        printf(" index %d, %ld", index, (long)SpriteMediaHitTestOneSprite(mh, 10, spriteHitTestBounds, spots[k], &hit));
        printf(" first %d\n", hit);
    }
    MatrixRecord m;
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, 0, 0);
    printf("move %ld", (long)SpriteMediaSetSpriteProperty(mh, 10, kSpritePropertyMatrix, &m));
    printf(" hide %ld\n", (long)SpriteMediaSetSpriteProperty(mh, 20, kSpritePropertyVisible, (void *)0));
    properties(10);
    properties(20);
    drawn(movie, gw, "moved and hidden");
    printf("by index %ld", (long)SpriteMediaSetProperty(mh, 20, kSpritePropertyVisible, (void *)1));
    Boolean visible = 9;
    printf(" %ld", (long)SpriteMediaGetProperty(mh, 20, kSpritePropertyVisible, &visible));
    printf(" %d\n", visible);
    SetMovieTimeValue(movie, 300);
    MoviesTask(movie, 0);
    sprites("second sample");
    properties(10);
    properties(20);
    drawn(movie, gw, "second drawn");
    SetMovieTimeValue(movie, 0);
    MoviesTask(movie, 0);
    sprites("back at the first");
    properties(10);

    float value = -1;
    printf("variable at first %ld", (long)SpriteMediaGetActionVariable(mh, 5, &value));
    printf(" %.2f\n", value);
    value = 2.5f;
    printf("set variable %ld", (long)SpriteMediaSetActionVariable(mh, 5, &value));
    value = -1;
    printf(" %ld", (long)SpriteMediaGetActionVariable(mh, 5, &value));
    printf(" %.2f\n", value);
    Handle text = NULL;
    printf("as string %ld", (long)SpriteMediaGetActionVariableAsString(mh, 5, &text));
    printf(" \"%.*s\"\n", text ? (int)GetHandleSize(text) : 0, text ? *text : "");
    printf("set string %ld", (long)SpriteMediaSetActionVariableToString(mh, 6, (Ptr) "12 apples"));
    text = NULL;
    printf(" %ld", (long)SpriteMediaGetActionVariableAsString(mh, 6, &text));
    printf(" \"%.*s\"", text ? (int)GetHandleSize(text) : 0, text ? *text : "");
    value = -1;
    printf(" %ld", (long)SpriteMediaGetActionVariable(mh, 6, &value));
    printf(" %.2f\n", value);

    struct QTRuntimeSpriteDescStruct made;
    memset(&made, 0, sizeof made);
    made.spriteID = 30;
    made.imageIndex = 1;
    SetIdentityMatrix(&made.matrix);
    TranslateMatrix(&made.matrix, 65 << 16, 65 << 16);
    made.visible = 1;
    made.graphicsMode.graphicsMode = srcCopy;
    printf("new sprite %ld", (long)SpriteMediaNewSprite(mh, &made));
    printf(" again %ld\n", (long)SpriteMediaNewSprite(mh, &made));
    sprites("with a new one");
    properties(30);
    drawn(movie, gw, "with a new one");
    printf("dispose %ld", (long)SpriteMediaDisposeSprite(mh, 30));
    printf(" again %ld\n", (long)SpriteMediaDisposeSprite(mh, 30));
    sprites("without it");
    m.matrix[0][0] = m.matrix[1][1] = 2 << 16;
    printf("twice as large %ld", (long)SpriteMediaSetSpriteProperty(mh, 10, kSpritePropertyMatrix, &m));
    printf(" image %ld", (long)SpriteMediaSetSpriteProperty(mh, 10, kSpritePropertyImageIndex, (void *)2));
    printf(" no such image %ld", (long)SpriteMediaSetSpriteProperty(mh, 10, kSpritePropertyImageIndex, (void *)7));
    printf(" layer %ld\n", (long)SpriteMediaSetSpriteProperty(mh, 20, kSpritePropertyLayer, (void *)-5));
    properties(10);
    properties(20);
    MoviesTask(movie, 0);
    drawn(movie, gw, "larger");
    QTAtomContainer nothing = NULL;
    QTNewAtomContainer(&nothing);
    SetMediaPropertyAtom(media, nothing);
    EraseRect(&box);
    drawn(movie, gw, "without a background");
    SetIdentityMatrix(&m);
    m.matrix[0][0] = m.matrix[1][1] = 1 << 15;
    SetTrackMatrix(track, &m);
    EraseRect(&box);
    drawn(movie, gw, "smaller track");
    DisposeMovie(movie);
    return 0;
}
