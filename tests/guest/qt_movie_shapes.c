// sdk: 10.6
// Regions of a movie and its tracks: own, in the movie and on screen, with clips, matrices, tracks in front of each
// other, tracks that have ended or are switched off, and the movie box and points that follow from them.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static Movie movie;
static Track a, b;
static GWorldPtr world;

static Track add_video(int w, int h, int frames, int gray)
{
    Track track = NewMovieTrack(movie, w << 16, h << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 10, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = w;
    (*d)->height = h;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle frame = NewHandleClear(w * h * 4);
    memset(*frame, gray, w * h * 4);
    BeginMediaEdits(media);
    AddMediaSample(media, frame, 0, w * h * 4, frames * 10, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames * 10, fixed1);
    DisposeHandle(frame);
    DisposeHandle((Handle)d);
    return track;
}

static void region(const char *what, RgnHandle r)
{
    if (!r) {
        printf("  %s none", what);
        return;
    }
    Rect box;
    GetRegionBounds(r, &box);
    if (EmptyRgn(r)) printf("  %s empty", what);
    else printf("  %s %d,%d,%d,%d%s", what, box.left, box.top, box.right, box.bottom, IsRegionRectangular(r) ? "" : "+");
    DisposeRgn(r);
}

static void shapes(const char *what)
{
    printf("%s\n  first:", what);
    region("own", GetTrackBoundsRgn(a));
    region("in movie", GetTrackMovieBoundsRgn(a));
    region("on screen", GetTrackDisplayBoundsRgn(a));
    printf("\n  second:");
    region("own", GetTrackBoundsRgn(b));
    region("in movie", GetTrackMovieBoundsRgn(b));
    region("on screen", GetTrackDisplayBoundsRgn(b));
    printf("\n  movie:");
    region("own", GetMovieBoundsRgn(movie));
    region("on screen", GetMovieDisplayBoundsRgn(movie));
    Rect box, natural;
    GetMovieBox(movie, &box);
    GetMovieNaturalBoundsRect(movie, &natural);
    printf("  box %d,%d,%d,%d natural %d,%d,%d,%d\n", box.left, box.top, box.right, box.bottom, natural.left, natural.top, natural.right, natural.bottom);
    printf("  hits:");
    for (int v = 1; v < 90; v += 11) {
        printf(" ");
        for (int h = 1; h < 110; h += 11) {
            Point p = {v, h};
            printf("%d", PtInMovie(movie, p) + 2 * PtInTrack(a, p) + 4 * PtInTrack(b, p));
        }
    }
    printf("\n  drawn:");
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    SetGWorld(world, NULL);
    Rect all = {0, 0, 200, 200};
    EraseRect(&all);
    SetGWorld(port, device);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    MoviesTask(movie, 0);
    PixMapHandle pixels = GetGWorldPixMap(world);
    for (int v = 1; v < 90; v += 11) {
        printf(" ");
        for (int h = 1; h < 110; h += 11) {
            int gray = ((unsigned char *)GetPixBaseAddr(pixels))[v * GetPixRowBytes(pixels) + 4 * h + 1];
            printf("%c", gray == 0x40 ? 'a' : gray == 0xc0 ? 'b' : gray == 0xff ? '.' : gray ? '?' : '0');
        }
    }
    printf("\n");
}

static RgnHandle rect_region(int l, int t, int r, int bottom)
{
    RgnHandle rgn = NewRgn();
    SetRectRgn(rgn, l, t, r, bottom);
    return rgn;
}

int main(void)
{
    EnterMovies();
    movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Rect bounds = {0, 0, 200, 200};
    QTNewGWorld(&world, k32ARGBPixelFormat, &bounds, NULL, NULL, 0);
    SetMovieGWorld(movie, world, GetGWorldDevice(world));
    a = add_video(40, 30, 4, 0x40);
    b = add_video(20, 20, 2, 0xc0);
    shapes("two tracks");
    MatrixRecord m;
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, 5 << 16, 6 << 16);
    SetTrackMatrix(a, &m);
    shapes("first moved");
    SetIdentityMatrix(&m);
    ScaleMatrix(&m, 2 << 16, 2 << 16, 0, 0);
    TranslateMatrix(&m, 10 << 16, 0);
    SetMovieMatrix(movie, &m);
    shapes("movie doubled and moved");
    SetTrackLayer(a, -1);
    shapes("first in front");
    SetTrackLayer(a, 0);
    SetMovieTimeValue(movie, 1800);
    shapes("second has ended");
    region("segment of both", GetMovieSegmentDisplayBoundsRgn(movie, 0, 600));
    region("late segment", GetMovieSegmentDisplayBoundsRgn(movie, 1500, 300));
    region("segment of nothing", GetMovieSegmentDisplayBoundsRgn(movie, 5000, 300));
    region("track segment", GetTrackSegmentDisplayBoundsRgn(b, 900, 600));
    region("late track segment", GetTrackSegmentDisplayBoundsRgn(b, 1500, 300));
    printf("\n");
    SetMovieTimeValue(movie, 2400);
    shapes("at the end");
    SetMovieTimeValue(movie, 0);
    SetTrackEnabled(b, false);
    shapes("second switched off");
    SetTrackEnabled(b, true);

    RgnHandle r = rect_region(2, 3, 30, 12);
    SetTrackClipRgn(a, r);
    shapes("first clipped");
    SetTrackClipRgn(a, NULL);
    SetMovieClipRgn(movie, r);
    shapes("movie clipped");
    SetMovieClipRgn(movie, NULL);
    SetMovieDisplayClipRgn(movie, r);
    shapes("screen clipped");
    SetMovieDisplayClipRgn(movie, NULL);
    SetTrackClipRgn(b, r);
    Rect half = {0, 0, 36, 45};
    SetMovieBox(movie, &half);
    shapes("second clipped, box set");
    SetMovieMatrix(movie, NULL);
    SetTrackClipRgn(a, r);
    SetMovieBox(movie, &half);
    shapes("both clipped, box set");
    GetMovieMatrix(movie, &m);
    printf("matrix %.3f %.3f %.2f %.2f\n", m.matrix[0][0] / 65536.0, m.matrix[1][1] / 65536.0, m.matrix[2][0] / 65536.0, m.matrix[2][1] / 65536.0);
    DisposeRgn(r);
    SetTrackClipRgn(a, NULL);
    SetTrackClipRgn(b, NULL);
    SetMovieMatrix(movie, NULL);
    SetIdentityMatrix(&m);
    SetTrackMatrix(a, &m);
    TranslateMatrix(&m, 60 << 16, 40 << 16);
    SetTrackMatrix(b, &m);
    shapes("apart");
    SetTrackDimensions(b, 0, 0);
    shapes("second without size");
    DisposeMovieTrack(b);
    b = a;
    shapes("one track");
    DisposeMovie(movie);
    DisposeGWorld(world);
    return 0;
}
