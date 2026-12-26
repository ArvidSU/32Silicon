// sdk: 10.6
// TextEdit's line and word hooks, a shared style record, and the parts of MLTE that a window with text uses.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int recalcs, finds, last_caller, scrolls, vertical, horizontal;
static SRefCon last_refcon;
static TEHandle expected;

static void recalc(TEPtr te, unsigned short change, unsigned short *line, unsigned short *first, unsigned short *last)
{
    if (!recalcs) printf("recalculate %d\n", change >= 0 && first && last && line);
    recalcs += te == *expected;
}

static void find_word(unsigned short at, short caller, TEPtr te, TEHandle h, unsigned short *start, unsigned short *end)
{
    finds += te == *h;
    last_caller = caller;
    const char *text = *(*h)->hText;
    unsigned short a = at, b = at;
    while (a && text[a - 1] != '-') --a;
    while (b < (*h)->teLength && text[b] != '-') ++b;
    *start = a;
    *end = b;
}

static void selection(const char *what, TEHandle te)
{
    printf("%s: %d-%d of %d in %d lines\n", what, (*te)->selStart, (*te)->selEnd, (*te)->teLength, (*te)->nLines);
}

static void scrolled(SInt32 value, SInt32 most, TXNScrollBarOrientation which, SRefCon refcon)
{
    (void)value;
    (void)most;
    ++scrolls;
    if (which == kTXNVertical) ++vertical;
    if (which == kTXNHorizontal) ++horizontal;
    last_refcon = refcon;
}

static void setup(MenuRef menu, TXNObject object, void *data)
{
    (void)menu;
    (void)object;
    (void)data;
}

static void contents(const char *what, TXNObject object)
{
    Handle text = NULL;
    OSStatus err = TXNGetDataEncoded(object, 0, 0x7fffffff, &text, kTXNTextData);
    char s[80] = "";
    if (!err && text) {
        int n = GetHandleSize(text) < 79 ? (int)GetHandleSize(text) : 79;
        memcpy(s, *text, n);
        s[n] = 0;
        for (int i = 0; i < n; ++i)
            if (s[i] == '\r' || s[i] == '\n') s[i] = '|';
        DisposeHandle(text);
    }
    printf("%s: %d [%s] of %d\n", what, (int)err, s, (int)TXNDataSize(object));
}

int main(void)
{
    WindowRef window;
    Rect r = {60, 60, 360, 460}, inside = {10, 10, 100, 210};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &window);
    SetPortWindowPort(window);
    TEHandle te = expected = TENew(&inside, &inside);
    TESetText("one-two three\rfour", 18, te);
    selection("text", te);
    TESetFindWordHook(NewTEFindWordUPP(find_word));
    TESetRecalcHook(NewTERecalcUPP(recalc));
    recalcs = 0;
    TECalText(te);
    printf("lines worked out by the hook %d\n", recalcs > 0);
    Point p = TEGetPoint(5, te);
    p.v -= 2;
    p.h += 2;
    TESetSelect(5, 5, te);
    TEClick(p, false, te);
    TEClick(p, false, te);
    printf("word hook called %d\n", finds > 0);
    if (finds) selection("double click", te);
    TESetFindWordHook(NULL);
    TESetRecalcHook(NULL);
    TESetSelect(0, 0, te);
    TEActivate(te);
    TEIdle(te);
    TEDeactivate(te);
    TEIdle(te);
    selection("idle", te);
    TEDispose(te);

    TEHandle a = TEStyleNew(&inside, &inside), b = TEStyleNew(&inside, &inside);
    TextStyle style = {0};
    TESetText("styled words", 12, a);
    TESetText("other words", 11, b);
    TESetSelect(0, 6, a);
    style.tsFace = bold;
    TESetStyle(doFace, &style, true, a);
    TEStyleHandle old = TEGetStyleHandle(a), fresh = TEGetStyleHandle(b);
    printf("runs %d and %d\n", (*old)->nRuns, (*fresh)->nRuns);
    TESetStyleHandle(fresh, a);
    printf("replaced %d runs %d\n", TEGetStyleHandle(a) == fresh, (*TEGetStyleHandle(a))->nRuns);
    TEHandle plain = TENew(&inside, &inside);
    TESetStyleHandle(fresh, plain);
    printf("plain record has none %d\n", TEGetStyleHandle(plain) == NULL);
    TEDispose(plain);
    TEDispose(b);

    TXNInitTextension(NULL, 0, 0);
    TXNObject object = NULL;
    TXNFrameID frame = 0;
    printf("new %d\n", (int)TXNNewObject(NULL, window, NULL, kTXNWantHScrollBarMask | kTXNWantVScrollBarMask | kTXNDrawGrowIconMask,
                                         kTXNTextEditStyleFrameType, kTXNTextensionFile, kTXNSystemDefaultEncoding, &object, &frame, NULL));
    TXNSetData(object, kTXNTextData, "first line\rsecond", 17, 0, 0);
    contents("data", object);
    TXNRegisterScrollInfoProc(object, NewTXNScrollInfoUPP(scrolled), (SRefCon)0x1234);
    char many[2001];
    memset(many, '\r', 2000);
    TXNSetData(object, kTXNTextData, many, 2000, kTXNEndOffset, kTXNEndOffset);
    printf("scroll values told %d refcon %d\n", scrolls > 0, last_refcon == (SRefCon)0x1234);
    TXNRegisterScrollInfoProc(object, NULL, 0);
    scrolls = 0;
    TXNSetData(object, kTXNTextData, "short", 5, 0, TXNDataSize(object) / 2);
    printf("told after it is gone %d\n", scrolls);
    contents("replaced", object);
    printf("menu setup %d", (int)TXNSetContextualMenuSetup(object, NewTXNContextualMenuSetupUPP(setup), "x"));
    printf(" off %d", (int)TXNSetContextualMenuSetup(object, NULL, NULL));
    printf(" no object %d\n", (int)TXNSetContextualMenuSetup(NULL, NULL, NULL));
    ScrapRef scrap;
    ClearCurrentScrap();
    printf("no text in the old scrap %d", (int)TXNConvertFromPublicScrap());
    GetCurrentScrap(&scrap);
    PutScrapFlavor(scrap, kScrapFlavorTypeText, 0, 5, "hello");
    printf(" text %d\n", (int)TXNConvertFromPublicScrap());

    char path[600];
    snprintf(path, sizeof(path), "%s/txn-%d", getenv("TMPDIR"), (int)getpid());
    FILE *f = fopen(path, "w");
    fputs("0123456789", f);
    fclose(f);
    FSRef ref;
    FSSpec spec;
    short file = 0;
    FSPathMakeRef((UInt8 *)path, &ref, NULL);
    FSGetCatalogInfo(&ref, 0, NULL, NULL, &spec, NULL);
    printf("open %d\n", FSpOpenDF(&spec, fsRdPerm, &file));
    printf("whole file %d\n", (int)TXNSetDataFromFile(object, file, kTXNTextFile, kTXNEndOffset, 0, 0x7fffffff));
    contents("whole", object);
    long at = -1;
    GetFPos(file, &at);
    printf("mark %ld\n", at);
    SetFPos(file, fsFromStart, 2);
    printf("four bytes %d\n", (int)TXNSetDataFromFile(object, file, kTXNTextFile, 4, 3, 5));
    printf("size %d\n", (int)TXNDataSize(object));
    SetFPos(file, fsFromStart, 8);
    printf("more than there is %d\n", (int)TXNSetDataFromFile(object, file, kTXNTextFile, 100, 0, 0));
    printf("size %d\n", (int)TXNDataSize(object));
    printf("nothing at all %d\n", (int)TXNSetDataFromFile(object, file, kTXNTextFile, 0, 0, 0));
    FSClose(file);
    printf("closed file %d\n", (int)TXNSetDataFromFile(object, file, kTXNTextFile, kTXNEndOffset, 0, 0));

    EventRecord event;
    memset(&event, 0, sizeof(event));
    event.what = mouseDown;
    event.where.v = 5;
    event.where.h = 5;
    TXNSetSelection(object, 2, 4);
    TXNClick(object, &event);
    TXNOffset s = 9, e = 9;
    TXNGetSelection(object, &s, &e);
    printf("click elsewhere keeps %d-%d\n", (int)s, (int)e);

    PasteboardRef board = NULL;
    DragRef drag = NULL;
    PasteboardCreate(kPasteboardUniqueName, &board);
    printf("drag %d\n", (int)NewDragWithPasteboard(board, &drag));
    printf("track nothing %d %d %d\n", TXNDragTracker(object, frame, kDragTrackingEnterHandler, window, drag, false),
           TXNDragTracker(object, frame, kDragTrackingInWindow, window, drag, false),
           TXNDragTracker(object, frame, kDragTrackingLeaveHandler, window, drag, false));
    printf("receive nothing %d\n", TXNDragReceiver(object, frame, window, drag, false));
    DisposeDrag(drag);
    TXNDeleteObject(object);
    DisposeWindow(window);
    unlink(path);
    return 0;
}
