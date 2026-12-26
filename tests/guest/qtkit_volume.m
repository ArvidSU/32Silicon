// sdk: 10.6
// Volume and mute as QTMovie, QTTrack, NSMovieView and the movie controller set them, against what the movie
// itself says. Expected results are those of Mac OS X 10.7.5.
#import <Cocoa/Cocoa.h>
#import <QTKit/QTKit.h>
#include <QuickTime/QuickTime.h>
#include <stdio.h>
#include "qt_memory.h"

static Movie sound_movie(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Media media = NewTrackMedia(track, SoundMediaType, 22050, NULL, 0);
    SoundDescriptionHandle d = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*d)->descSize = sizeof(SoundDescription);
    (*d)->dataFormat = 'twos';
    (*d)->numChannels = 2;
    (*d)->sampleSize = 16;
    (*d)->sampleRate = 22050 << 16;
    Handle h = NewHandleClear(4 * 2205);
    BeginMediaEdits(media);
    AddMediaSample(media, h, 0, 4 * 2205, 1, (SampleDescriptionHandle)d, 2205, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 2205, 0x10000);
    return movie;
}

static void show(const char *label, QTMovie *q)
{
    Movie movie = [q quickTimeMovie];
    Float32 gain = -9;
    Boolean mute = 9;
    GetMovieAudioGain(movie, &gain, 0);
    GetMovieAudioMute(movie, &mute, 0);
    printf("%s: volume %.3f muted %d attributes %.3f %d, movie %d gain %.3f mute %d\n", label, [q volume], [q muted],
           [[q attributeForKey:QTMovieVolumeAttribute] floatValue], [[q attributeForKey:QTMovieMutedAttribute] boolValue],
           GetMovieVolume(movie), gain, mute);
}

static void show_preferred(const char *label, QTMovie *q)
{
    printf("%s: preferred volume %.3f muted %d, movie %d\n", label,
           [[q attributeForKey:QTMoviePreferredVolumeAttribute] floatValue],
           [[q attributeForKey:QTMoviePreferredMutedAttribute] boolValue], GetMoviePreferredVolume([q quickTimeMovie]));
}

static void show_track(const char *label, QTTrack *t)
{
    Track track = [t quickTimeTrack];
    Float32 gain = -9;
    GetTrackAudioGain(track, &gain, 0);
    printf("%s: volume %.3f attribute %.3f, track %d gain %.3f\n", label, [t volume],
           [[t attributeForKey:QTTrackVolumeAttribute] floatValue], GetTrackVolume(track), gain);
}

static void show_view(const char *label, NSMovieView *view, Movie movie)
{
    printf("%s: view %.3f muted %d, movie %d\n", label, [view volume], [view isMuted], GetMovieVolume(movie));
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    EnterMovies();
    Movie movie = sound_movie();
    QTMovie *q = [QTMovie movieWithQuickTimeMovie:movie disposeWhenDone:NO error:NULL];
    show("new", q);
    [q setVolume:.3];
    show("volume .3", q);
    [q setMuted:YES];
    show("muted", q);
    [q setVolume:.5];
    show("volume .5 while muted", q);
    [q setMuted:NO];
    show("not muted", q);
    [q setVolume:3];
    show("volume 3", q);
    [q setVolume:-.25];
    show("volume -.25", q);
    SetMovieVolume(movie, -96);
    show("SetMovieVolume -96", q);
    SetMovieAudioGain(movie, .7, 0);
    show("SetMovieAudioGain .7", q);
    [q setAttribute:[NSNumber numberWithFloat:.2] forKey:QTMovieVolumeAttribute];
    [q setAttribute:[NSNumber numberWithBool:NO] forKey:QTMovieMutedAttribute];
    show("attributes", q);
    show_preferred("preferred", q);
    SetMoviePreferredVolume(movie, -64);
    show_preferred("negative preferred", q);

    MovieController controller = [q quickTimeMovieController];
    MCDoAction(controller, mcActionSetVolume, (void *)64);
    show("controller 64", q);
    MCDoAction(controller, mcActionSetVolume, (void *)-64L);
    show("controller -64", q);
    short volume = 9;
    MCDoAction(controller, mcActionGetVolume, &volume);
    printf("controller says %d\n", volume);

    QTTrack *t = [[q tracks] objectAtIndex:0];
    show_track("track", t);
    [t setVolume:.3];
    show_track("track .3", t);
    [t setVolume:-.5];
    show_track("track -.5", t);
    SetTrackVolume([t quickTimeTrack], 64);
    show_track("SetTrackVolume 64", t);
    [t setAttribute:[NSNumber numberWithFloat:.1] forKey:QTTrackVolumeAttribute];
    show_track("track attribute", t);

    NSMovie *n = [[[NSMovie alloc] initWithMovie:movie] autorelease];
    NSMovieView *view = [[[NSMovieView alloc] initWithFrame:NSMakeRect(0, 0, 40, 40)] autorelease];
    show_view("empty view", view, movie);
    [view setMovie:n];
    show_view("view of a movie that prefers -64", view, movie);
    SetMoviePreferredVolume(movie, 256);
    [view setMovie:nil];
    [view setMovie:n];
    show_view("view of a movie that prefers 256", view, movie);
    [view setVolume:.4];
    show_view("view .4", view, movie);
    [view setMuted:YES];
    show_view("view muted", view, movie);
    [view setVolume:.6];
    show_view("view .6 while muted", view, movie);
    [view setMuted:NO];
    show_view("view not muted", view, movie);
    [view setMovie:nil];
    [view setVolume:.7];
    [view setMovie:n];
    show_view("view .7 before the movie", view, movie);
    [view setMovie:nil];
    [pool release];
    return 0;
}
