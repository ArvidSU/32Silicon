// sdk: 10.6
// Setting a movie's time from other scales, its time base, preferred rate, preroll, active segment and activity.
// Expected results are those of Mac OS X 10.7.5.
#include <stdio.h>
#include <unistd.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static Movie picture_movie(TimeValue length)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 8 << 16, 8 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 8;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle h = NewHandleClear(256);
    BeginMediaEdits(media);
    AddMediaSample(media, h, 0, 256, length, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, length, fixed1);
    return movie;
}

static void set(Movie movie, SInt64 value, TimeScale scale, TimeBase base)
{
    TimeRecord t;
    t.value.lo = (UInt32)value;
    t.value.hi = (SInt32)(value >> 32);
    t.scale = scale;
    t.base = base;
    SetMovieTime(movie, &t);
    int err = GetMoviesError();
    TimeRecord now = {{0}, 0, 0};
    TimeValue v = GetMovieTime(movie, &now);
    printf(" %lld/%ld: err %d %ld (%ld/%ld base %d)", (long long)value, (long)scale, err, (long)v, (long)now.value.lo,
           (long)now.scale, now.base == GetMovieTimeBase(movie));
}

static void segment(const char *label, Movie movie)
{
    TimeValue start = -9, duration = -9;
    GetMovieActiveSegment(movie, &start, &duration);
    printf("%s: err %d segment %ld for %ld, time %ld", label, GetMoviesError(), (long)start, (long)duration,
           (long)GetMovieTime(movie, NULL));
    TimeBase base = GetMovieTimeBase(movie);
    printf(" base %ld..%ld", (long)GetTimeBaseStartTime(base, 600, NULL), (long)GetTimeBaseStopTime(base, 600, NULL));
    GoToBeginningOfMovie(movie);
    printf(" beginning %ld", (long)GetMovieTime(movie, NULL));
    printf(" done %d", IsMovieDone(movie));
    GoToEndOfMovie(movie);
    printf(" end %ld done %d\n", (long)GetMovieTime(movie, NULL), IsMovieDone(movie));
}

static void run(Movie movie, int milliseconds)
{
    for (int k = 0; k < milliseconds; k += 5) {
        MoviesTask(movie, 0);
        usleep(5000);
    }
}

static void played_segment(Movie movie)
{
    GoToBeginningOfMovie(movie);
    StartMovie(movie);
    run(movie, 250);
    printf("played: time %ld done %d rate %lx\n", (long)GetMovieTime(movie, NULL), IsMovieDone(movie), (long)GetMovieRate(movie));
    SetMovieRate(movie, -fixed1);
    run(movie, 250);
    printf("backwards: time %ld done %d\n", (long)GetMovieTime(movie, NULL), IsMovieDone(movie));
    SetTimeBaseFlags(GetMovieTimeBase(movie), loopTimeBase);
    SetMovieRate(movie, fixed1);
    int inside = 1, wrapped = 0;
    TimeValue last = 0;
    for (int k = 0; k < 100; ++k) {
        MoviesTask(movie, 0);
        TimeValue now = GetMovieTime(movie, NULL);
        inside &= now >= 100 && now <= 160;
        wrapped |= now < last;
        last = now;
        usleep(3000);
    }
    StopMovie(movie);
    SetTimeBaseFlags(GetMovieTimeBase(movie), 0);
    printf("looped: inside %d wrapped %d\n", inside, wrapped);
}

int main(void)
{
    EnterMovies();
    GWorldPtr port = NULL;
    Rect bounds = {0, 0, 8, 8};
    QTNewGWorld(&port, k32ARGBPixelFormat, &bounds, NULL, NULL, 0);
    SetGWorld(port, NULL);
    Movie movie = picture_movie(600);
    TimeBase base = GetMovieTimeBase(movie);

    printf("time base %d the same %d, of nothing %d", base != NULL, base == GetMovieTimeBase(movie), GetMovieTimeBase(NULL) != NULL);
    printf(" err %d\n", GetMoviesError());
    printf("time");
    set(movie, 150, 600, base);
    set(movie, 300, 1200, NULL);
    set(movie, 1, 2, NULL);
    set(movie, 5000, 600, NULL);
    printf("\nmore");
    set(movie, -100, 600, NULL);
    printf("\nfractions");
    set(movie, 1, 7, NULL);
    set(movie, 2, 7, NULL);
    set(movie, 5, 7, NULL);
    set(movie, 3, 1000, NULL);
    printf("\nread back");
    static const TimeScale scales[] = {1, 25, 30, 1000, 2997, 44100};
    static const TimeValue values[] = {1, 100, 299, 333, 599};
    for (size_t k = 0; k < sizeof(values) / sizeof(values[0]); ++k) {
        SetMovieTimeValue(movie, values[k]);
        printf(" %ld:", (long)values[k]);
        for (size_t i = 0; i < sizeof(scales) / sizeof(scales[0]); ++i) printf(" %ld", (long)GetTimeBaseTime(base, scales[i], NULL));
    }
    printf("\nconverted");
    static const TimeValue sevenths[] = {1, 2, 3, 7, 10, -1, -10};
    for (size_t k = 0; k < sizeof(sevenths) / sizeof(sevenths[0]); ++k) {
        TimeRecord t = {{(UInt32)sevenths[k], sevenths[k] < 0 ? -1 : 0}, 7, NULL};
        ConvertTimeScale(&t, 600);
        printf(" %ld", (long)(SInt32)t.value.lo);
    }
    printf("\nvalues");
    static const TimeValue plain[] = {0, 599, 600, 5000, -5};
    for (size_t k = 0; k < sizeof(plain) / sizeof(plain[0]); ++k) {
        SetMovieTimeValue(movie, plain[k]);
        printf(" %ld: %d", (long)plain[k], GetMoviesError());
        printf(" %ld", (long)GetMovieTime(movie, NULL));
    }
    printf("\n");

    printf("preferred rate %lx rate %lx", (long)GetMoviePreferredRate(movie), (long)GetMovieRate(movie));
    static const Fixed rates[] = {0x20000, 0x8000, -0x10000, 0};
    for (size_t k = 0; k < sizeof(rates) / sizeof(rates[0]); ++k) {
        SetMoviePreferredRate(movie, rates[k]);
        printf(", %lx", (long)GetMoviePreferredRate(movie));
        SetMovieTimeValue(movie, 300);
        StartMovie(movie);
        printf(" started %lx base %lx", (long)GetMovieRate(movie), (long)GetTimeBaseRate(base));
        StopMovie(movie);
    }
    printf("\nstopped %lx, of nothing %lx", (long)GetMovieRate(movie), (long)GetMoviePreferredRate(NULL));
    printf(" err %d\n", GetMoviesError());
    SetMoviePreferredRate(movie, fixed1);

    printf("preroll %d", PrerollMovie(movie, 0, fixed1));
    printf(" backwards %d", PrerollMovie(movie, 600, -fixed1));
    printf(" past the end %d", PrerollMovie(movie, 5000, fixed1));
    printf(" before the start %d", PrerollMovie(movie, -5, fixed1));
    printf(" no rate %d", PrerollMovie(movie, 0, 0));
    printf(" no movie %d", PrerollMovie(NULL, 0, fixed1));
    printf(" time %ld rate %lx\n", (long)GetMovieTime(movie, NULL), (long)GetMovieRate(movie));

    segment("whole", movie);
    SetMovieActiveSegment(movie, 100, 200);
    segment("100 for 200", movie);
    SetMovieTimeValue(movie, 50);
    printf("before it %ld", (long)GetMovieTime(movie, NULL));
    SetMovieTimeValue(movie, 400);
    printf(" after it %ld\n", (long)GetMovieTime(movie, NULL));
    SetMovieActiveSegment(movie, 500, 400);
    segment("500 for 400", movie);
    SetMovieActiveSegment(movie, 200, 0);
    segment("200 for 0", movie);
    SetMovieActiveSegment(movie, -1, 0);
    segment("whole again", movie);
    SetMovieActiveSegment(movie, 0, 1000000);
    segment("0 for 1000000", movie);
    SetMovieActiveSegment(movie, -5, 20);
    segment("-5 for 20", movie);
    SetMovieActiveSegment(movie, 100, 60);
    ScaleMovieSegment(movie, 0, 600, 1200);
    segment("100 for 60, movie twice as long", movie);
    played_segment(movie);
    SetMovieTimeValue(movie, 140);
    Handle saved = NewHandle(0);
    Movie reopened = NULL;
    PutMovieIntoHandle(movie, saved);
    NewMovieFromHandle(&reopened, saved, newMovieActive, NULL);
    segment("reopened", reopened);
    SetMovieActiveSegment(movie, -1, -1);
    SetMovieActiveSegment(NULL, 0, 1);
    printf("no movie %d\n", GetMoviesError());

    printf("active %d", GetMovieActive(movie));
    ClearMovieChanged(movie);
    SetMovieActive(movie, false);
    printf(" err %d now %d changed %d", GetMoviesError(), GetMovieActive(movie), HasMovieChanged(movie));
    SetMovieTimeValue(movie, 0);
    StartMovie(movie);
    printf(" started %lx", (long)GetMovieRate(movie));
    StopMovie(movie);
    SetMovieActive(movie, true);
    printf(" again %d", GetMovieActive(movie));
    SetMovieActive(NULL, true);
    printf(" no movie %d\n", GetMoviesError());
    ExitMovies();
    return 0;
}
