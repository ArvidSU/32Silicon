#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include "qt_decls.h"
#include "audio_check.h"

static const unsigned char colors[3][4] = {{0xFF, 0xFF, 0, 0}, {0xFF, 0, 0xFF, 0}, {0xFF, 0, 0, 0xFF}};

static int is(const unsigned char *p, int which) { return !memcmp(p + 1, colors[which] + 1, 3); }

static unsigned char *at(GWorldPtr gw, int row, int column)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    return (unsigned char *)GetPixBaseAddr(pm) + row * GetPixRowBytes(pm) + column * 4;
}

static double now(void)
{
    struct timeval t;
    gettimeofday(&t, NULL);
    return t.tv_sec + t.tv_usec / 1e6;
}

static void show(Movie movie, TimeValue t)
{
    SetMovieTimeValue(movie, t);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    EnterMovies();
    Movie movie = qt_color_movie(4, 2, colors, 3, 30);
    Rect small = {0, 0, 2, 4}, big = {0, 0, 8, 16};
    GWorldPtr gw = NULL, scaled = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &small, NULL, NULL, 0);
    QTNewGWorld(&scaled, k32ARGBPixelFormat, &big, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    LockPixels(GetGWorldPixMap(scaled));
    SetMovieGWorld(movie, gw, NULL);
    show(movie, 0);
    printf("frame at 0 red %d\n", is(at(gw, 1, 2), 0));
    show(movie, 25);
    printf("frame at 25 green %d\n", is(at(gw, 1, 2), 1));
    show(movie, 45);
    printf("frame at 45 blue %d\n", is(at(gw, 1, 2), 2));
    SetMovieGWorld(movie, scaled, NULL);
    SetMovieBox(movie, &big);
    show(movie, 25);
    printf("scaled box green %d\n", is(at(scaled, 4, 8), 1));

    SetMovieGWorld(movie, gw, NULL);
    SetMovieBox(movie, &small);
    GoToBeginningOfMovie(movie);
    double start = now();
    StartMovie(movie);
    printf("start rate %lx\n", (unsigned long)GetMovieRate(movie));
    while (!IsMovieDone(movie) && now() - start < 3) {
        MoviesTask(movie, 0);
        usleep(5000);
    }
    double elapsed = now() - start;
    printf("played to end %d real time %d\n", IsMovieDone(movie) && GetMovieTime(movie, NULL) >= 60,
           elapsed >= 0.08 && elapsed <= 1.5);
    StopMovie(movie);

    int format = k32ARGBPixelFormat;
    CFNumberRef number = CFNumberCreate(NULL, kCFNumberIntType, &format);
    const void *pk[] = {kCVPixelBufferPixelFormatTypeKey}, *pv[] = {number};
    CFDictionaryRef buffer_attributes = CFDictionaryCreate(NULL, pk, pv, 1, &kCFTypeDictionaryKeyCallBacks,
                                                           &kCFTypeDictionaryValueCallBacks);
    const void *ck[] = {kQTVisualContextPixelBufferAttributesKey}, *cv[] = {buffer_attributes};
    CFDictionaryRef context_attributes = CFDictionaryCreate(NULL, ck, cv, 1, &kCFTypeDictionaryKeyCallBacks,
                                                            &kCFTypeDictionaryValueCallBacks);
    QTVisualContextRef context = NULL;
    OSStatus made = QTPixelBufferContextCreate(NULL, context_attributes, &context);
    OSStatus attached = SetMovieVisualContext(movie, context);
    show(movie, 45);
    QTVisualContextTask(context);
    Boolean fresh = QTVisualContextIsNewImageAvailable(context, NULL);
    CVImageBufferRef image = NULL;
    OSStatus copied = QTVisualContextCopyImageForTime(context, NULL, NULL, &image);
    int blue = 0;
    size_t width = 0, height = 0;
    if (image) {
        width = CVPixelBufferGetWidth(image);
        height = CVPixelBufferGetHeight(image);
        CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
        blue = is((const unsigned char *)CVPixelBufferGetBaseAddress(image), 2);
        CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
        CVBufferRelease(image);
    }
    printf("visual context %d attach %d new image %d copy %d size %zu x %zu blue %d\n", (int)made, (int)attached, fresh,
           (int)copied, width, height, blue);
    SetMovieVisualContext(movie, NULL);
    QTVisualContextRelease(context);

    Rect bounds = {0, 0, 2, 4};
    MovieController mc = NewMovieController(movie, &bounds, 0);
    MCDoAction(mc, mcActionPlay, (void *)0x10000);
    Fixed playing = GetMovieRate(movie);
    MCDoAction(mc, mcActionPlay, (void *)0);
    Fixed stopped = GetMovieRate(movie);
    TimeRecord target;
    target.value.hi = 0;
    target.value.lo = 20;
    target.scale = 600;
    target.base = NULL;
    MCDoAction(mc, mcActionGoToTime, &target);
    printf("controller play rate %lx stop rate %lx go to %ld\n", (unsigned long)playing, (unsigned long)stopped,
           (long)GetMovieTime(movie, NULL));
    DisposeMovieController(mc);
    ComponentDescription vout = {'vout', 0, 0, 0, 0};
    printf("no video output %d\n", FindNextComponent(NULL, &vout) == NULL);
    DisposeMovie(movie);

    Movie sound = qt_sine_movie();
    start = now();
    StartMovie(sound);
    while (!IsMovieDone(sound) && now() - start < 4) {
        MoviesTask(sound, 0);
        usleep(10000);
    }
    printf("sound played %d\n", IsMovieDone(sound));
    StopMovie(sound);
    DisposeMovie(sound);
    ExitMovies();
    audio_check_capture(440.0, 0.25 * 0.7071, 0);
    return 0;
}
