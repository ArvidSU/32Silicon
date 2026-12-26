// sdk: 10.6
// A text track: samples from memory and from TextEdit, its properties through the media handler, what it draws and
// where, colours, and keyed text over a picture.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static GWorldPtr gw;

static Handle memory(void)
{
    Handle bytes = NewHandle(0), ref = NULL;
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

static void counts(const char *what, const Rect *r, const RGBColor *ground)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    int same = 0, other = 0, left = 9999, right = -1, top = 9999, bottom = -1;
    for (int v = r->top; v < r->bottom; ++v)
        for (int h = r->left; h < r->right; ++h) {
            const UInt8 *p = (UInt8 *)GetPixBaseAddr(pm) + v * GetPixRowBytes(pm) + 4 * h;
            if (p[1] == ground->red >> 8 && p[2] == ground->green >> 8 && p[3] == ground->blue >> 8) {
                ++same;
                continue;
            }
            ++other;
            left = h < left ? h : left;
            right = h > right ? h : right;
            top = v < top ? v : top;
            bottom = v > bottom ? v : bottom;
        }
    printf("%s: ground %s ink %s", what, same > other ? "most" : same ? "some" : "none", other ? "some" : "none");
    if (other) printf(" %s %s", left < r->left + 20 ? "left" : right > r->right - 20 ? "right" : "middle", bottom < r->top + 30 ? "top" : "lower");
    printf("\n");
    fprintf(stderr, "%s same %d other %d l %d r %d t %d b %d\n", what, same, other, left, right, top, bottom);
}

static void draw(Movie movie, TimeValue at)
{
    Rect all = {0, 0, 120, 200};
    EraseRect(&all);
    SetMovieTimeValue(movie, at);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    Rect all = {0, 0, 120, 200}, whole = {0, 0, 60, 200};
    NewGWorld(&gw, 32, &all, NULL, NULL, 0);
    SetGWorld(gw, NULL);
    LockPixels(GetGWorldPixMap(gw));
    static const RGBColor blue = {0, 0, 0xffff}, yellow = {0xffff, 0xffff, 0}, white = {0xffff, 0xffff, 0xffff}, black = {0, 0, 0};
    Movie movie = NewMovie(newMovieActive);
    Track track = NewMovieTrack(movie, 200 << 16, 60 << 16, kNoVolume);
    Media media = NewTrackMedia(track, TextMediaType, 600, memory(), HandleDataHandlerSubType);
    MediaHandler mh = GetMediaHandler(media);
    BeginMediaEdits(media);
    RGBColor fore = yellow, back = blue;
    TimeValue at = -1;
    short font;
    GetFNum("\006Geneva", &font);
    printf("add %ld", (long)TextMediaAddTextSample(mh, (Ptr) "Hello there", 11, font, 12, bold, &fore, &back, teJustLeft, &whole, 0, 0, 0, 0, NULL, 300, &at));
    printf(" at %ld\n", (long)at);
    printf("add centred %ld", (long)TextMediaAddTextSample(mh, (Ptr) "Hi", 2, font, 12, normal, &fore, &back, teJustCenter, &whole, 0, 0, 0, 0, NULL, 300, &at));
    printf(" at %ld\n", (long)at);
    TextFont(font);
    TextSize(18);
    TEHandle te = TENew(&whole, &whole);
    TESetText("From TextEdit", 13, te);
    printf("add from TextEdit %ld", (long)TextMediaAddTESample(mh, te, &back, teJustRight, &whole, dfAntiAlias, 0, 0, 4, NULL, 300, &at));
    printf(" at %ld\n", (long)at);
    printf("add keyed %ld\n", (long)TextMediaAddTextSample(mh, (Ptr) "Keyed", 5, font, 12, normal, &fore, &back, teJustLeft, &whole, dfKeyedText, 0, 0, 0, NULL, 300, &at));
    Rect inner = {10, 20, 40, 120};
    printf("add in a box %ld\n", (long)TextMediaAddTextSample(mh, (Ptr) "Box", 3, font, 12, normal, &fore, &back, teJustLeft, &inner, 0, 0, 0, 0, NULL, 300, &at));
    printf("add hidden %ld\n", (long)TextMediaAddTextSample(mh, (Ptr) "Hidden", 6, font, 12, normal, &fore, &back, teJustLeft, &whole, dfDontDisplay, 0, 0, 0, NULL, 300, &at));
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, GetMediaDuration(media), fixed1);
    SetMovieGWorld(movie, gw, NULL);
    Rect box;
    GetMovieBox(movie, &box);
    printf("box %d %d %d %d\n", box.left, box.top, box.right, box.bottom);
    draw(movie, 0);
    counts("left", &whole, &blue);
    Rect below = {60, 0, 120, 200};
    counts("below", &below, &white);
    draw(movie, 300);
    counts("centred", &whole, &blue);
    draw(movie, 600);
    counts("from TextEdit", &whole, &blue);
    draw(movie, 900);
    counts("keyed", &whole, &blue);
    counts("keyed over", &whole, &white);
    draw(movie, 1200);
    counts("in a box", &inner, &blue);
    Rect beside = {0, 130, 60, 200};
    counts("beside the box", &beside, &white);
    counts("beside the box", &beside, &blue);
    draw(movie, 1500);
    counts("hidden", &whole, &blue);
    draw(movie, 0);
    for (int k = 1; k <= 2; ++k) {
        TextDescriptionHandle desc = (TextDescriptionHandle)NewHandle(0);
        GetMediaSampleDescription(media, k, (SampleDescriptionHandle)desc);
        printf("description %d: flags %lx just %ld face %d size %d back %x fore %x %x\n", k, (**desc).displayFlags, (**desc).textJustification, (**desc).defaultStyle.scrpFace,
               (**desc).defaultStyle.scrpSize, (**desc).bgColor.blue, (**desc).defaultStyle.scrpColor.red, (**desc).defaultStyle.scrpColor.blue);
        DisposeHandle((Handle)desc);
    }
    printf("text property");
    Handle text = NewHandle(0);
    printf(" %ld", (long)TextMediaGetTextProperty(mh, 0, kTextTextHandle, text, sizeof text));
    printf(" \"%.*s\"", (int)GetHandleSize(text), *text);
    Handle made = NULL;
    printf(" %ld", (long)TextMediaGetTextProperty(mh, 0, kTextTextHandle, &made, 0));
    printf(" \"%.*s\"\n", made ? (int)GetHandleSize(made) : 0, made ? *made : "");
    long value = -1;
    RGBColor color = black;
    printf("size %ld", (long)TextMediaGetTextProperty(mh, 0, kTextSize, &value, sizeof value));
    printf(" %ld\n", value);
    printf("back %ld", (long)TextMediaGetTextProperty(mh, 0, kTextBackColor, &color, sizeof color));
    printf(" %x %x %x\n", color.red, color.green, color.blue);
    value = 24;
    printf("set size %ld", (long)TextMediaSetTextProperty(mh, 0, kTextSize, &value, sizeof value));
    value = -1;
    printf(" %ld", (long)TextMediaGetTextProperty(mh, 0, kTextSize, &value, sizeof value));
    printf(" %ld\n", value);
    color = white;
    printf("set back %ld", (long)TextMediaSetTextProperty(mh, 0, kTextBackColor, &color, sizeof color));
    draw(movie, 0);
    printf("\n");
    counts("on white", &whole, &white);
    printf("sample data %ld\n", (long)TextMediaSetTextSampleData(mh, NULL, 0));
    TEDispose(te);
    DisposeMovie(movie);

    return 0;
}
