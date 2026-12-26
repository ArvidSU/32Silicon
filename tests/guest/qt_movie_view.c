// sdk: 10.6
/* HIMovieView and the Carbon movie control: docs/specs/quicktime-rest.md, Phase 10. Expected output
   written from the documentation:
   - HIMovieView.h (10.6 SDK, QuickTime 7.6.6): HIMovieViewCreate ("the created view will have a
     single retain count"; the movie "may be NULL"), the attributes and kHIMovieViewStandardAttributes,
     HIMovieViewChangeAttributes ("Setting an attribute takes precedence over clearing the
     attribute"), HIMovieViewGetMovie, HIMovieViewGetMovieController, HIMovieViewGetControllerBarSize
     ("the size of the visible movie controller bar"), HIMovieViewPlay and HIMovieViewPause ("If the
     movie is already playing, this function does nothing"), kEventMovieViewOptimalBoundsChanged
     ("Sent when the movie size changes", with kEventParamControlOptimalBounds), kHIMovieViewClassID.
   - QuickTime Movie Basics, "Playing a Movie Using HIMovieView" (HIObjectCreate with
     kHIMovieViewClassID, then HIMovieViewChangeAttributes and HIMovieViewSetMovie) and "Playing a
     Movie Using a Carbon Movie Control" (NULL rectangle: "positioned at 0,0 in the window and has the
     natural dimensions of the movie (plus height of the movie control bar, if visible)"; otherwise
     "centered within the specified rectangle by default and sized to fit within it while maintaining
     the movie's aspect ratio"; kMovieControlOptionLocateTopLeft, HideController, EnableEditing,
     HandleEditingHI "also asserts kMovieControlOptionEnableEditing", SetKeysEnabled, ManuallyIdled;
     the kMovieControlDataMovieController, kMovieControlDataMovie and kMovieControlDataManualIdling
     items). The SimpleHIMovieViewPlayer sample's use of kEventControlGetOptimalBounds and
     HIMovieViewGetControllerBarSize.
   - Movies.h: the movie control option bits and data tags, MCGetMovie.
   - Decisions in docs/specs/quicktime-rest.md, Phase 10: a 16-point controller bar as wide as the
     view; HIObjectCreate gives the standard attributes; HIMovieViewCreate's frame is empty; paramErr for a view
     without a movie, for views that are not movie views and for NULL arguments; the optimal bounds
     are the natural size plus the visible bar; an empty rectangle anchors the natural size; sizes
     are rounded down and centring offsets rounded down; the control's attributes from the options. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"
#include <stdlib.h>
#include "carbon_ui_check.h"

static Movie make_movie(void)
{
    Movie movie = NewMovie(0);
    qt_keep_media_in_memory(movie);
    if (!movie) return NULL;
    Track track = NewMovieTrack(movie, 64 << 16, 48 << 16, 0);
    Media media = track ? NewTrackMedia(track, VideoMediaType, 600, NULL, 0) : NULL;
    if (!media) return movie;
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 64;
    (*d)->height = 48;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    Handle frame = NewHandleClear(64 * 48 * 4);
    AddMediaSample(media, frame, 0, 64 * 48 * 4, 600, (SampleDescriptionHandle)d, 1, 0, NULL);
    DisposeHandle(frame);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 600, fixed1);
    DisposeHandle((Handle)d);
    return movie;
}

static int changes;
static HIRect changed;
static OSStatus sniffer(EventHandlerCallRef call, EventRef event, void *data)
{
    (void)call, (void)data;
    ++changes;
    GetEventParameter(event, kEventParamControlOptimalBounds, typeHIRect, NULL, sizeof(changed), NULL, &changed);
    return eventNotHandledErr;
}

static void bar(const char *label, HIViewRef v)
{
    HISize s = HIMovieViewGetControllerBarSize(v);
    printf("%s bar %g %g\n", label, s.width, s.height);
}

static void control_bounds(const char *label, OSErr err, ControlRef c)
{
    Rect r = {0, 0, 0, 0};
    if (c) GetControlBounds(c, &r);
    printf("%s %d bounds %d %d %d %d\n", label, err, r.top, r.left, r.bottom, r.right);
}

int main(void)
{
    EnterMovies();
    Movie movie = make_movie();
    Rect natural = {0, 0, 0, 0};
    if (movie) GetMovieNaturalBoundsRect(movie, &natural);
    printf("movie %d natural %d %d\n", movie != NULL, natural.right - natural.left, natural.bottom - natural.top);

    HIViewRef view = NULL;
    OSStatus err = HIMovieViewCreate(NULL, kHIMovieViewStandardAttributes, &view);
    printf("create %d view %d\n", (int)err, view != NULL);
    if (view) CFRelease(view);
    view = NULL;
    HIObjectRef object = NULL;
    err = HIObjectCreate(kHIMovieViewClassID, NULL, &object);
    view = (HIViewRef)object;
    printf("object create %d view %d class %d\n", (int)err, view != NULL,
           view ? HIObjectIsOfClass(object, kHIMovieViewClassID) : 0);
    HIRect frame = CGRectZero;
    if (view) HIViewGetFrame(view, &frame);
    printf("frame %g %g %g %g\n", frame.origin.x, frame.origin.y, frame.size.width, frame.size.height);
    printf("attributes %lx movie %d controller %d\n", (unsigned long)HIMovieViewGetAttributes(view),
           HIMovieViewGetMovie(view) == NULL, HIMovieViewGetMovieController(view) == NULL);
    bar("no movie", view);
    printf("play without movie %d pause %d\n", (int)HIMovieViewPlay(view), (int)HIMovieViewPause(view));
    err = HIMovieViewChangeAttributes(view, kHIMovieViewEditableAttribute,
                                      kHIMovieViewEditableAttribute | kHIMovieViewAutoIdlingAttribute);
    printf("change %d attributes %lx\n", (int)err, (unsigned long)HIMovieViewGetAttributes(view));
    HIMovieViewChangeAttributes(view, kHIMovieViewAutoIdlingAttribute, kHIMovieViewEditableAttribute);
    printf("restored %lx\n", (unsigned long)HIMovieViewGetAttributes(view));

    EventTypeSpec spec = {kEventClassMovieView, kEventMovieViewOptimalBoundsChanged};
    if (view) InstallEventHandler(HIObjectGetEventTarget((HIObjectRef)view), sniffer, 1, &spec, NULL, NULL);
    HIRect place = CGRectMake(0, 0, 100, 80);
    if (view) HIViewSetFrame(view, &place);
    err = HIMovieViewSetMovie(view, movie);
    MovieController mc = HIMovieViewGetMovieController(view);
    printf("set movie %d same %d controller %d controls the movie %d\n", (int)err, HIMovieViewGetMovie(view) == movie,
           mc != NULL, mc && MCGetMovie(mc) == movie);
    printf("bounds changed %d to %g %g %g %g\n", changes, changed.origin.x, changed.origin.y, changed.size.width,
           changed.size.height);
    bar("movie", view);
    EventRef ask = NULL;
    HIRect optimal = CGRectZero;
    CreateEvent(NULL, kEventClassControl, kEventControlGetOptimalBounds, GetCurrentEventTime(), kEventAttributeUserEvent, &ask);
    if (ask && view) {
        err = SendEventToEventTargetWithOptions(ask, HIObjectGetEventTarget((HIObjectRef)view), kEventTargetDontPropagate);
        GetEventParameter(ask, kEventParamControlOptimalBounds, typeHIRect, NULL, sizeof(optimal), NULL, &optimal);
    }
    printf("optimal %d %g %g %g %g\n", (int)err, optimal.origin.x, optimal.origin.y, optimal.size.width, optimal.size.height);
    if (ask) ReleaseEvent(ask);
    HIMovieViewChangeAttributes(view, 0, kHIMovieViewControllerVisibleAttribute);
    printf("hidden changes %d to %g %g\n", changes, changed.size.width, changed.size.height);
    bar("hidden", view);
    HIMovieViewChangeAttributes(view, kHIMovieViewControllerVisibleAttribute, 0);

    err = HIMovieViewPlay(view);
    printf("play %d rate %lx\n", (int)err, movie ? (unsigned long)GetMovieRate(movie) : 0UL);
    err = HIMovieViewPlay(view);
    printf("play again %d rate %lx\n", (int)err, movie ? (unsigned long)GetMovieRate(movie) : 0UL);
    err = HIMovieViewPause(view);
    printf("pause %d rate %lx\n", (int)err, movie ? (unsigned long)GetMovieRate(movie) : 0UL);
    printf("pause again %d\n", (int)HIMovieViewPause(view));
    err = HIMovieViewSetMovie(view, NULL);
    printf("remove movie %d movie %d controller %d bar %g\n", (int)err, HIMovieViewGetMovie(view) == NULL,
           HIMovieViewGetMovieController(view) == NULL, HIMovieViewGetControllerBarSize(view).height);

    WindowRef w = ui_window(kDocumentWindowClass, kWindowCompositingAttribute | kWindowStandardHandlerAttribute, 100, 100,
                            400, 400, 'A');
    HIViewRef root = w ? HIViewGetRoot(w) : NULL;
    printf("not a movie view attributes %lx set %d\n", (unsigned long)HIMovieViewGetAttributes(root),
           (int)HIMovieViewSetMovie(root, movie));

    ControlRef c = NULL;
    err = CreateMovieControl(w, NULL, movie, 0, &c);
    control_bounds("control natural", err, c);
    MovieController got = NULL;
    Movie got_movie = NULL;
    Boolean manual = 7;
    Size actual = 0;
    err = c ? GetControlData(c, 0, kMovieControlDataMovieController, sizeof(got), &got, &actual) : -1;
    printf("data controller %d size %ld valid %d\n", (int)err, (long)actual, got != NULL);
    err = c ? GetControlData(c, 0, kMovieControlDataMovie, sizeof(got_movie), &got_movie, &actual) : -1;
    printf("data movie %d same %d\n", (int)err, got_movie == movie);
    err = c ? GetControlData(c, 0, kMovieControlDataManualIdling, sizeof(manual), &manual, &actual) : -1;
    printf("data manual %d value %d\n", (int)err, manual);
    manual = true;
    err = c ? SetControlData(c, 0, kMovieControlDataManualIdling, sizeof(manual), &manual) : -1;
    manual = 7;
    if (c) GetControlData(c, 0, kMovieControlDataManualIdling, sizeof(manual), &manual, &actual);
    printf("set manual %d value %d\n", (int)err, manual);
    if (c) DisposeControl(c);
    printf("movie survives %ld\n", movie ? (long)GetMovieDuration(movie) : 0L);

    Rect box = {10, 10, 110, 210}, anchor = {50, 60, 50, 60};
    c = NULL;
    err = CreateMovieControl(w, &box, movie, 0, &c);
    control_bounds("control centred", err, c);
    if (c) DisposeControl(c);
    c = NULL;
    err = CreateMovieControl(w, &box, movie, kMovieControlOptionLocateTopLeft, &c);
    control_bounds("control top left", err, c);
    if (c) DisposeControl(c);
    c = NULL;
    err = CreateMovieControl(w, &box, movie, kMovieControlOptionHideController, &c);
    control_bounds("control hidden bar", err, c);
    if (c) DisposeControl(c);
    c = NULL;
    err = CreateMovieControl(w, &anchor, movie, 0, &c);
    control_bounds("control anchored", err, c);
    if (c) DisposeControl(c);
    c = NULL;
    CreateMovieControl(w, NULL, movie, kMovieControlOptionEnableEditing | kMovieControlOptionSetKeysEnabled, &c);
    got = NULL;
    if (c) GetControlData(c, 0, kMovieControlDataMovieController, sizeof(got), &got, &actual);
    printf("editing control %ld\n", got ? (long)MCIsEditingEnabled(got) : -1L);
    if (c) DisposeControl(c);
    ControlRef bad = (ControlRef)1;
    printf("no window %d no movie %d\n", (int)CreateMovieControl(NULL, NULL, movie, 0, &bad), (int)CreateMovieControl(w, NULL, NULL, 0, &bad));

    if (view) CFRelease(view);
    if (w) DisposeWindow(w);
    if (movie) DisposeMovie(movie);
    printf("done\n");
    return 0;
}
