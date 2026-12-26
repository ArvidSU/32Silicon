// sdk: 10.6
// Movie and track edit states (docs/specs/quicktime-rest.md, Phase 6.3). Expected results come from
// documentation only:
// - QuickTime Movie Basics, "Undo for Movies" and "Undo for Tracks": "An edit state contains information
//   that completely defines a movie's content at the time you create the edit state"; it "does not
//   store the current boundary rectangle or clipping region"; "edit states are best suited to supporting
//   undo operations involving movie content, including track creation and removal".
// - Inside Macintosh: QuickTime (QuickTime 4 edition), NewMovieEditState ("all the information describing
//   a movie's content, including the current selection, the movie's tracks, and the media data
//   associated with those tracks"; "it sets this returned identifier to nil" on failure), UseMovieEditState
//   ("may even add tracks to the movie or remove tracks"), NewTrackEditState ("the identity of the media
//   data associated with the track and all the track's edit lists"), and their result codes:
//   invalidMovie -2010, invalidTrack -2009, invalidEditState -2023, nonMatchingEditState -2024 ("not
//   valid for this movie"), staleEditState -2025 ("Movie or track has been disposed").
// - Inside Macintosh: QuickTime, CutMovieSelection, PasteMovieSelection and DeleteTrackSegment for the
//   edits being undone; the movie changed flag (HasMovieChanged).
// - The selection is printed only where the edit state decides it; the box is never part of the state.
// - Decisions in docs/specs/quicktime-rest.md: a track created again by UseMovieEditState keeps its
//   recorded ID; a state outlives its movie as a stale state.
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static Track video_track(Movie movie, int frames)
{
    Track track = NewMovieTrack(movie, 4 << 16, 4 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 1, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 4;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    for (int k = 0; k < frames; ++k) {
        Handle frame = NewHandle(64);
        memset(*frame, 0x40 * (k + 1), 64);
        AddMediaSample(media, frame, 0, 64, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
        DisposeHandle(frame);
    }
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames, fixed1);
    DisposeHandle((Handle)d);
    return track;
}

static void print_movie(const char *label, Movie m, int full)
{
    TimeValue start = -1, duration = -1;
    GetMovieSelection(m, &start, &duration);
    Rect box;
    GetMovieBox(m, &box);
    printf("%s: tracks %ld duration %ld", label, GetMovieTrackCount(m), (long)GetMovieDuration(m));
    if (full) printf(" selection %ld+%ld box %dx%d", (long)start, (long)duration, box.right - box.left, box.bottom - box.top);
    printf("\n");
}

int main(void)
{
    EnterMovies();
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = video_track(movie, 3);
    long id = GetTrackID(track);
    Rect small = {0, 0, 20, 20}, large = {0, 0, 40, 40};
    SetMovieBox(movie, &small);
    print_movie("start", movie, 1);

    MovieEditState s0 = NewMovieEditState(movie);
    printf("new state %d err %d\n", s0 != NULL, GetMoviesError());
    SetMovieSelection(movie, 600, 600);
    Movie scrap = CutMovieSelection(movie);
    SetMovieBox(movie, &large);
    print_movie("after cut", movie, 0);
    ClearMovieChanged(movie);
    OSErr err = UseMovieEditState(movie, s0);
    print_movie("undo cut", movie, 1);
    printf("use err %d changed %d\n", err, HasMovieChanged(movie));

    MovieEditState s1 = NewMovieEditState(movie);
    SetMovieSelection(movie, 1800, 0);
    PasteMovieSelection(movie, scrap);
    print_movie("after paste", movie, 0);
    err = UseMovieEditState(movie, s1);
    print_movie("undo paste", movie, 1);

    MovieEditState s2 = NewMovieEditState(movie);
    Track extra = video_track(movie, 5);
    print_movie("after new track", movie, 0);
    err = UseMovieEditState(movie, s2);
    print_movie("undo new track", movie, 1);
    printf("undo new track err %d\n", err);

    MovieEditState s3 = NewMovieEditState(movie);
    DisposeMovieTrack(track);
    print_movie("after dispose track", movie, 0);
    err = UseMovieEditState(movie, s3);
    print_movie("undo dispose track", movie, 1);
    Track back = GetMovieIndTrack(movie, 1);
    printf("undo dispose err %d same id %d track duration %ld\n", err, back && GetTrackID(back) == id,
           back ? (long)GetTrackDuration(back) : -1);

    Movie other = NewMovie(newMovieActive);
    qt_keep_media_in_memory(other);
    printf("errors: use null %d other movie %d dispose null %d\n", UseMovieEditState(movie, NULL),
           UseMovieEditState(other, s0), DisposeMovieEditState(NULL));
    MovieEditState bad = NewMovieEditState(NULL);
    printf("new for null movie %d err %d\n", bad == NULL, GetMoviesError());

    Movie doomed = NewMovie(newMovieActive);
    qt_keep_media_in_memory(doomed);
    video_track(doomed, 1);
    MovieEditState stale = NewMovieEditState(doomed);
    DisposeMovie(doomed);
    printf("stale dispose %d\n", DisposeMovieEditState(stale));

    TrackEditState ts = NewTrackEditState(back);
    printf("new track state %d err %d\n", ts != NULL, GetMoviesError());
    DeleteTrackSegment(back, 0, 600);
    printf("after delete: track duration %ld\n", (long)GetTrackDuration(back));
    err = UseTrackEditState(back, ts);
    printf("undo delete err %d track duration %ld\n", err, (long)GetTrackDuration(back));
    Track second = video_track(movie, 2);
    printf("track errors: other track %d null state %d\n", UseTrackEditState(second, ts), UseTrackEditState(back, NULL));
    TrackEditState none = NewTrackEditState(NULL);
    printf("new for null track %d err %d\n", none == NULL, GetMoviesError());
    printf("dispose track state %d\n", DisposeTrackEditState(ts));
    TrackEditState gone = NewTrackEditState(second);
    DisposeMovieTrack(second);
    printf("stale track state %d\n", DisposeTrackEditState(gone));

    printf("dispose states %d %d %d %d\n", DisposeMovieEditState(s0), DisposeMovieEditState(s1),
           DisposeMovieEditState(s2), DisposeMovieEditState(s3));
    (void)extra;
    DisposeMovie(other);
    DisposeMovie(scrap);
    DisposeMovie(movie);
    printf("done\n");
    return 0;
}
