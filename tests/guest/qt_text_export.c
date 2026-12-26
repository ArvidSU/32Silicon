// sdk: 10.6
// The text exporter: a text track written as plain text, and with descriptors and times as its settings ask.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static void show(const char *what, ComponentResult err, Handle h)
{
    printf("%s: %ld, %ld bytes\n", what, (long)err, (long)GetHandleSize(h));
    int start = 1;
    for (long k = 0; k < GetHandleSize(h); ++k) {
        UInt8 c = (UInt8)(*h)[k];
        if (start) printf("  |");
        start = c == '\r' || c == '\n';
        if (c == '\r') printf("\\r\n");
        else if (c == '\n') printf("\\n\n");
        else if (c < 32 || c > 126) printf("<%02x>", c);
        else putchar(c);
    }
    if (!start) printf("\n");
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    Handle bytes = NewHandle(0), ref;
    PtrToHand(&bytes, &ref, sizeof bytes);
    Movie m = NewMovie(newMovieActive);
    Track t = NewMovieTrack(m, 160 << 16, 40 << 16, 0);
    Media media = NewTrackMedia(t, TextMediaType, 600, ref, HandleDataHandlerSubType);
    MediaHandler mh = GetMediaHandler(media);
    static const char *lines[] = {"First line", "second\rof two", ""};
    static const TimeValue lengths[] = {600, 900, 300};
    Rect box = {0, 0, 40, 160};
    BeginMediaEdits(media);
    for (int k = 0; k < 3; ++k) {
        TimeValue at;
        TextMediaAddTextSample(mh, (Ptr)lines[k], strlen(lines[k]), kFontIDGeneva, 12, 0, NULL, NULL, teJustCenter, &box, 0, 0, 0, 0, NULL, lengths[k], &at);
    }
    EndMediaEdits(media);
    InsertMediaIntoTrack(t, 0, 0, 1800, fixed1);
    TextExportComponent te = OpenDefaultComponent(MovieExportType, 'TEXT');
    printf("exporter %d\n", te != NULL);
    if (!te) return 0;
    OSType type = 0;
    printf("file type %ld", (long)MovieExportGetFileNameExtension(te, &type));
    printf(" '%.4s'\n", (char *)&(OSType){EndianU32_NtoB(type)});
    Boolean valid = 9;
    printf("valid %ld", (long)MovieExportValidate(te, m, NULL, &valid));
    printf(" %d\n", valid);
    long value = -1;
    printf("settings %ld", (long)TextExportGetSettings(te, &value));
    printf(" %ld", value);
    printf(" fraction %ld", (long)TextExportGetTimeFraction(te, &value));
    printf(" %ld\n", value);
    TextDisplayData shown;
    memset(&shown, 0, sizeof shown);
    printf("display data %ld", (long)TextExportGetDisplayData(te, &shown));
    printf(" %ld\n", shown.displayFlags);
    Handle out = NewHandle(0);
    ComponentResult err = MovieExportToHandle(te, out, m, NULL, 0, 1800);
    show("plain", err, out);
    static const long settings[] = {kMovieExportAbsoluteTime, kMovieExportRelativeTime};
    for (int k = 0; k < 2; ++k) {
        printf("set %ld", (long)TextExportSetSettings(te, settings[k]));
        TextExportGetSettings(te, &value);
        printf(" %ld", value);
        printf(" fraction %ld", (long)TextExportSetTimeFraction(te, 100));
        TextExportGetTimeFraction(te, &value);
        printf(" %ld\n", value);
        SetHandleSize(out, 0);
        err = MovieExportToHandle(te, out, m, NULL, 0, 1800);
        show(k ? "relative" : "absolute", err, out);
    }
    SetHandleSize(out, 0);
    err = MovieExportToHandle(te, out, m, NULL, 600, 600);
    show("part", err, out);
    CloseComponent(te);
    DisposeMovie(m);
    return 0;
}
