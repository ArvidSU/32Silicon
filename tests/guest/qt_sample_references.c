// sdk: 10.6
// Media by reference: adding samples that are already in a file or handle, reading references back, data
// references of media, sample descriptions, chunk sizes, input maps, data handlers and time scales.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>

static const char *name(OSType t)
{
    static char s[4][5];
    static int n;
    char *p = s[n++ & 3];
    sprintf(p, "%c%c%c%c", (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
    return t ? p : "none";
}

static Handle memory_ref(Handle h)
{
    Handle ref = NULL;
    PtrToHand(&h, &ref, sizeof h);
    return ref;
}

static ImageDescriptionHandle describe(int depth)
{
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 4;
    (*d)->height = 2;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = depth;
    (*d)->clutID = -1;
    return d;
}

static void one(Media media, TimeValue at, long most)
{
    long offset = -1, size = -1, index = -1, count = -1;
    TimeValue start = -1, duration = -1;
    short flags = -1;
    SampleDescriptionHandle d = (SampleDescriptionHandle)NewHandle(0);
    OSErr err = GetMediaSampleReference(media, &offset, &size, at, &start, &duration, d, &index, most, &count, &flags);
    printf("reference at %ld: %d offset %ld size %ld start %ld each %ld description %ld samples %ld flags %d depth %d\n", (long)at, err, offset, size, (long)start,
           (long)duration, index, count, flags, GetHandleSize((Handle)d) >= (Size)sizeof(ImageDescription) ? (*(ImageDescriptionHandle)d)->depth : -1);
    DisposeHandle((Handle)d);
}

static void many(Media media, TimeValue at, long most)
{
    SampleReferenceRecord r[8];
    SampleReference64Record q[8];
    memset(r, 0, sizeof r);
    memset(q, 0, sizeof q);
    TimeValue start = -1;
    long index = -1, count = -1;
    OSErr err = GetMediaSampleReferences(media, at, &start, NULL, &index, most, &count, r);
    printf("references at %ld: %d start %ld description %ld entries %ld", (long)at, err, (long)start, index, count);
    for (int k = 0; k < count && k < 8; ++k) printf(" [%ld %ld %ld x%ld %d]", r[k].dataOffset, r[k].dataSize, (long)r[k].durationPerSample, r[k].numberOfSamples, r[k].sampleFlags);
    err = GetMediaSampleReferences64(media, at, &start, NULL, &index, most, &count, q);
    printf("\n  64: %d start %ld entries %ld", err, (long)start, count);
    for (int k = 0; k < count && k < 8; ++k) printf(" [%lu %lu %ld x%lu]", (unsigned long)q[k].dataOffset.lo, q[k].dataSize, (long)q[k].durationPerSample, q[k].numberOfSamples);
    printf("\n");
}

int main(void)
{
    EnterMovies();
    Handle bytes = NewHandleClear(1000), other = NewHandleClear(100);
    Handle ref = memory_ref(bytes), ref2 = memory_ref(other);
    Movie movie = NewMovie(newMovieActive);
    Track track = NewMovieTrack(movie, 4 << 16, 2 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 600, ref, HandleDataHandlerSubType);
    ImageDescriptionHandle d = describe(32), d2 = describe(16);

    SampleReferenceRecord r[3] = {{0, 32, 100, 2, 0}, {64, 40, 50, 1, mediaSampleNotSync}, {200, 32, 100, 3, 0}};
    TimeValue at = -1;
    OSErr err = AddMediaSampleReferences(media, (SampleDescriptionHandle)d, 3, r, &at);
    printf("add %d at %ld", err, (long)at);
    SampleReference64Record q[2] = {{{0, 0}, 32, 100, 1, 0}, {{0, 0}, 16, 25, 2, 0}};
    q[0].dataOffset.lo = 400;
    q[1].dataOffset.lo = 500;
    err = AddMediaSampleReferences64(media, (SampleDescriptionHandle)d2, 2, q, &at);
    printf(" 64 %d at %ld", err, (long)at);
    err = AddMediaSampleReference(media, 900, 32, 100, (SampleDescriptionHandle)d, 1, 0, &at);
    printf(" one %d at %ld\n", err, (long)at);
    printf("duration %ld samples %ld descriptions %ld\n", (long)GetMediaDuration(media), GetMediaSampleCount(media), GetMediaSampleDescriptionCount(media));
    one(media, 0, 1);
    one(media, 0, 0);
    one(media, 120, 10);
    one(media, 210, 10);
    one(media, 560, 10);
    one(media, 900, 10);
    one(media, 5000, 1);
    many(media, 0, 8);
    many(media, 0, 2);
    many(media, 220, 8);
    many(media, 650, 8);

    short count = -1, index = -1;
    err = GetMediaDataRefCount(media, &count);
    printf("data refs %d %d", err, count);
    err = AddMediaDataRef(media, &index, ref2, HandleDataHandlerSubType);
    printf(" added %d %d", err, index);
    short again = -1;
    err = AddMediaDataRef(media, &again, ref2, HandleDataHandlerSubType);
    GetMediaDataRefCount(media, &count);
    printf(" again %d %d count %d", err, again, count);
    printf(" default %d", SetMediaDefaultDataRefIndex(media, index));
    printf(" missing %d\n", SetMediaDefaultDataRefIndex(media, 9));
    Handle got = NULL;
    OSType type = 0;
    long attributes = -1;
    err = GetMediaDataRef(media, 2, &got, &type, &attributes);
    printf("second %d %s same %d attributes %lx", err, name(type), got && !memcmp(*got, *ref2, 4), attributes);
    if (got) DisposeHandle(got);
    printf(" set attributes %d", SetMediaDataRefAttributes(media, 2, dataRefSelfReference));
    GetMediaDataRef(media, 2, &got, &type, &attributes);
    printf(" %lx", attributes);
    printf(" set back %d\n", SetMediaDataRefAttributes(media, 2, 0));
    ImageDescriptionHandle back = (ImageDescriptionHandle)NewHandle(0);
    err = BeginMediaEdits(media);
    printf("editing %d", err);
    for (int k = 0; k < 3; ++k) {
        long before[2] = {GetHandleSize(bytes), GetHandleSize(other)};
        (*(SampleDescriptionHandle)d)->dataRefIndex = k;
        err = AddMediaSample(media, bytes, 0, 32, 100, (SampleDescriptionHandle)d, 1, 0, &at);
        printf(" sample for %d: %d grown %ld %ld", k, err, (long)GetHandleSize(bytes) - before[0], (long)GetHandleSize(other) - before[1]);
    }
    printf(" end %d\n", EndMediaEdits(media));
    printf("change ref %d", SetMediaDataRef(media, 2, ref, HandleDataHandlerSubType));
    got = NULL;
    GetMediaDataRef(media, 2, &got, &type, NULL);
    printf(" now the first %d missing %d\n", got && !memcmp(*got, *ref, 4), SetMediaDataRef(media, 7, ref, HandleDataHandlerSubType));
    OSType kind = 0, maker = 0;
    Str255 title = "\p";
    GetMediaDataHandlerDescription(media, 1, &kind, title, &maker);
    printf("data handler %s %.*s %s open %d err %d", name(kind), title[0], title + 1, name(maker), GetMediaDataHandler(media, 1) != NULL, GetMoviesError());
    Handle nothing = NewHandleClear(4);
    AddMediaDataRef(media, &index, nothing, rAliasType);
    GetMediaDataHandlerDescription(media, index, &kind, title, &maker);
    printf(" %d %s %.*s %s", index, name(kind), title[0], title + 1, name(maker));
    printf(" missing %d err %d\n", GetMediaDataHandler(media, 9) != NULL, GetMoviesError());
    ComponentDescription cd = {DataHandlerType, HandleDataHandlerSubType, 0, 0, 0};
    printf("set data handler %d", SetMediaDataHandler(media, 1, (DataHandlerComponent)FindNextComponent(NULL, &cd)));
    cd.componentType = MediaHandlerType;
    cd.componentSubType = VideoMediaType;
    printf(" media handler %d\n", SetMediaHandler(media, (MediaHandlerComponent)FindNextComponent(NULL, &cd)));

    long chunk = -1;
    err = GetMediaPreferredChunkSize(media, &chunk);
    printf("chunk %d %ld", err, chunk);
    printf(" set %d", SetMediaPreferredChunkSize(media, 4096));
    GetMediaPreferredChunkSize(media, &chunk);
    printf(" %ld nothing %d", chunk, SetMediaPreferredChunkSize(media, 0));
    GetMediaPreferredChunkSize(media, &chunk);
    printf(" %ld\n", chunk);
    (*d2)->vendor = 'test';
    printf("change description %d", SetMediaSampleDescription(media, 2, (SampleDescriptionHandle)d2));
    GetMediaSampleDescription(media, 2, (SampleDescriptionHandle)back);
    printf(" vendor %s missing %d\n", name((*back)->vendor), SetMediaSampleDescription(media, 9, (SampleDescriptionHandle)d2));

    QTAtomContainer map = (QTAtomContainer)-1;
    err = GetMediaInputMap(media, &map);
    printf("input map %d %d", err, map != NULL);
    if (map && map != (QTAtomContainer)-1) {
        printf(" atoms %d", QTCountChildrenOfType(map, kParentAtomIsContainer, kTrackModifierInput));
        OSType input = kTrackModifierTypeMatrix;
        QTAtom atom;
        QTInsertChild(map, kParentAtomIsContainer, kTrackModifierInput, 1, 0, 0, NULL, &atom);
        QTInsertChild(map, atom, kTrackModifierType, 1, 0, sizeof input, &input, NULL);
        printf(" set %d", SetMediaInputMap(media, map));
        QTDisposeAtomContainer(map);
        GetMediaInputMap(media, &map);
        printf(" atoms %d", QTCountChildrenOfType(map, kParentAtomIsContainer, kTrackModifierInput));
        QTDisposeAtomContainer(map);
    }
    printf(" none %d\n", SetMediaInputMap(media, NULL));
    InsertMediaIntoTrack(track, 0, 0, GetMediaDuration(media), fixed1);
    printf("scale %ld duration %ld track %ld", (long)GetMediaTimeScale(media), (long)GetMediaDuration(media), (long)GetTrackDuration(track));
    SetMediaTimeScale(media, 300);
    printf(" then %ld duration %ld track %ld err %d", (long)GetMediaTimeScale(media), (long)GetMediaDuration(media), (long)GetTrackDuration(track), GetMoviesError());
    printf(" media at 400 %ld rate %lx\n", (long)TrackTimeToMediaTime(400, track), (long)GetTrackEditRate(track, 0));
    one(media, 210, 10);
    SetMediaTimeScale(media, 1200);
    printf("scale 1200 rate %lx at 400 %ld\n", (long)GetTrackEditRate(track, 0), (long)TrackTimeToMediaTime(400, track));
    printf("track sound settings");
    Handle settings = (Handle)-1;
    err = GetTrackSoundLocalizationSettings(track, &settings);
    printf(" %d %d", err, settings != NULL && settings != (Handle)-1);
    Handle ssp = NewHandleClear(16);
    err = SetTrackSoundLocalizationSettings(track, ssp);
    settings = NULL;
    OSErr e2 = GetTrackSoundLocalizationSettings(track, &settings);
    printf(" set %d get %d size %ld\n", err, e2, settings ? (long)GetHandleSize(settings) : -1);
    DisposeMovie(movie);
    return 0;
}
