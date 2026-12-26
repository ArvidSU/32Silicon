// sdk: 10.6
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>
#include <unistd.h>
#include "qt_decls.h"

extern short GetMovieVolume(Movie theMovie);

@interface NSMovie (Classic)
- (id)initWithURL:(NSURL *)url byReference:(BOOL)byRef;
@end

@interface BrowserMovieView : NSMovieView {
    int starts;
}
- (int)starts;
@end

@implementation BrowserMovieView
- (void)start:(id)sender
{
    ++starts;
    [super start:sender];
}

- (int)starts { return starts; }
@end

static void put16(FILE *f, int v)
{
    fputc(v & 255, f);
    fputc((v >> 8) & 255, f);
}

static void put32(FILE *f, long v)
{
    put16(f, (int)(v & 0xffff));
    put16(f, (int)((v >> 16) & 0xffff));
}

static void write_wave(const char *path)
{
    enum { RATE = 22050 };
    FILE *f = fopen(path, "wb");
    fwrite("RIFF", 1, 4, f);
    put32(f, 36 + RATE * 2);
    fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16);
    put16(f, 1);
    put16(f, 1);
    put32(f, RATE);
    put32(f, RATE * 2);
    put16(f, 2);
    put16(f, 16);
    fwrite("data", 1, 4, f);
    put32(f, RATE * 2);
    for (int k = 0; k < RATE; ++k) put16(f, (int)lround(8000 * sin(2 * M_PI * 440 * k / RATE)));
    fclose(f);
}

static void spin(double seconds)
{
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:seconds]];
}

static double seconds(Movie m) { return (double)GetMovieTime(m, NULL) / GetMovieTimeScale(m); }

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    EnterMovies();
    NSString *dir = [NSString stringWithUTF8String:getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/"];
    NSString *wave = [dir stringByAppendingPathComponent:@"nsmovieview-tone.wav"];
    write_wave([wave fileSystemRepresentation]);

    NSMovieView *view = [[NSMovieView alloc] initWithFrame:NSMakeRect(0, 0, 200, 116)];
    printf("defaults: movie %d, controller %d, rate %.2f, volume %.2f, muted %d, loop %lu, selection only %d, "
           "editable %d, playing %d\n",
           [view movie] != nil, [view isControllerVisible], [view rate], [view volume], [view isMuted],
           (unsigned long)[view loopMode], [view playsSelectionOnly], [view isEditable], [view isPlaying]);

    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 300, 300, 200)
                                                   styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    NSMovie *sound = [[NSMovie alloc] initWithURL:[NSURL fileURLWithPath:wave] byReference:YES];
    [view setMovie:sound];
    [sound release];
    Movie m = (Movie)[[view movie] QTMovie];
    printf("view keeps the movie %d, controller %d", m && GetMovieTrackCount(m) == 1, [view movieController] != NULL);
    [[window contentView] addSubview:view];
    printf(" in a window %d\n", [view movieController] != NULL);

    [view gotoBeginning:nil];
    [view start:nil];
    printf("started: playing %d\n", [view isPlaying]);
    spin(0.3);
    double played = seconds(m);
    printf("advances while the run loop runs %d\n", played > 0.1 && played < 0.9);
    [view stop:nil];
    double stopped = seconds(m);
    spin(0.2);
    printf("stopped: playing %d, holds still %d\n", [view isPlaying], fabs(seconds(m) - stopped) < 0.01);

    SetMovieTimeValue(m, (TimeValue)(0.8 * GetMovieTimeScale(m)));
    [view start:nil];
    spin(0.6);
    printf("normal mode at the end: playing %d, at the end %d\n", [view isPlaying],
           GetMovieTime(m, NULL) == GetMovieDuration(m));

    [view setLoopMode:NSQTMovieLoopingPlayback];
    SetMovieTimeValue(m, (TimeValue)(0.8 * GetMovieTimeScale(m)));
    [view start:nil];
    spin(0.6);
    printf("looping: playing %d, wrapped %d\n", [view isPlaying], seconds(m) < 0.75);
    [view stop:nil];
    [view setLoopMode:NSQTMovieNormalPlayback];

    [view setVolume:0.5];
    printf("volume %.2f, movie volume %d\n", [view volume], GetMovieVolume(m));
    [view setMuted:YES];
    printf("muted %d, movie volume %d, volume %.2f\n", [view isMuted], GetMovieVolume(m), [view volume]);
    [view setMuted:NO];
    printf("unmuted movie volume %d\n", GetMovieVolume(m));
    [view setMuted:YES];
    [view setVolume:0.25];
    printf("volume set while muted: muted %d, movie volume %d, volume %.2f\n", [view isMuted], GetMovieVolume(m),
           [view volume]);
    [view setMuted:NO];
    printf("unmuted again: movie volume %d, volume %.2f\n", GetMovieVolume(m), [view volume]);

    [view setRate:2];
    [view gotoBeginning:nil];
    [view start:nil];
    printf("rate %.2f, movie rate %d\n", [view rate], (int)(GetMovieRate(m) >> 16));
    [view stop:nil];
    [view setRate:1];

    static const unsigned char colors[2][4] = {{0xFF, 0xFF, 0, 0}, {0xFF, 0, 0, 0xFF}};
    Movie picture = qt_color_movie(4, 2, colors, 2, 1);
    NSMovie *frames = [[NSMovie alloc] initWithMovie:(id)picture];
    [view setMovie:frames];
    [frames release];
    NSRect r = [view movieRect];
    printf("movie rect with controller %.0f %.0f %.0f %.0f\n", r.origin.x, r.origin.y, r.size.width, r.size.height);
    NSSize one = [view sizeForMagnification:1], two = [view sizeForMagnification:2];
    printf("sizes for magnification 1: %.0fx%.0f, 2: %.0fx%.0f\n", one.width, one.height, two.width, two.height);
    [view resizeWithMagnification:2];
    printf("resized frame %.0fx%.0f\n", [view frame].size.width, [view frame].size.height);
    [view showController:NO adjustingSize:YES];
    r = [view movieRect];
    printf("controller hidden %d, frame %.0fx%.0f, movie rect %.0f %.0f %.0f %.0f\n", [view isControllerVisible],
           [view frame].size.width, [view frame].size.height, r.origin.x, r.origin.y, r.size.width, r.size.height);
    [view setEditable:YES];
    [view setPlaysSelectionOnly:YES];
    printf("editable %d, selection only %d\n", [view isEditable], [view playsSelectionOnly]);

    BrowserMovieView *browser = [[BrowserMovieView alloc] initWithFrame:NSMakeRect(0, 0, 100, 60)];
    sound = [[NSMovie alloc] initWithURL:[NSURL fileURLWithPath:wave] byReference:YES];
    [browser setMovie:sound];
    [sound release];
    [browser gotoBeginning:nil];
    [browser start:nil];
    printf("subclass: starts %d, playing %d\n", [browser starts], [browser isPlaying]);
    [browser stop:nil];
    [browser release];

    [view setVolume:0.25];
    [view setMuted:YES];
    [view setLoopMode:NSQTMovieLoopingBackAndForthPlayback];
    [view setRate:2];
    [view setEditable:NO];
    NSMovieView *back[2] = {
        [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:view]],
        [NSUnarchiver unarchiveObjectWithData:[NSArchiver archivedDataWithRootObject:view]],
    };
    for (int k = 0; k < 2; ++k) {
        Movie copied = (Movie)[[back[k] movie] QTMovie];
        printf("unarchived: movie %d, controller %d, rate %.2f, volume %.2f, muted %d, loop %lu, selection only %d, "
               "editable %d\n",
               copied && copied != picture ? (int)GetMovieDuration(copied) : -1, [back[k] isControllerVisible],
               [back[k] rate], [back[k] volume], [back[k] isMuted], (unsigned long)[back[k] loopMode],
               [back[k] playsSelectionOnly], [back[k] isEditable]);
    }
    unlink([wave fileSystemRepresentation]);
    ExitMovies();
    [pool release];
    return 0;
}
