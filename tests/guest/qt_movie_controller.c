// sdk: 10.6
// The standard movie controller: where it puts the movie and itself, its regions, port, clip and capabilities,
// playing and stepping by key and by action, the actions a filter sees, and editing with undo.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static Handle memory(void)
{
    Handle bytes = NewHandle(0), ref = NULL;
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

static Movie make(TimeValue duration, int sound)
{
    Movie movie = NewMovie(newMovieActive);
    Track track = NewMovieTrack(movie, 80 << 16, 40 << 16, 0);
    Handle bytes = NewHandleClear(80 * 40 * 4);
    Media media = NewTrackMedia(track, VideoMediaType, 600, memory(), HandleDataHandlerSubType);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 80;
    (*d)->height = 40;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    for (TimeValue t = 0; t < duration; t += 100) AddMediaSample(media, bytes, 0, 80 * 40 * 4, 100, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, duration, fixed1);
    if (sound) {
        track = NewMovieTrack(movie, 0, 0, 256);
        media = NewTrackMedia(track, SoundMediaType, 8000, memory(), HandleDataHandlerSubType);
        SoundDescriptionHandle s = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
        (*s)->descSize = sizeof(SoundDescription);
        (*s)->dataFormat = 'raw ';
        (*s)->numChannels = 1;
        (*s)->sampleSize = 8;
        (*s)->sampleRate = 8000u << 16;
        BeginMediaEdits(media);
        AddMediaSample(media, bytes, 0, 8000, 1, (SampleDescriptionHandle)s, 8000, 0, NULL);
        EndMediaEdits(media);
        InsertMediaIntoTrack(track, 0, 0, 8000, fixed1);
    }
    return movie;
}

static void rect(const char *what, const Rect *r) { printf(" %s %d,%d,%d,%d", what, r->top, r->left, r->bottom, r->right); }

static void region(const char *what, RgnHandle rgn)
{
    Rect r = {-1, -1, -1, -1};
    if (rgn) GetRegionBounds(rgn, &r);
    printf(" %s", what);
    if (rgn) printf(" %d,%d,%d,%d", r.top, r.left, r.bottom, r.right);
    else printf(" none");
    if (rgn) DisposeRgn(rgn);
}

static void places(const char *what, MovieController mc, Movie movie)
{
    Rect r = {-1, -1, -1, -1}, m = r;
    long err = MCGetControllerBoundsRect(mc, &r);
    printf("%s: bounds %ld", what, err);
    rect("", &r);
    GetMovieBox(movie, &m);
    rect("movie", &m);
    region("region", MCGetControllerBoundsRgn(mc));
    region("window", MCGetWindowRgn(mc, GetWindowFromPort(MCGetControllerPort(mc))));
    printf(" visible %ld attached %ld\n", (long)MCGetVisible(mc), (long)MCIsControllerAttached(mc));
}

static void info(const char *what, MovieController mc)
{
    long flags = -1;
    long err = MCGetControllerInfo(mc, &flags);
    printf("%s: info %ld %lx\n", what, err, flags);
}

static void edits(const char *what, MovieController mc, Movie movie)
{
    TimeValue at = -1, duration = -1;
    TimeScale scale = -1;
    GetMovieSelection(movie, &at, &duration);
    TimeValue now = MCGetCurrentTime(mc, &scale);
    long flags = 0;
    MCGetControllerInfo(mc, &flags);
    printf("%s: duration %ld selection %ld+%ld time %ld of %ld info %lx\n", what, (long)GetMovieDuration(movie), (long)at, (long)duration, (long)now, (long)scale, flags & 0x3f);
}

static void menu(const char *what, MovieController mc)
{
    Str255 s = "\p";
    MCGetMenuString(mc, 0, mcMenuUndo, s);
    printf("menu when %s '%.*s'\n", what, s[0], s + 1);
}

static int quiet = 1;

static pascal Boolean filter(MovieController mc, short action, void *params, long refcon)
{
    if (!quiet && action != mcActionIdle && action != mcActionGetVolume && action != mcActionUseTrackForTimeTable && action != 103) printf(" [%d %s%ld]", action, action == mcActionPlay ? "" : "ref ", action == mcActionPlay ? (long)params : refcon);
    return action == mcActionSetVolume;
}

static void say(MovieController mc, const char *what, ComponentResult err) { printf(" %s %ld;", what, (long)err); }

int main(void)
{
    EnterMovies();
    Rect where = {100, 100, 400, 500}, r;
    WindowRef window = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &where, &window);
    SetPortWindowPort(window);
    Movie movie = make(600, 1);
    SetMovieGWorld(movie, GetWindowPort(window), NULL);
    MovieController mc;
    static const Rect rooms[] = {{0, 0, 150, 200}, {20, 10, 56, 50}, {10, 10, 30, 200}};
    for (int k = 0; k < 24; ++k) {
        long flags = (k & 1 ? mcTopLeftMovie : 0) | (k & 2 ? mcScaleMovieToFit : 0) | (k & 4 ? mcNotVisible : 0);
        char what[40];
        r = rooms[k / 8];
        sprintf(what, "room %d flags %ld", k / 8, flags);
        SetRect(&where, 0, 0, 80, 40);
        SetMovieBox(movie, &where);
        mc = NewMovieController(movie, &r, flags);
        places(what, mc, movie);
        DisposeMovieController(mc);
    }
    for (int k = 0; k < 2; ++k) {
        SetRect(&where, 20, 10, 120, 60);
        SetMovieBox(movie, &where);
        mc = NewMovieController(movie, &rooms[0], k ? mcTopLeftMovie : 0);
        places("box set before", mc, movie);
        DisposeMovieController(mc);
    }
    SetRect(&r, 0, 0, 80, 40);
    SetMovieBox(movie, &r);
    SetRect(&r, 0, 0, 200, 150);
    mc = NewMovieController(movie, &r, mcTopLeftMovie | mcNotVisible);
    places("not visible", mc, movie);
    printf("set visible %ld", (long)MCSetVisible(mc, true));
    places(" then", mc, movie);
    printf("port %d movie %d\n", MCGetControllerPort(mc) == GetWindowPort(window), MCGetIndMovie(mc, 0) == movie);

    SetRect(&r, 30, 40, 130, 140);
    printf("set bounds %ld", (long)MCSetControllerBoundsRect(mc, &r));
    places(" then", mc, movie);
    Rect mr = {10, 10, 60, 110}, cr = {80, 5, 96, 125};
    printf("position attached %ld", (long)MCPositionController(mc, &mr, &cr, mcTopLeftMovie | mcScaleMovieToFit));
    places(" then", mc, movie);
    printf("detach %ld", (long)MCSetControllerAttached(mc, false));
    places(" then", mc, movie);
    printf("position %ld", (long)MCPositionController(mc, &mr, &cr, mcTopLeftMovie | mcScaleMovieToFit));
    places(" then", mc, movie);
    SetRect(&r, 0, 200, 120, 216);
    printf("set bounds %ld", (long)MCSetControllerBoundsRect(mc, &r));
    places(" then", mc, movie);
    Point p = {208, 50};
    Boolean in = 9;
    long err = MCPtInController(mc, p, &in);
    printf("point in the bar %ld %d", err, in);
    p.v = 20;
    err = MCPtInController(mc, p, &in);
    printf(" in the movie %ld %d", err, in);
    p.v = 180;
    err = MCPtInController(mc, p, &in);
    printf(" between %ld %d\n", err, in);
    printf("attach %ld", (long)MCSetControllerAttached(mc, true));
    places(" then", mc, movie);
    SetRect(&r, 0, 0, 80, 40);
    SetMovieBox(movie, &r);
    printf("movie changed %ld", (long)MCMovieChanged(mc, movie));
    places(" then", mc, movie);

    RgnHandle clip = NewRgn(), movie_clip = NewRgn(), a = NULL, b = NULL;
    err = MCGetClip(mc, &a, &b);
    printf("clip %ld", err);
    region("controller", a);
    region("movie", b);
    SetRectRgn(clip, 0, 0, 50, 50);
    SetRectRgn(movie_clip, 5, 5, 20, 20);
    printf(" set %ld", (long)MCSetClip(mc, clip, movie_clip));
    a = b = NULL;
    err = MCGetClip(mc, &a, &b);
    printf(" then %ld", err);
    region("controller", a);
    region("movie", b);
    printf(" clear %ld\n", (long)MCSetClip(mc, NULL, NULL));
    RgnHandle badge = NULL;
    printf("badge %ld", (long)MCDrawBadge(mc, clip, &badge));
    region("", badge);
    printf(" capabilities %ld\n", (long)MCSetControllerCapabilities(mc, 0, 0));
    printf("draw %ld invalidate %ld activate %ld adjust cursor %ld idle %ld duration %ld", (long)MCDraw(mc, window), (long)MCInvalidate(mc, window, clip),
           (long)MCActivate(mc, window, true), (long)MCAdjustCursor(mc, window, p, 0), (long)MCIdle(mc), (long)MCSetDuration(mc, 600));
    printf(" idle manager %ld\n", (long)MCSetIdleManager(mc, NULL));

    info("as made", mc);
    Boolean flag = 9;
    static const struct {
        const char *name;
        short action;
    } flags[] = {{"looping", mcActionGetLooping}, {"palindrome", mcActionGetLoopIsPalindrome}, {"keys", mcActionGetKeysEnabled}, {"selection", mcActionGetPlaySelection},
                 {"badge", mcActionGetUseBadge}, {"every frame", mcActionGetPlayEveryFrame}, {"drag", mcActionGetDragEnabled},
                 {"active", mcActionGetMovieActive}};
    printf("defaults");
    for (int k = 0; k < 8; ++k) {
        flag = 9;
        err = MCDoAction(mc, flags[k].action, &flag);
        printf(" %s %ld %d", flags[k].name, err, flag);
    }
    unsigned long all = 99;
    err = MCDoAction(mc, mcActionGetFlags, &all);
    printf(" flags %ld %lx\n", err, all);
    Rect slider = {-1, -1, -1, -1};
    err = MCDoAction(mc, mcActionGetTimeSliderRect, &slider);
    printf("slider %ld inside the bar %d\n", err, slider.top >= 40 && slider.bottom <= 56 && slider.left > 0 && slider.right < 80);

    MCSetActionFilterWithRefCon(mc, NewMCActionFilterWithRefConUPP(filter), 77);
    quiet = 0;
    printf("play:");
    say(mc, "", MCDoAction(mc, mcActionPlay, (void *)fixed1));
    quiet = 1;
    info(" playing", mc);
    quiet = 0;
    printf("stop:");
    say(mc, "", MCDoAction(mc, mcActionPlay, NULL));
    GoToBeginningOfMovie(movie);
    TimeRecord t = {{0, 0}, 600, NULL};
    t.value.lo = 250;
    say(mc, "go", MCDoAction(mc, mcActionGoToTime, &t));
    printf(" time %ld;", (long)MCGetCurrentTime(mc, NULL));
    say(mc, "step", MCDoAction(mc, mcActionStep, (void *)1));
    printf(" time %ld;", (long)MCGetCurrentTime(mc, NULL));
    say(mc, "back", MCDoAction(mc, mcActionStep, (void *)-2));
    printf(" time %ld;", (long)MCGetCurrentTime(mc, NULL));
    SetMovieVolume(movie, 200);
    say(mc, "volume", MCDoAction(mc, mcActionSetVolume, (void *)100));
    printf(" volume %d\n", GetMovieVolume(movie));
    static const struct {
        const char *name;
        int key;
        long modifiers;
    } keys[] = {{"space", ' ', 0}, {"space again", ' ', 0}, {"right", 29, 0}, {"left", 28, 0}, {"option right", 29, optionKey}, {"option left", 28, optionKey},
                {"up", 30, 0}, {"return", 13, 0}, {"return again", 13, 0}, {"a", 'a', 0}};
    for (int k = 0; k < 10; ++k) {
        printf("key %s:", keys[k].name);
        SetMovieRate(movie, k == 1 || k == 8 ? fixed1 : 0);
        SetMovieTimeValue(movie, 200);
        long handled = MCKey(mc, keys[k].key, keys[k].modifiers);
        quiet = 1;
        long rate = GetMovieRate(movie);
        SetMovieRate(movie, 0);
        printf(" %ld rate %lx", handled, rate);
        if (!rate && k != 1 && k != 8) printf(" time %ld", (long)GetMovieTime(movie, NULL));
        printf("\n");
        quiet = 0;
    }
    printf("enable keys %ld", (long)MCDoAction(mc, mcActionSetKeysEnabled, (void *)true));
    MCDoAction(mc, mcActionGetKeysEnabled, &flag);
    printf(" now %d\n", flag);
    for (int k = 0; k < 10; ++k) {
        printf("enabled key %s:", keys[k].name);
        SetMovieRate(movie, k == 1 || k == 8 ? fixed1 : 0);
        SetMovieTimeValue(movie, 200);
        long handled = MCKey(mc, keys[k].key, keys[k].modifiers);
        quiet = 1;
        long rate = GetMovieRate(movie);
        SetMovieRate(movie, 0);
        printf(" %ld rate %lx", handled, rate);
        if (!rate && k != 1 && k != 8) printf(" time %ld", (long)GetMovieTime(movie, NULL));
        printf("\n");
        quiet = 0;
    }
    EventRecord e = {0};
    e.what = nullEvent;
    printf("null event %ld", (long)MCIsPlayerEvent(mc, &e));
    e.what = keyDown;
    e.message = 'q';
    printf(" key %ld", (long)MCIsPlayerEvent(mc, &e));
    e.message = ' ';
    printf(" space %ld", (long)MCIsPlayerEvent(mc, &e));
    printf(" rate %lx\n", (long)GetMovieRate(movie));
    SetMovieRate(movie, 0);
    quiet = 1;

    printf("editing %ld", (long)MCIsEditingEnabled(mc));
    printf(" cut %d err %d enable %ld then %ld\n", MCCut(mc) != NULL, GetMoviesError(), (long)MCEnableEditing(mc, true), (long)MCIsEditingEnabled(mc));
    menu("fresh", mc);
    MCEnableEditing(mc, false);
    err = MCClear(mc);
    printf("not editing: clear %ld", err);
    err = MCPaste(mc, movie);
    printf(" paste %ld", err);
    err = MCAddMovieSegment(mc, movie, false);
    printf(" add %ld", err);
    err = MCTrimMovieSegment(mc);
    printf(" trim %ld", err);
    err = MCUndo(mc);
    printf(" undo %ld", err);
    printf(" copy %d duration %ld\n", MCCopy(mc) != NULL, (long)GetMovieDuration(movie));
    MCEnableEditing(mc, true);
    SetMovieTimeValue(movie, 0);
    SetMovieSelection(movie, 100, 200);
    MCMovieChanged(mc, movie);
    edits("selected", mc, movie);
    quiet = 0;
    Movie cut = MCCut(mc);
    quiet = 1;
    printf(" cut out %ld\n", (long)GetMovieDuration(cut));
    edits("cut", mc, movie);
    quiet = 0;
    err = MCUndo(mc);
    quiet = 1;
    printf(" undo %ld\n", err);
    edits("undone", mc, movie);
    menu("undone", mc);
    err = MCUndo(mc);
    printf("undo again %ld\n", err);
    edits("redone", mc, movie);
    menu("redone", mc);
    MCUndo(mc);
    SetMovieSelection(movie, 0, 150);
    Movie copy = MCCopy(mc);
    printf("copied %ld\n", (long)GetMovieDuration(copy));
    edits("copy", mc, movie);
    SetMovieSelection(movie, 300, 0);
    SetMovieTimeValue(movie, 200);
    quiet = 0;
    err = MCPaste(mc, copy);
    quiet = 1;
    printf(" paste %ld\n", err);
    edits("pasted", mc, movie);
    SetMovieSelection(movie, 100, 100);
    err = MCPaste(mc, copy);
    printf("paste over %ld\n", err);
    edits("pasted over", mc, movie);
    menu("pasted", mc);
    err = MCClear(mc);
    printf("clear %ld\n", err);
    edits("cleared", mc, movie);
    menu("cleared", mc);
    SetMovieTimeValue(movie, 50);
    SetMovieSelection(movie, 100, 100);
    err = MCAddMovieSegment(mc, copy, false);
    printf("add %ld\n", err);
    edits("added", mc, movie);
    printf("tracks %ld offset %ld duration %ld\n", GetMovieTrackCount(movie), (long)GetTrackOffset(GetMovieIndTrack(movie, GetMovieTrackCount(movie))),
           (long)GetTrackDuration(GetMovieIndTrack(movie, GetMovieTrackCount(movie))));
    menu("added", mc);
    err = MCUndo(mc);
    printf("undo %ld\n", err);
    edits("undone", mc, movie);
    SetMovieSelection(movie, 100, 50);
    err = MCAddMovieSegment(mc, copy, true);
    printf("add scaled %ld\n", err);
    edits("scaled", mc, movie);
    printf("tracks %ld offset %ld duration %ld\n", GetMovieTrackCount(movie), (long)GetTrackOffset(GetMovieIndTrack(movie, GetMovieTrackCount(movie))),
           (long)GetTrackDuration(GetMovieIndTrack(movie, GetMovieTrackCount(movie))));
    menu("scaled", mc);
    MCUndo(mc);
    SetMovieTimeValue(movie, 350);
    SetMovieSelection(movie, 100, 300);
    err = MCTrimMovieSegment(mc);
    printf("trim %ld\n", err);
    edits("trimmed", mc, movie);
    static const int items[] = {mcMenuUndo, mcMenuCut, mcMenuCopy, mcMenuPaste, mcMenuClear, 20};
    static const long modifiers[] = {0, optionKey, shiftKey, optionKey | shiftKey, cmdKey};
    for (int k = 0; k < 6; ++k) {
        printf("menu %d", items[k]);
        for (int j = 0; j < 5; ++j) {
            Str255 text = "\p";
            err = MCGetMenuString(mc, modifiers[j], items[k], text);
            printf(" %ld '%.*s'", err, err ? 0 : text[0], text + 1);
        }
        printf("\n");
    }
    MenuRef edit = NewMenu(200, "\pEdit");
    AppendMenu(edit, "\pa;-;b;c;d;e");
    for (int k = 0; k < 2; ++k) {
        printf("edit menu %ld:", (long)MCSetUpEditMenu(mc, k ? optionKey : 0, edit));
        for (int j = 1; j <= 6; ++j) {
            Str255 text = "\p";
            GetMenuItemText(edit, j, text);
            printf(" '%.*s' %d", text[0], text + 1, IsMenuItemEnabled(edit, j));
        }
        printf("\n");
        MCEnableEditing(mc, false);
    }
    printf("remove %ld", (long)MCRemoveAMovie(mc, movie));
    printf(" left %d new %ld", MCGetIndMovie(mc, 0) != NULL, (long)MCNewAttachedController(mc, movie, window, (Point){7, 9}));
    places(" then", mc, movie);
    printf("remove all %ld left %d", (long)MCRemoveAllMovies(mc), MCGetIndMovie(mc, 0) != NULL);
    printf(" set %ld", (long)MCSetMovie(mc, movie, window, (Point){20, 30}));
    places(" then", mc, movie);
    DisposeMovieController(mc);
    DisposeMovie(movie);
    DisposeWindow(window);
    return 0;
}
