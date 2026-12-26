#include <stdio.h>
#include <string.h>
#include "qt_decls.h"

static Handle filled(long size, int value)
{
    Handle h = NewHandle(size);
    memset(*h, value, (size_t)size);
    return h;
}

static ImageDescriptionHandle raw_description(void)
{
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 4;
    (*d)->height = 2;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    return d;
}

int main(void)
{
    printf("enter %d\n", EnterMovies());
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    printf("movie active %d scale %ld duration %ld tracks %ld\n", GetMovieActive(movie), (long)GetMovieTimeScale(movie),
           (long)GetMovieDuration(movie), GetMovieTrackCount(movie));

    Track video = NewMovieTrack(movie, 320 << 16, 240 << 16, 0);
    Fixed width = 0, height = 0;
    GetTrackDimensions(video, &width, &height);
    printf("video id %ld tracks %ld size %ld %ld\n", GetTrackID(video), GetMovieTrackCount(movie), (long)(width >> 16),
           (long)(height >> 16));
    Media frames = NewTrackMedia(video, VideoMediaType, 30, NULL, 0);
    printf("video scale %ld\n", (long)GetMediaTimeScale(frames));

    ImageDescriptionHandle description = raw_description();
    TimeValue at = -1;
    printf("begin %d\n", BeginMediaEdits(frames));
    OSErr err = AddMediaSample(frames, filled(32, 1), 0, 32, 1, (SampleDescriptionHandle)description, 1, 0, &at);
    printf("sample 1 err %d at %ld\n", err, (long)at);
    AddMediaSample(frames, filled(32, 2), 0, 32, 1, (SampleDescriptionHandle)description, 1, mediaSampleNotSync, &at);
    printf("sample 2 at %ld\n", (long)at);
    AddMediaSample(frames, filled(32, 3), 0, 32, 2, (SampleDescriptionHandle)description, 1, 0, &at);
    printf("sample 3 at %ld\n", (long)at);
    printf("end %d\n", EndMediaEdits(frames));
    printf("samples %ld duration %ld\n", GetMediaSampleCount(frames), (long)GetMediaDuration(frames));
    printf("insert %d\n", InsertMediaIntoTrack(video, 0, 0, 4, 0x10000));
    printf("track duration %ld movie duration %ld\n", (long)GetTrackDuration(video), (long)GetMovieDuration(movie));

    Handle out = NewHandle(0);
    long size = 0, count = 0;
    TimeValue sample_time = 0, sample_duration = 0;
    short flags = -1;
    err = GetMediaSample(frames, out, 0, &size, 2, &sample_time, &sample_duration, NULL, NULL, 1, &count, &flags);
    printf("get sample %d size %ld time %ld duration %ld count %ld flags %d byte %d\n", err, size, (long)sample_time,
           (long)sample_duration, count, flags, (*out)[0]);
    long number = 0;
    MediaTimeToSampleNum(frames, 3, &number, &sample_time, &sample_duration);
    printf("time 3 is sample %ld at %ld lasting %ld\n", number, (long)sample_time, (long)sample_duration);
    TimeValue interesting = -1, interesting_duration = -1;
    GetMediaNextInterestingTime(frames, nextTimeSyncSample, 0, 0x10000, &interesting, &interesting_duration);
    printf("next sync %ld lasting %ld\n", (long)interesting, (long)interesting_duration);

    Track sound = NewMovieTrack(movie, 0, 0, 0x100);
    Media audio = NewTrackMedia(sound, SoundMediaType, 22050, NULL, 0);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = 'twos';
    (*sd)->numChannels = 1;
    (*sd)->sampleSize = 16;
    (*sd)->sampleRate = (UnsignedFixed)22050 << 16;
    BeginMediaEdits(audio);
    err = AddMediaSample(audio, filled(44100, 0), 0, 44100, 1, (SampleDescriptionHandle)sd, 22050, 0, &at);
    EndMediaEdits(audio);
    printf("sound err %d at %ld samples %ld duration %ld\n", err, (long)at, GetMediaSampleCount(audio),
           (long)GetMediaDuration(audio));
    InsertMediaIntoTrack(sound, 0, 0, 22050, 0x10000);
    printf("sound id %ld track duration %ld movie duration %ld\n", GetTrackID(sound), (long)GetTrackDuration(sound),
           (long)GetMovieDuration(movie));

    printf("by type %d, by characteristic %d, no second %d\n",
           GetMovieIndTrackType(movie, 1, SoundMediaType, movieTrackMediaType) == sound,
           GetMovieIndTrackType(movie, 1, VisualMediaCharacteristic, movieTrackCharacteristic) == video,
           GetMovieIndTrackType(movie, 2, SoundMediaType, movieTrackMediaType) == NULL);
    printf("index 2 %d, media of video %d\n", GetMovieIndTrack(movie, 2) == sound, GetTrackMedia(video) == frames);

    long added = 0;
    err = AddTrackReference(video, sound, 'sync', &added);
    printf("reference %d index %ld count %ld same %d\n", err, added, GetTrackReferenceCount(video, 'sync'),
           GetTrackReference(video, 'sync', 1) == sound);
    printf("delete reference %d count %ld\n", DeleteTrackReference(video, 'sync', 1), GetTrackReferenceCount(video, 'sync'));

    printf("delete segment %d duration %ld\n", DeleteTrackSegment(video, 0, 40), (long)GetTrackDuration(video));
    printf("scale segment %d duration %ld movie %ld\n", ScaleTrackSegment(video, 0, 40, 80), (long)GetTrackDuration(video),
           (long)GetMovieDuration(movie));

    SetMovieSelection(movie, 60, 300);
    TimeValue selection = 0, selection_duration = 0;
    GetMovieSelection(movie, &selection, &selection_duration);
    printf("selection %ld %ld\n", (long)selection, (long)selection_duration);

    UserData ud = GetMovieUserData(movie);
    Handle text = NewHandle(5);
    memcpy(*text, "hello", 5);
    err = AddUserData(ud, text, 'note');
    char buffer[6] = {0};
    printf("user data %d count %d\n", err, CountUserDataType(ud, 'note'));
    printf("item %d text %s\n", GetUserDataItem(ud, buffer, 5, 'note', 1), buffer);
    printf("remove %d count %d\n", RemoveUserData(ud, 'note', 1), CountUserDataType(ud, 'note'));

    MatrixRecord matrix;
    Rect from = {0, 0, 10, 10}, to = {0, 0, 20, 40};
    SetIdentityMatrix(&matrix);
    printf("identity %lx %lx %lx\n", (unsigned long)matrix.matrix[0][0], (unsigned long)matrix.matrix[1][1],
           (unsigned long)matrix.matrix[2][2]);
    RectMatrix(&matrix, &from, &to);
    printf("rect matrix %lx %lx %lx\n", (unsigned long)matrix.matrix[0][0], (unsigned long)matrix.matrix[1][1],
           (unsigned long)matrix.matrix[2][2]);
    Rect box;
    GetMovieBox(movie, &box);
    printf("movie box %d %d %d %d\n", box.top, box.left, box.bottom, box.right);

    DisposeMovie(movie);
    ExitMovies();
    printf("done\n");
    return 0;
}
