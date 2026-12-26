// sdk: 10.6
// Alternate tracks: which track of a group is enabled when the group, the movie's language or the media
// qualities change, and when a movie is opened. Expected results are those of Mac OS X 10.7.5.
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static Movie movie;
static Track tracks[4];

static int index_of(Track track)
{
    for (int k = 0; k < 4; ++k)
        if (tracks[k] == track) return k + 1;
    return track ? 99 : 0;
}

static void show(const char *label)
{
    printf("%s:", label);
    for (int k = 0; k < 4; ++k)
        printf(" %d>%d%s", k + 1, index_of(GetTrackAlternate(tracks[k])), GetTrackEnabled(tracks[k]) ? "" : " off");
    printf("\n");
}

static void build(int a, int b, int c)
{
    int languages[4] = {a, b, c, 0};
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 4;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle h = NewHandleClear(64);
    movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    for (int k = 0; k < 4; ++k) {
        tracks[k] = NewMovieTrack(movie, 4 << 16, 4 << 16, kFullVolume);
        Media media = NewTrackMedia(tracks[k], VideoMediaType, 600, NULL, 0);
        BeginMediaEdits(media);
        AddMediaSample(media, h, 0, 64, 100, (SampleDescriptionHandle)d, 1, 0, NULL);
        EndMediaEdits(media);
        InsertMediaIntoTrack(tracks[k], 0, 0, 100, 0x10000);
        SetMediaLanguage(media, languages[k]);
    }
}

static void enable(int a, int b, int c)
{
    SetTrackEnabled(tracks[0], a);
    SetTrackEnabled(tracks[1], b);
    SetTrackEnabled(tracks[2], c);
}

static void quality(int a, int b, int c)
{
    SetMediaQuality(GetTrackMedia(tracks[0]), a);
    SetMediaQuality(GetTrackMedia(tracks[1]), b);
    SetMediaQuality(GetTrackMedia(tracks[2]), c);
}

static void reopen(long flags, const char *label)
{
    Handle h = NewHandle(0);
    PutMovieIntoHandle(movie, h);
    Movie was = movie;
    Track old[4];
    memcpy(old, tracks, sizeof(old));
    movie = NULL;
    NewMovieFromHandle(&movie, h, flags, NULL);
    for (int k = 0; k < 4; ++k) tracks[k] = GetMovieIndTrack(movie, k + 1);
    printf("%s, changed %d", label, HasMovieChanged(movie));
    show("");
    SetMovieLanguage(movie, 1);
    show("  language 1");
    DisposeMovie(movie);
    movie = was;
    memcpy(tracks, old, sizeof(old));
}

int main(void)
{
    EnterMovies();
    build(0, 0, 0);
    show("no groups");
    SetTrackAlternate(tracks[0], tracks[1]);
    show("1 with 2");
    SetTrackAlternate(tracks[1], tracks[2]);
    show("2 with 3");
    SetTrackAlternate(tracks[0], NULL);
    show("1 alone");
    SetTrackAlternate(tracks[0], tracks[0]);
    show("1 with itself");
    SetTrackAlternate(tracks[3], tracks[0]);
    show("4 with 1");
    SetTrackAlternate(tracks[0], tracks[1]);
    show("groups joined");
    SetTrackAlternate(tracks[1], NULL);
    show("2 alone");
    DisposeMovie(movie);

    build(0, 1, 2);
    SetTrackAlternate(tracks[0], tracks[1]);
    SetTrackAlternate(tracks[1], tracks[2]);
    show("languages 0 1 2");
    SetMovieLanguage(movie, 1);
    show("language 1");
    SetMovieLanguage(movie, 2);
    show("language 2");
    SetMovieLanguage(movie, 9);
    show("language 9");
    enable(1, 1, 1);
    SelectMovieAlternates(movie);
    show("all on, select");
    enable(0, 0, 0);
    SetMovieLanguage(movie, 1);
    SelectMovieAlternates(movie);
    show("all off, select");
    SetAutoTrackAlternatesEnabled(movie, false);
    enable(1, 0, 0);
    SetMovieLanguage(movie, 1);
    show("not automatic, language 1");
    DisposeMovie(movie);

    build(0, 0, 0);
    SetTrackAlternate(tracks[0], tracks[1]);
    SetTrackAlternate(tracks[1], tracks[2]);
    enable(0, 1, 1);
    SelectMovieAlternates(movie);
    show("2 and 3 on, select");
    quality(0, 0x40, 0x80);
    SelectMovieAlternates(movie);
    show("qualities without depths");
    quality(0xE0, 0xFF, 0x80);
    SelectMovieAlternates(movie);
    show("qualities 3 3 2");
    quality(0x20, 0x60, 0xBF);
    SelectMovieAlternates(movie);
    show("qualities 0 1 2");
    quality(0xC1, 0xC1, 0x20);
    SelectMovieAlternates(movie);
    show("only 3 plays at 32 bits");
    DisposeMovie(movie);

    build(2, 0, 1);
    SetTrackAlternate(tracks[0], tracks[1]);
    SetTrackAlternate(tracks[1], tracks[2]);
    show("languages 2 0 1");
    enable(1, 0, 0);
    reopen(newMovieActive, "reopened");
    reopen(newMovieActive | newMovieDontAutoAlternates, "reopened without alternates");
    enable(0, 0, 0);
    reopen(newMovieActive, "reopened all off");
    DisposeMovie(movie);
    return 0;
}
