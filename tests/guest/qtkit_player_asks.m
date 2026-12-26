// sdk: 10.6
#import <Cocoa/Cocoa.h>
#import <QTKit/QTKit.h>
#include <QuickTime/QuickTime.h>
#include <stdio.h>
#include "qt_memory.h"

@interface QTMovie (Asked)
- (BOOL)usesVisualContext;
@end
@interface QTTrack (Asked)
- (BOOL)isExcludedFromAutoSelection;
@end

static Track tracks[4];

static Movie make(void)
{
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    Handle h = NewHandleClear(64);
    Movie movie = NewMovie(newMovieActive);
    int k;
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 4;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    qt_keep_media_in_memory(movie);
    for (k = 0; k < 4; ++k) {
        Media media;
        tracks[k] = NewMovieTrack(movie, 4 << 16, 4 << 16, kFullVolume);
        media = NewTrackMedia(tracks[k], VideoMediaType, 600, NULL, 0);
        BeginMediaEdits(media);
        AddMediaSample(media, h, 0, 64, 100, (SampleDescriptionHandle)d, 1, 0, NULL);
        EndMediaEdits(media);
        InsertMediaIntoTrack(tracks[k], 0, 0, 100, 0x10000);
        SetMediaLanguage(media, k);
    }
    return movie;
}

static void excluded(const char *what, QTMovie *movie)
{
    printf("%s:", what);
    for (QTTrack *t in [movie tracks]) printf(" %d", [t isExcludedFromAutoSelection]);
    printf("\n");
}

static void context(const char *what, QTMovie *movie) { printf("%s: uses a visual context %d\n", what, [movie usesVisualContext]); }

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    QTVisualContextRef pixels = NULL;
    Movie one, two;
    QTMovie *movie, *other;
    QTMovieView *view;
    [NSApplication sharedApplication];
    EnterMovies();
    one = make();
    movie = [QTMovie movieWithQuickTimeMovie:one disposeWhenDone:YES error:NULL];
    excluded("four tracks", movie);
    SetTrackEnabled(tracks[1], false);
    excluded("the second one off", movie);
    SetTrackAlternate(tracks[0], tracks[1]);
    SetTrackAlternate(tracks[1], tracks[2]);
    excluded("three are alternates", movie);
    SetAutoTrackAlternatesEnabled(one, false);
    excluded("not chosen automatically", movie);
    SetTrackUsage(tracks[3], 0);
    excluded("a track without a use", movie);

    context("new movie", movie);
    QTPixelBufferContextCreate(NULL, NULL, &pixels);
    [movie setVisualContext:pixels];
    context("with a pixel buffer context", movie);
    [movie setVisualContext:NULL];
    context("with none", movie);
    two = make();
    other = [QTMovie movieWithQuickTimeMovie:two disposeWhenDone:YES error:NULL];
    SetMovieVisualContext(two, NULL);
    context("none, given by QuickTime's own call", other);
    SetMovieVisualContext(two, pixels);
    context("one, given by QuickTime's own call", other);
    two = make();
    other = [QTMovie movieWithQuickTimeMovie:two disposeWhenDone:YES error:NULL];
    view = [[QTMovieView alloc] initWithFrame:NSMakeRect(0, 0, 40, 40)];
    [view setMovie:other];
    context("in a view without a window", other);
    [[[[NSWindow alloc] initWithContentRect:NSMakeRect(50, 50, 40, 40) styleMask:0 backing:NSBackingStoreBuffered defer:NO] contentView] addSubview:view];
    context("in a window that is not shown", other);
    [view setMovie:nil];
    context("taken out of the view", other);
    [pool release];
    return 0;
}
