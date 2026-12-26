#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include "qt_decls.h"

static const unsigned char colors[3][4] = {{0xFF, 0xFF, 0, 0}, {0xFF, 0, 0xFF, 0}, {0xFF, 0, 0, 0xFF}};

static int is(GWorldPtr gw, int which)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    const unsigned char *p = (const unsigned char *)GetPixBaseAddr(pm) + GetPixRowBytes(pm) + 2 * 4;
    return !memcmp(p + 1, colors[which] + 1, 3);
}

static double now(void)
{
    struct timeval t;
    gettimeofday(&t, NULL);
    return t.tv_sec + t.tv_usec / 1e6;
}

int main(void)
{
    EnterMovies();
    Movie movie = qt_color_movie(4, 2, colors, 3, 30);
    Rect r = {0, 0, 2, 4};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    SetMovieGWorld(movie, gw, NULL);

    SetMovieTimeValue(movie, 0);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    printf("start shows first %d\n", is(gw, 0));

    GoToEndOfMovie(movie);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    printf("end shows last %d at duration %d\n", is(gw, 2), GetMovieTime(movie, NULL) == GetMovieDuration(movie));

    GoToBeginningOfMovie(movie);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    double start = now();
    StartMovie(movie);
    while (!IsMovieDone(movie) && now() - start < 3) {
        MoviesTask(movie, 0);
        usleep(5000);
    }
    MoviesTask(movie, 0);
    printf("after playing to the end shows last %d\n", is(gw, 2));
    StopMovie(movie);

    SetMovieTimeValue(movie, GetMovieDuration(movie) - 1);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    printf("just before the end shows last %d\n", is(gw, 2));
    DisposeMovie(movie);
    ExitMovies();
    return 0;
}
