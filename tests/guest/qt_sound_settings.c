// sdk: 10.6
// A movie's volume, gain and mute are one setting; a track's gain follows its volume until it is set itself.
// Balance, flags, bad arguments and what a reopened movie starts with. Expected results are those of
// Mac OS X 10.7.5.
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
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

static void show(const char *label, Movie movie)
{
    Float32 gain = -9, balance = -9;
    Boolean mute = 9;
    GetMovieAudioGain(movie, &gain, 0);
    GetMovieAudioBalance(movie, &balance, 0);
    GetMovieAudioMute(movie, &mute, 0);
    printf("%s: volume %d preferred %d gain %.3f balance %.3f mute %d\n", label, GetMovieVolume(movie),
           GetMoviePreferredVolume(movie), gain, balance, mute);
}

static void show_track(const char *label, Track track)
{
    Float32 gain = -9;
    Boolean mute = 9;
    GetTrackAudioGain(track, &gain, 0);
    GetTrackAudioMute(track, &mute, 0);
    printf("%s: volume %d gain %.3f mute %d\n", label, GetTrackVolume(track), gain, mute);
}

int main(void)
{
    char label[64];
    EnterMovies();
    Movie movie = sound_movie();
    ClearMovieChanged(movie);
    show("new movie", movie);
    static const short volumes[] = {128, 0, -128, 256, 512, 768, -1, 1};
    for (size_t k = 0; k < sizeof(volumes) / sizeof(volumes[0]); ++k) {
        SetMovieVolume(movie, volumes[k]);
        sprintf(label, "volume %d err %d", volumes[k], GetMoviesError());
        show(label, movie);
    }
    SetMovieVolume(movie, 128);
    static const float balances[] = {0.5, -1, 1, 2, -3, 0};
    for (size_t k = 0; k < sizeof(balances) / sizeof(balances[0]); ++k) {
        sprintf(label, "balance %g err %ld", balances[k], (long)SetMovieAudioBalance(movie, balances[k], 0));
        show(label, movie);
    }
    static const float gains[] = {0, 0.1, 0.5, 1.5, 4, -1, 1};
    for (size_t k = 0; k < sizeof(gains) / sizeof(gains[0]); ++k) {
        sprintf(label, "gain %g err %ld", gains[k], (long)SetMovieAudioGain(movie, gains[k], 0));
        show(label, movie);
    }
    printf("mute err %ld\n", (long)SetMovieAudioMute(movie, true, 0));
    show("mute", movie);
    SetMovieAudioGain(movie, 0.25, 0);
    show("gain while mute", movie);
    SetMovieVolume(movie, 64);
    show("volume while mute", movie);
    SetMovieVolume(movie, -64);
    show("negative volume", movie);
    SetMovieAudioMute(movie, false, 0);
    show("not mute", movie);
    printf("flags: balance %ld gain %ld mute %ld\n", (long)SetMovieAudioBalance(movie, 0.25, 1),
           (long)SetMovieAudioGain(movie, 0.75, 1), (long)SetMovieAudioMute(movie, true, 1));
    printf("no movie: balance %ld gain %ld mute %ld", (long)SetMovieAudioBalance(NULL, 0, 0),
           (long)SetMovieAudioGain(NULL, 1, 0), (long)SetMovieAudioMute(NULL, true, 0));
    SetMovieVolume(NULL, 1);
    printf(" volume %d\n", GetMoviesError());
    printf("no output: balance %ld gain %ld\n", (long)GetMovieAudioBalance(movie, NULL, 0),
           (long)GetMovieAudioGain(movie, NULL, 0));
    show("after bad calls", movie);
    printf("changed %d\n", HasMovieChanged(movie));

    Track track = GetMovieIndTrack(movie, 1);
    SetMovieVolume(movie, 256);
    show_track("new track", track);
    static const short track_volumes[] = {128, 0, -128, 64, 200};
    for (size_t k = 0; k < sizeof(track_volumes) / sizeof(track_volumes[0]); ++k) {
        SetTrackVolume(track, track_volumes[k]);
        sprintf(label, "track volume %d", track_volumes[k]);
        show_track(label, track);
    }
    printf("track gain err %ld\n", (long)SetTrackAudioGain(track, 0.7, 0));
    show_track("track gain", track);
    SetTrackVolume(track, 64);
    show_track("track volume after gain", track);
    SetTrackAudioGain(track, -1, 0);
    show_track("negative track gain", track);
    printf("track mute err %ld\n", (long)SetTrackAudioMute(track, true, 0));
    show_track("track mute", track);
    show("movie unaffected", movie);

    SetMoviePreferredVolume(movie, 85);
    SetTrackVolume(track, 112);
    Handle h = NewHandle(0);
    PutMovieIntoHandle(movie, h);
    Movie reopened = NULL;
    NewMovieFromHandle(&reopened, h, newMovieActive, NULL);
    show("reopened", reopened);
    show_track("reopened track", GetMovieIndTrack(reopened, 1));
    SetMoviePreferredVolume(movie, -85);
    PutMovieIntoHandle(movie, h);
    NewMovieFromHandle(&reopened, h, newMovieActive, NULL);
    show("reopened with a negative preferred volume", reopened);
    ExitMovies();
    return 0;
}
