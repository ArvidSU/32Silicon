// sdk: 10.6
// Editing whole movies: empty segments, inserting, deleting, copying, clearing and adding selections, copying
// settings and user data, cloning tracks, and user data as handles.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static Movie new_movie(int frames, int with_sound)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 16 << 16, 8 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 16;
    (*d)->height = 8;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    for (int k = 0; k < frames; ++k) {
        Handle frame = NewHandleClear(16 * 8 * 4);
        AddMediaSample(media, frame, 0, 16 * 8 * 4, 100, (SampleDescriptionHandle)d, 1, 0, NULL);
        DisposeHandle(frame);
    }
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames * 100, fixed1);
    DisposeHandle((Handle)d);
    if (!with_sound) return movie;
    track = NewMovieTrack(movie, 0, 0, 0x80);
    media = NewTrackMedia(track, SoundMediaType, 6000, NULL, 0);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = 'twos';
    (*sd)->numChannels = 1;
    (*sd)->sampleSize = 16;
    (*sd)->sampleRate = (UnsignedFixed)6000 << 16;
    Handle data = NewHandleClear(frames * 2000);
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, frames * 2000, 1, (SampleDescriptionHandle)sd, frames * 1000, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames * 1000, fixed1);
    DisposeHandle(data);
    DisposeHandle((Handle)sd);
    return movie;
}

static void show(const char *what, Movie movie)
{
    TimeValue at, length;
    GetMovieSelection(movie, &at, &length);
    printf("%s: duration %ld selection %ld+%ld time %ld", what, (long)GetMovieDuration(movie), (long)at, (long)length, (long)GetMovieTime(movie, NULL));
    for (int k = 1; k <= GetMovieTrackCount(movie); ++k) {
        Track t = GetMovieIndTrack(movie, k);
        printf(" | %ld:", (long)GetTrackDuration(t));
        TimeValue where = 0, next, span;
        for (int n = 0; n < 12; ++n) {
            GetTrackNextInterestingTime(t, nextTimeTrackEdit | (n ? 0 : nextTimeEdgeOK), where, fixed1, &next, &span);
            if (next < 0) break;
            printf(" %ld=%ld", (long)next, (long)TrackTimeToMediaTime(next, t));
            where = next;
        }
    }
    printf("\n");
}

static void segments(void)
{
    Movie movie = new_movie(6, 1), other = new_movie(2, 0);
    show("start", movie);
    printf("empty segment %d\n", InsertEmptyMovieSegment(movie, 200, 50));
    show("gap", movie);
    printf("at the end %d\n", InsertEmptyMovieSegment(movie, GetMovieDuration(movie), 70));
    show("gap at the end", movie);
    printf("past the end %d\n", InsertEmptyMovieSegment(movie, 5000, 70));
    show("gap past the end", movie);
    Track v = GetMovieIndTrack(movie, 1);
    printf("empty track segment %d\n", InsertEmptyTrackSegment(v, 0, 30));
    show("track gap", movie);
    printf("delete %d\n", DeleteMovieSegment(movie, 100, 200));
    show("deleted", movie);
    printf("delete past the end %d nothing %d negative %d\n", DeleteMovieSegment(movie, 100000, 10), DeleteMovieSegment(movie, 10, 0), DeleteMovieSegment(movie, -5, 10));
    show("still", movie);
    printf("insert %d\n", InsertMovieSegment(other, movie, 0, 200, 50));
    show("inserted", movie);
    show("source", other);
    printf("insert part at the end %d\n", InsertMovieSegment(other, movie, 100, 50, GetMovieDuration(movie)));
    show("inserted at the end", movie);
    printf("into itself %d\n", InsertMovieSegment(other, other, 0, 100, 200));
    show("doubled", other);
    DisposeMovie(movie);
    DisposeMovie(other);
}

static void selections(void)
{
    Movie movie = new_movie(6, 1), other = new_movie(2, 0);
    SetMovieSelection(movie, 100, 200);
    SetMovieTimeValue(movie, 400);
    Movie copy = CopyMovieSelection(movie);
    printf("copy made %d err %d changed %d\n", copy != NULL, GetMoviesError(), HasMovieChanged(movie));
    show("copy", copy);
    show("after copying", movie);
    ClearMovieChanged(movie);
    AddMovieSelection(movie, other);
    printf("added err %d changed %d\n", GetMoviesError(), HasMovieChanged(movie));
    show("added", movie);
    ClearMovieSelection(movie);
    printf("cleared err %d\n", GetMoviesError());
    show("cleared", movie);
    SetMovieSelection(movie, 50, 0);
    Movie nothing = CopyMovieSelection(movie);
    printf("empty selection copied %d err %d duration %ld\n", nothing != NULL, GetMoviesError(), nothing ? (long)GetMovieDuration(nothing) : -1);
    ClearMovieSelection(movie);
    show("nothing cleared", movie);
    AddMovieSelection(movie, copy);
    printf("added at a point err %d\n", GetMoviesError());
    show("added at a point", movie);
    PasteMovieSelection(movie, copy);
    show("pasted", movie);
    Movie cut = CutMovieSelection(movie);
    show("cut", movie);
    show("cut out", cut);
    printf("put on scrap %d\n", PutMovieOnScrap(cut, 0));
    Movie scrap = NewMovieFromScrap(newMovieActive);
    printf("from scrap %d err %d\n", scrap != NULL, GetMoviesError());
    if (scrap) {
        show("scrap", scrap);
        DisposeMovie(scrap);
    }
    if (nothing) DisposeMovie(nothing);
    DisposeMovie(cut);
    DisposeMovie(copy);
    DisposeMovie(other);
    DisposeMovie(movie);
}

static void ends(void)
{
    Movie movie = new_movie(6, 1);
    Track v = GetMovieIndTrack(movie, 1), s = GetMovieIndTrack(movie, 2);
    printf("empty at the end of a track %d past it %d\n", InsertEmptyTrackSegment(v, 600, 50), InsertEmptyTrackSegment(v, 900, 50));
    show("unchanged", movie);
    InsertEmptyTrackSegment(v, 300, 100);
    show("gap", movie);
    printf("delete behind the gap %d\n", DeleteTrackSegment(v, 400, 300));
    show("gap at the end", movie);
    SetMovieTimeValue(movie, 500);
    DeleteMovieSegment(movie, 100, 100);
    show("time behind a deleted part", movie);
    SetMovieTimeValue(movie, 150);
    DeleteMovieSegment(movie, 100, 100);
    show("time in a deleted part", movie);
    InsertEmptyMovieSegment(movie, 0, 40);
    show("time behind a gap", movie);
    printf("delete all sound %d\n", DeleteTrackSegment(s, 40, 400));
    show("only a gap left", movie);
    DeleteMovieSegment(movie, 0, 1000);
    show("nothing left", movie);
    DisposeMovie(movie);

    movie = new_movie(6, 1);
    v = GetMovieIndTrack(movie, 1);
    ScaleTrackSegment(v, 0, 600, 300);
    SetMovieSelection(movie, 400, 100);
    SetMovieTimeValue(movie, 450);
    Movie cut = CutMovieSelection(movie);
    show("cut behind the video", movie);
    show("cut out", cut);
    PasteMovieSelection(movie, cut);
    show("pasted again", movie);
    SetMovieTimeValue(movie, 550);
    PasteMovieSelection(movie, cut);
    show("pasted over itself", movie);
    DisposeMovie(cut);
    SetMovieSelection(movie, 0, 600);
    ClearMovieSelection(movie);
    show("all cleared", movie);
    DisposeMovie(movie);

    movie = new_movie(4, 0);
    v = GetMovieIndTrack(movie, 1);
    SetMovieSelection(movie, 100, 100);
    Movie part = CopyMovieSelection(movie);
    printf("samples in the copy %ld", GetMediaSampleCount(GetTrackMedia(GetMovieIndTrack(part, 1))));
    SetMovieSelection(movie, 400, 0);
    PasteMovieSelection(movie, part);
    printf(" after pasting it back %ld", GetMediaSampleCount(GetTrackMedia(v)));
    Movie another = new_movie(2, 0);
    PasteMovieSelection(another, part);
    PasteMovieSelection(another, part);
    printf(" pasted twice elsewhere %ld\n", GetMediaSampleCount(GetTrackMedia(GetMovieIndTrack(another, 1))));
    show("pasted twice elsewhere", another);
    DisposeMovie(another);
    DisposeMovie(part);
    Track clone = NULL;
    SetTrackLayer(v, 3);
    printf("clone sharing %d", AddClonedTrackToMovie(v, movie, kQTCloneShareSamples, &clone));
    if (clone) printf(" duration %ld samples %ld layer %d", (long)GetTrackDuration(clone), GetMediaSampleCount(GetTrackMedia(clone)), GetTrackLayer(clone));
    clone = NULL;
    printf("\nclone without edits %d", AddClonedTrackToMovie(v, movie, kQTCloneShareSamples | kQTCloneDontCopyEdits, &clone));
    if (clone) printf(" duration %ld samples %ld layer %d", (long)GetTrackDuration(clone), GetMediaSampleCount(GetTrackMedia(clone)), GetTrackLayer(clone));
    printf("\n");
    DisposeMovie(movie);
}

static void text(UserData data, OSType type, const char *what)
{
    Handle h = NewHandle(0);
    printf(" %s", what);
    for (int k = 1; k <= CountUserDataType(data, type); ++k) {
        OSErr err = GetUserData(data, h, type, k);
        printf(" %d:%.*s", err, (int)GetHandleSize(h), *h);
    }
    DisposeHandle(h);
}

static void add(UserData data, OSType type, const char *what)
{
    Handle h;
    PtrToHand(what, &h, strlen(what));
    AddUserData(data, h, type);
    DisposeHandle(h);
}

static void settings(void)
{
    Movie from = new_movie(3, 1), to = new_movie(2, 1);
    MatrixRecord m;
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, 9 << 16, 4 << 16);
    SetMovieMatrix(from, &m);
    SetMovieVolume(from, 0x40);
    SetMoviePreferredVolume(from, 0x60);
    SetMoviePreferredRate(from, 0x8000);
    SetMoviePosterTime(from, 120);
    SetMoviePreviewTime(from, 10, 20);
    SetMovieSelection(from, 5, 6);
    RgnHandle r = NewRgn();
    SetRectRgn(r, 1, 1, 9, 9);
    SetMovieClipRgn(from, r);
    add(GetMovieUserData(from), 'abcd', "one");
    printf("copy settings %d", CopyMovieSettings(from, to));
    GetMovieMatrix(to, &m);
    TimeValue at, length;
    GetMovieSelection(to, &at, &length);
    RgnHandle clip = GetMovieClipRgn(to);
    printf(" matrix %ld volume %x preferred %x rate %lx poster %ld selection %ld clip %d", (long)(m.matrix[2][0] >> 16), GetMovieVolume(to), GetMoviePreferredVolume(to),
           (long)GetMoviePreferredRate(to), (long)GetMoviePosterTime(to), (long)at, clip != NULL);
    text(GetMovieUserData(to), 'abcd', "data");
    printf("\n");
    Track a = GetMovieIndTrack(from, 1), b = GetMovieIndTrack(to, 1);
    SetIdentityMatrix(&m);
    ScaleMatrix(&m, 3 << 16, 3 << 16, 0, 0);
    SetTrackMatrix(a, &m);
    SetTrackLayer(a, 5);
    SetTrackVolume(a, 0x33);
    SetTrackClipRgn(a, r);
    SetTrackDimensions(a, 32 << 16, 32 << 16);
    SetTrackEnabled(a, false);
    SetTrackUsage(a, trackUsageInMovie);
    RGBColor color = {1, 2, 3};
    MediaSetGraphicsMode(GetMediaHandler(GetTrackMedia(a)), transparent, &color);
    add(GetTrackUserData(a), 'abcd', "track");
    printf("copy track settings %d", CopyTrackSettings(a, b));
    GetTrackMatrix(b, &m);
    Fixed w, h;
    GetTrackDimensions(b, &w, &h);
    long mode = -1;
    RGBColor got = {0};
    MediaGetGraphicsMode(GetMediaHandler(GetTrackMedia(b)), &mode, &got);
    if (clip) DisposeRgn(clip);
    clip = GetTrackClipRgn(b);
    printf(" scale %ld layer %d volume %x clip %d size %ld enabled %d usage %ld mode %ld %x", (long)(m.matrix[0][0] >> 16), GetTrackLayer(b), GetTrackVolume(b), clip != NULL, (long)(w >> 16),
           GetTrackEnabled(b), GetTrackUsage(b), mode, got.green);
    text(GetTrackUserData(b), 'abcd', "data");
    printf("\n");
    if (clip) DisposeRgn(clip);
    DisposeRgn(r);
    Track clone = NULL;
    printf("clone in another movie %d", AddClonedTrackToMovie(a, to, kQTCloneShareSamples, &clone));
    printf(" made %d tracks %ld\n", clone != NULL, GetMovieTrackCount(to));
    DisposeMovie(from);
    DisposeMovie(to);
}

static void user_data(void)
{
    UserData a = NULL, b = NULL;
    printf("new user data %d", NewUserData(&a));
    printf(" %d\n", NewUserData(&b));
    add(a, 'aaaa', "a1");
    add(a, 'aaaa', "a2");
    add(a, 'bbbb', "b1");
    add(b, 'aaaa', "old");
    add(b, 'cccc', "c1");
    printf("types:");
    long type = 0;
    for (int k = 0; k < 6; ++k) {
        type = GetNextUserDataType(a, type);
        printf(" %lx", type);
        if (!type) break;
    }
    printf(" after one that is missing %lx\n", GetNextUserDataType(a, 'zzzz'));
    static const struct {
        OSType rule;
        const char *name;
    } rules[] = {{kQTCopyUserDataReplace, "replace"}, {'merg', "merge"}, {0, "none"}};
    for (int k = 0; k < 3; ++k) {
        UserData c;
        NewUserData(&c);
        add(c, 'aaaa', "old");
        add(c, 'cccc', "c1");
        printf("copy %s %d:", rules[k].name, CopyUserData(a, c, rules[k].rule));
        text(c, 'aaaa', "aaaa");
        text(c, 'bbbb', "bbbb");
        text(c, 'cccc', "cccc");
        printf("\n");
        DisposeUserData(c);
    }
    Handle flat = NewHandle(0);
    printf("into a handle %d", PutUserDataIntoHandle(a, flat));
    printf(" size %ld first %08lx\n", (long)GetHandleSize(flat), (unsigned long)EndianU32_BtoN(*(UInt32 *)*flat));
    UserData back = NULL;
    printf("from the handle %d", NewUserDataFromHandle(flat, &back));
    text(back, 'aaaa', "aaaa");
    text(back, 'bbbb', "bbbb");
    printf("\n");
    Handle broken = NewHandleClear(3);
    UserData bad = NULL;
    OSErr err = NewUserDataFromHandle(broken, &bad);
    printf("from three bytes %d %d\n", err, bad != NULL);
    Handle h = NewHandle(0);
    printf("missing index %d type %d\n", GetUserData(a, h, 'aaaa', 3), GetUserData(a, h, 'zzzz', 1));
    Handle words;
    PtrToHand("hello", &words, 5);
    printf("text %d", AddUserDataText(a, words, '\251nam', 1, langEnglish));
    printf(" %d", AddUserDataText(a, words, '\251nam', 1, langFrench));
    printf(" removed %d", RemoveUserDataText(a, '\251nam', 1, langEnglish));
    printf(" gone %d still %d", GetUserDataText(a, h, '\251nam', 1, langEnglish), GetUserDataText(a, h, '\251nam', 1, langFrench));
    printf(" size %ld again %d", (long)GetHandleSize(h), RemoveUserDataText(a, '\251nam', 1, langEnglish));
    printf(" last %d count %d\n", RemoveUserDataText(a, '\251nam', 1, langFrench), CountUserDataType(a, '\251nam'));
    Movie from = new_movie(1, 0), to = new_movie(1, 0);
    add(GetMovieUserData(from), 'mmmm', "movie");
    add(GetTrackUserData(GetMovieIndTrack(from, 1)), 'tttt', "track");
    add(GetMediaUserData(GetTrackMedia(GetMovieIndTrack(from, 1))), 'dddd', "media");
    printf("copy movie %d track %d media %d:", CopyMovieUserData(from, to, kQTCopyUserDataReplace),
           CopyTrackUserData(GetMovieIndTrack(from, 1), GetMovieIndTrack(to, 1), kQTCopyUserDataReplace),
           CopyMediaUserData(GetTrackMedia(GetMovieIndTrack(from, 1)), GetTrackMedia(GetMovieIndTrack(to, 1)), kQTCopyUserDataReplace));
    text(GetMovieUserData(to), 'mmmm', "mmmm");
    text(GetTrackUserData(GetMovieIndTrack(to, 1)), 'tttt', "tttt");
    text(GetMediaUserData(GetTrackMedia(GetMovieIndTrack(to, 1))), 'dddd', "dddd");
    printf("\n");
    DisposeMovie(from);
    DisposeMovie(to);
    DisposeUserData(back);
    DisposeUserData(a);
    DisposeUserData(b);
    DisposeHandle(flat);
    DisposeHandle(h);
    DisposeHandle(words);
    DisposeHandle(broken);
}

int main(void)
{
    EnterMovies();
    segments();
    selections();
    ends();
    settings();
    user_data();
    return 0;
}
