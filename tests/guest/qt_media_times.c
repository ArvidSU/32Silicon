// sdk: 10.6
// Decode and display times, sample tables and sample-table edits (docs/specs/quicktime-rest.md,
// Phase 6). Expected results come from documentation only:
// - Movies.h (10.6 SDK) header comments: MediaContainsDisplayOffsets ("True, if the media is valid
//   and contains at least one sample with a nonzero display offset"), SampleNumToMediaDecodeTime,
//   SampleNumToMediaDisplayTime, MediaDecodeTimeToSampleNum and MediaDisplayTimeToSampleNum ("or zero
//   if it is not found"), GetMediaNextInterestingDecodeTime/DisplayTime ("takes the same flags as
//   GetMediaNextInterestingTime"; "sets this value to -1"), ExtendMediaDecodeDurationToDisplayEndTime
//   ("extending the last sample's decode duration as necessary"; mediaChanged), GetMediaDataSizeTime64,
//   GetMediaDisplayEndTime ("the sum of the display time and decode duration of the sample with the
//   greatest display time"), the QTSampleTable functions ("The first sample's number is 1"; "Returns 0
//   if the sample table is NULL, or if the sample number is out of range"; "the next sample number
//   after startSampleNum at which any of the requested attributes changes ... set to zero"; "Pass 0
//   to insert without removing samples"; "No durations will be scaled to a value less than 1"), the
//   kQTSampleTablePropertyID_* comments ("Read-only"), AddSampleTableToMedia (sample numbers from 1;
//   kQTMediaDoesNotSupportDisplayOffsetsErr, kQTDisplayTimeAlreadyInUseErr, kQTDisplayTimeTooEarlyErr),
//   CopyMediaMutableSampleTable ("The returned time may differ ... if the time you specified falls in
//   the middle of a sample"), QTSampleTableCopySampleDescription ("The index will be zero if the
//   sample description did not come directly from a media").
// - Inside Macintosh: QuickTime, GetMediaNextInterestingTime (nextTimeEdgeOK accepts a time equal to
//   the start; a negative rate searches backward).
// - QuickTimeErrors.h: kQTPropertyNotSupportedErr -2195, kQTPropertyReadOnlyErr -2191,
//   kQTPropertyBadValueSizeErr -2184, kQTMediaDoesNotSupportDisplayOffsetsErr -9460,
//   kQTDisplayTimeAlreadyInUseErr -9462, kQTDisplayTimeTooEarlyErr -9463.
// - Decisions in docs/specs/quicktime-rest.md: video media supports display offsets and sound media
//   does not; GetMediaDataSizeTime64 counts the samples whose display interval meets the segment.
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static ImageDescriptionHandle raw_description(short width)
{
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->dataRefIndex = 1;
    (*d)->width = width;
    (*d)->height = 2;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    return d;
}

static Media video_media(Movie movie, Handle dataRef, OSType dataRefType)
{
    Track track = NewMovieTrack(movie, 2 << 16, 2 << 16, 0);
    return NewTrackMedia(track, VideoMediaType, 600, dataRef, dataRefType);
}

static void sample_times(const char *label, Media m, SInt64 n)
{
    TimeValue64 dt = -7, dd = -7, st = -7, sd = -7;
    SampleNumToMediaDecodeTime(m, n, &dt, &dd);
    SampleNumToMediaDisplayTime(m, n, &st, &sd);
    printf("%s sample %lld decode %lld+%lld display %lld+%lld\n", label, n, dt, dd, st, sd);
}

static void decode_to_sample(const char *label, Media m, TimeValue64 t)
{
    SInt64 n = -7;
    TimeValue64 at = -7, dur = -7;
    MediaDecodeTimeToSampleNum(m, t, &n, &at, &dur);
    if (n > 0) printf("%s decode %lld: sample %lld at %lld lasting %lld\n", label, t, n, at, dur);
    else printf("%s decode %lld: sample %lld\n", label, t, n);
}

static void display_to_sample(const char *label, Media m, TimeValue64 t)
{
    SInt64 n = -7;
    TimeValue64 at = -7, dur = -7;
    MediaDisplayTimeToSampleNum(m, t, &n, &at, &dur);
    if (n > 0) printf("%s display %lld: sample %lld at %lld lasting %lld\n", label, t, n, at, dur);
    else printf("%s display %lld: sample %lld\n", label, t, n);
}

static void next_decode(const char *label, Media m, short flags, TimeValue64 t, Fixed rate)
{
    TimeValue64 at = -7, dur = -7;
    GetMediaNextInterestingDecodeTime(m, flags, t, rate, &at, &dur);
    if (at >= 0) printf("%s next decode from %lld: %lld lasting %lld\n", label, t, at, dur);
    else printf("%s next decode from %lld: %lld\n", label, t, at);
}

static void next_display(const char *label, Media m, short flags, TimeValue64 t, Fixed rate)
{
    TimeValue64 at = -7, dur = -7;
    GetMediaNextInterestingDisplayTime(m, flags, t, rate, &at, &dur);
    if (at >= 0) printf("%s next display from %lld: %lld lasting %lld\n", label, t, at, dur);
    else printf("%s next display from %lld: %lld\n", label, t, at);
}

static void data_size(const char *label, Media m, TimeValue64 start, TimeValue64 duration)
{
    SInt64 size = -7;
    OSErr err = GetMediaDataSizeTime64(m, start, duration, &size);
    printf("%s data size %lld+%lld: err %d size %lld\n", label, start, duration, err, size);
}

static void plain_media(Movie movie)
{
    static UInt8 bytes[100];
    ImageDescriptionHandle d = raw_description(2);
    Media m = video_media(movie, NULL, 0);
    TimeValue64 at = -7;
    BeginMediaEdits(m);
    AddMediaSample2(m, bytes, 100, 100, 0, (SampleDescriptionHandle)d, 1, 0, &at);
    AddMediaSample2(m, bytes, 100, 200, 0, (SampleDescriptionHandle)d, 1, mediaSampleNotSync, &at);
    AddMediaSample2(m, bytes, 100, 300, 0, (SampleDescriptionHandle)d, 1, mediaSampleNotSync, &at);
    EndMediaEdits(m);
    printf("plain offsets %d null media %d\n", MediaContainsDisplayOffsets(m), MediaContainsDisplayOffsets(NULL));
    sample_times("plain", m, 2);
    sample_times("plain", m, 3);
    decode_to_sample("plain", m, 250);
    decode_to_sample("plain", m, 599);
    display_to_sample("plain", m, 0);
    next_decode("plain sample", m, nextTimeMediaSample, 0, fixed1);
    next_decode("plain sample edge", m, nextTimeMediaSample | nextTimeEdgeOK, 0, fixed1);
    next_decode("plain sync", m, nextTimeSyncSample, 50, fixed1);
    next_decode("plain sync back", m, nextTimeSyncSample, 250, -fixed1);
    data_size("plain", m, 0, 600);
    data_size("plain", m, 100, 200);
    Boolean changed = 7;
    OSErr err = ExtendMediaDecodeDurationToDisplayEndTime(m, &changed);
    printf("plain extend err %d changed %d decode duration %lld\n", err, changed, GetMediaDecodeDuration(m));
}

static void reordered_media(Movie movie)
{
    static UInt8 bytes[40];
    ImageDescriptionHandle d = raw_description(2);
    Media m = video_media(movie, NULL, 0);
    TimeValue64 at = -7;
    BeginMediaEdits(m);
    OSErr e1 = AddMediaSample2(m, bytes, 40, 100, 100, (SampleDescriptionHandle)d, 1, 0, &at);
    printf("I err %d at %lld\n", e1, at);
    OSErr e2 = AddMediaSample2(m, bytes, 20, 100, 200, (SampleDescriptionHandle)d, 1,
                               mediaSampleNotSync | mediaSampleEarlierDisplayTimesAllowed, &at);
    printf("P err %d at %lld\n", e2, at);
    OSErr e3 = AddMediaSample2(m, bytes, 10, 100, 0, (SampleDescriptionHandle)d, 1, mediaSampleNotSync, &at);
    printf("B err %d at %lld\n", e3, at);
    EndMediaEdits(m);
    printf("reordered offsets %d decode duration %lld display %lld..%lld\n", MediaContainsDisplayOffsets(m),
           GetMediaDecodeDuration(m), GetMediaDisplayStartTime(m), GetMediaDisplayEndTime(m));
    sample_times("reordered", m, 1);
    sample_times("reordered", m, 2);
    sample_times("reordered", m, 3);
    decode_to_sample("reordered", m, 150);
    display_to_sample("reordered", m, 250);
    display_to_sample("reordered", m, 350);
    display_to_sample("reordered", m, 100);
    next_decode("reordered sample", m, nextTimeMediaSample, 0, fixed1);
    next_decode("reordered sample edge", m, nextTimeMediaSample | nextTimeEdgeOK, 0, fixed1);
    next_decode("reordered sync", m, nextTimeSyncSample, 50, fixed1);
    next_display("reordered sample", m, nextTimeMediaSample, 100, fixed1);
    next_display("reordered sample edge", m, nextTimeMediaSample | nextTimeEdgeOK, 100, fixed1);
    next_display("reordered sync back", m, nextTimeSyncSample, 350, -fixed1);
    data_size("reordered", m, 100, 300);
    data_size("reordered", m, 200, 100);
    data_size("reordered", m, 300, 100);
    Boolean changed = 7;
    OSErr err = ExtendMediaDecodeDurationToDisplayEndTime(m, &changed);
    printf("reordered extend err %d changed %d decode duration %lld display end %lld\n", err, changed,
           GetMediaDecodeDuration(m), GetMediaDisplayEndTime(m));
    sample_times("extended", m, 3);
    changed = 7;
    err = ExtendMediaDecodeDurationToDisplayEndTime(m, &changed);
    printf("again extend err %d changed %d\n", err, changed);
}

static void print_table(const char *label, QTSampleTableRef st)
{
    SInt64 n = QTSampleTableGetNumberOfSamples(st);
    printf("%s: %lld samples, scale %ld\n", label, n, (long)QTSampleTableGetTimeScale(st));
    for (SInt64 k = 1; k <= n; ++k) {
        printf("  %lld: offset %lld size %lu decode %lld display offset %lld flags %lx\n", k,
               QTSampleTableGetDataOffset(st, k), (unsigned long)QTSampleTableGetDataSizePerSample(st, k),
               QTSampleTableGetDecodeDuration(st, k), QTSampleTableGetDisplayOffset(st, k),
               (unsigned long)QTSampleTableGetSampleFlags(st, k));
    }
}

static SInt64 next_change(QTSampleTableRef st, SInt64 from, QTSampleTableAttribute mask)
{
    SInt64 out = -7;
    OSStatus err = QTSampleTableGetNextAttributeChange(st, from, mask, &out);
    return err ? -1000 + err : out;
}

static TimeValue64 table_property(QTSampleTableRef st, QTPropertyID id)
{
    TimeValue64 v = -7;
    ByteCount used = 0;
    OSStatus err = QTSampleTableGetProperty(st, kQTPropertyClass_SampleTable, id, sizeof(v), &v, &used);
    return err ? err : (used == sizeof(v) ? v : -9);
}

static QTMutableSampleTableRef sample_tables(QTSampleDescriptionID *id1_out, QTSampleDescriptionID *id2_out)
{
    QTMutableSampleTableRef st = NULL;
    OSStatus err = QTSampleTableCreateMutable(NULL, 600, NULL, &st);
    printf("create err %ld table %d\n", (long)err, st != NULL);
    if (!st) return NULL;
    printf("empty: %lld samples, scale %ld\n", QTSampleTableGetNumberOfSamples(st),
           (long)QTSampleTableGetTimeScale(st));
    ImageDescriptionHandle d1 = raw_description(2), d2 = raw_description(4);
    QTSampleDescriptionID id1 = 0, id2 = 0;
    OSStatus e1 = QTSampleTableAddSampleDescription(st, (SampleDescriptionHandle)d1, 0, &id1);
    OSStatus e2 = QTSampleTableAddSampleDescription(st, (SampleDescriptionHandle)d2, 0, &id2);
    printf("descriptions err %ld %ld ids nonzero %d distinct %d\n", (long)e1, (long)e2, id1 != 0 && id2 != 0,
           id1 != id2);
    DisposeHandle((Handle)d2);
    SInt64 first = -7;
    err = QTSampleTableAddSampleReferences(st, 0, 16, 100, 0, 2, 0, id1, &first);
    printf("add 2 err %ld first %lld\n", (long)err, first);
    err = QTSampleTableAddSampleReferences(st, 40, 16, 200, 0, 1, mediaSampleNotSync, id1, &first);
    printf("add 1 err %ld first %lld\n", (long)err, first);
    err = QTSampleTableAddSampleReferences(st, 56, 16, 200, 0, 1, mediaSampleNotSync, id2, &first);
    printf("add 1 err %ld first %lld\n", (long)err, first);
    print_table("table", st);
    printf("description ids %d %d %d %d\n", QTSampleTableGetSampleDescriptionID(st, 1) == id1,
           QTSampleTableGetSampleDescriptionID(st, 3) == id1, QTSampleTableGetSampleDescriptionID(st, 4) == id2,
           (int)QTSampleTableGetSampleDescriptionID(st, 5));
    printf("out of range: offset %lld size %lu duration %lld; null table: %lld samples offset %lld scale %ld\n",
           QTSampleTableGetDataOffset(st, 5), (unsigned long)QTSampleTableGetDataSizePerSample(st, 0),
           QTSampleTableGetDecodeDuration(st, 9), QTSampleTableGetNumberOfSamples(NULL),
           QTSampleTableGetDataOffset(NULL, 1), (long)QTSampleTableGetTimeScale(NULL));
    printf("changes: duration %lld description %lld discontiguous %lld any %lld flags from 3 %lld\n",
           next_change(st, 1, kQTSampleTableAttribute_DecodeDurationChange),
           next_change(st, 1, kQTSampleTableAttribute_SampleDescriptionIDChange),
           next_change(st, 1, kQTSampleTableAttribute_DiscontiguousData), next_change(st, 1, kQTSampleTableAnyAttributeChange),
           next_change(st, 3, kQTSampleTableAttribute_SampleFlagsChange));
    printf("properties: total %lld min offset %lld max offset %lld\n",
           table_property(st, kQTSampleTablePropertyID_TotalDecodeDuration),
           table_property(st, kQTSampleTablePropertyID_MinDisplayOffset),
           table_property(st, kQTSampleTablePropertyID_MaxDisplayOffset));
    QTPropertyValueType type = 0;
    ByteCount size = 0;
    UInt32 flags = 0;
    err = QTSampleTableGetPropertyInfo(st, kQTPropertyClass_SampleTable, kQTSampleTablePropertyID_TotalDecodeDuration,
                                       &type, &size, &flags);
    printf("info err %ld size %lu can get %d can set %d\n", (long)err, (unsigned long)size,
           (flags & kComponentPropertyFlagCanGetNow) != 0, (flags & kComponentPropertyFlagCanSetNow) != 0);
    TimeValue64 v = 5;
    UInt32 small = 0;
    ByteCount used = 0;
    printf("set read-only %ld unknown %ld small buffer %ld\n",
           (long)QTSampleTableSetProperty(st, kQTPropertyClass_SampleTable, kQTSampleTablePropertyID_TotalDecodeDuration,
                                          sizeof(v), &v),
           (long)QTSampleTableGetProperty(st, kQTPropertyClass_SampleTable, 'zzzz', sizeof(v), &v, &used),
           (long)QTSampleTableGetProperty(st, kQTPropertyClass_SampleTable, kQTSampleTablePropertyID_TotalDecodeDuration,
                                          sizeof(small), &small, &used));
    long index = -7;
    SampleDescriptionHandle copy = NULL;
    err = QTSampleTableCopySampleDescription(st, id2, &index, &copy);
    printf("copy description err %ld index %ld width %d\n", (long)err, index,
           copy ? (*(ImageDescriptionHandle)copy)->width : -1);
    if (copy) DisposeHandle((Handle)copy);
    printf("retain same %d\n", QTSampleTableRetain(st) == st);
    QTSampleTableRelease(st);
    printf("type id nonzero %d\n", QTSampleTableGetTypeID() != 0);
    *id1_out = id1;
    *id2_out = id2;
    return st;
}

static void table_edits(QTSampleTableRef st)
{
    QTMutableSampleTableRef copy = NULL;
    OSStatus err = QTSampleTableCreateMutableCopy(NULL, st, NULL, &copy);
    printf("mutable copy err %ld samples %lld\n", (long)err, QTSampleTableGetNumberOfSamples(copy));
    if (copy) QTSampleTableRelease(copy);
    copy = NULL;
    err = QTSampleTableCreateMutable(NULL, 600, NULL, &copy);
    if (!copy) return;
    err = QTSampleTableReplaceRange(copy, 1, 0, st, 1, 4);
    printf("fill err %ld samples %lld\n", (long)err, QTSampleTableGetNumberOfSamples(copy));
    err = QTSampleTableReplaceRange(copy, 2, 2, NULL, 0, 0);
    printf("delete 2-3 err %ld\n", (long)err);
    print_table("after delete", copy);
    printf("original still %lld samples\n", QTSampleTableGetNumberOfSamples(st));
    err = QTSampleTableReplaceRange(copy, 2, 0, st, 3, 2);
    printf("insert err %ld\n", (long)err);
    print_table("after insert", copy);
    printf("inserted descriptions differ %d\n",
           QTSampleTableGetSampleDescriptionID(copy, 2) != QTSampleTableGetSampleDescriptionID(copy, 3));
    err = QTSampleTableSetTimeScale(copy, 300);
    printf("rescale err %ld\n", (long)err);
    print_table("rescaled", copy);
    err = QTSampleTableSetTimeScale(copy, 1);
    printf("rescale to 1 err %ld durations %lld %lld\n", (long)err, QTSampleTableGetDecodeDuration(copy, 1),
           QTSampleTableGetDecodeDuration(copy, 2));
    QTSampleTableRelease(copy);
}

static void media_tables(Movie movie, QTSampleTableRef st)
{
    Handle data = NewHandle(72);
    for (int k = 0; k < 72; ++k) (*data)[k] = (char)k;
    Handle ref = NewHandle(sizeof(Handle));
    *(Handle *)*ref = data;
    Media m = video_media(movie, ref, HandleDataHandlerSubType);
    TimeValue64 at = -7;
    BeginMediaEdits(m);
    OSErr err = AddSampleTableToMedia(m, st, 2, 2, &at);
    printf("add table err %d at %lld", err, at);
    err = AddSampleTableToMedia(m, st, 4, 1, &at);
    printf(" none %d past the end %d\n", AddSampleTableToMedia(m, st, 1, 0, NULL), AddSampleTableToMedia(m, st, 4, 2, NULL));
    EndMediaEdits(m);
    printf("add more err %d at %lld samples %ld decode duration %lld descriptions %ld\n", err, at,
           GetMediaSampleCount(m), GetMediaDecodeDuration(m), GetMediaSampleDescriptionCount(m));
    UInt8 bytes[64];
    memset(bytes, 0xEE, sizeof(bytes));
    ByteCount size = 0;
    TimeValue64 when = -7, dur = -7, offset = -7;
    ItemCount index = 0, count = 0;
    MediaSampleFlags flags = 0;
    err = GetMediaSample2(m, bytes, sizeof(bytes), &size, 150, &when, &dur, &offset, NULL, &index, 1, &count, &flags);
    printf("sample at 150 err %d size %lu at %lld lasting %lld offset %lld description %lu flags %lx first byte %d\n",
           err, (unsigned long)size, when, dur, offset, (unsigned long)index, (unsigned long)flags, bytes[0]);
    err = GetMediaSample2(m, bytes, sizeof(bytes), &size, 400, &when, &dur, &offset, NULL, &index, 1, &count, &flags);
    printf("sample at 400 err %d size %lu at %lld description %lu first byte %d\n", err, (unsigned long)size, when,
           (unsigned long)index, bytes[0]);

    QTMutableSampleTableRef out = NULL;
    TimeValue64 start = -7;
    OSErr e = CopyMediaMutableSampleTable(m, 150, &start, 2, 0, &out);
    printf("copy media table err %d start %lld\n", e, start);
    if (out) {
        print_table("from media", out);
        long index1 = -7, index2 = -7;
        SampleDescriptionHandle h = NULL;
        QTSampleTableCopySampleDescription(out, QTSampleTableGetSampleDescriptionID(out, 1), &index1, &h);
        if (h) DisposeHandle((Handle)h);
        h = NULL;
        QTSampleTableCopySampleDescription(out, QTSampleTableGetSampleDescriptionID(out, 2), &index2, &h);
        printf("media description indexes %ld %ld width %d\n", index1, index2,
               h ? (*(ImageDescriptionHandle)h)->width : -1);
        if (h) DisposeHandle((Handle)h);
        QTSampleTableRelease(out);
    }
}

static void display_errors(Movie movie)
{
    static UInt8 bytes[16];
    ImageDescriptionHandle d = raw_description(2);

    Track sound_track = NewMovieTrack(movie, 0, 0, 0x100);
    Media sound = NewTrackMedia(sound_track, SoundMediaType, 8000, NULL, 0);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = 'twos';
    (*sd)->dataRefIndex = 1;
    (*sd)->numChannels = 1;
    (*sd)->sampleSize = 16;
    (*sd)->sampleRate = (UnsignedFixed)8000 << 16;
    QTMutableSampleTableRef st = NULL;
    QTSampleDescriptionID id = 0;
    QTSampleTableCreateMutable(NULL, 8000, NULL, &st);
    QTSampleTableAddSampleDescription(st, (SampleDescriptionHandle)sd, 0, &id);
    QTSampleTableAddSampleReferences(st, 0, 2, 1, 10, 4, 0, id, NULL);
    printf("sound display offsets err %d\n", AddSampleTableToMedia(sound, st, 1, 4, NULL));
    QTSampleTableRelease(st);

    static const TimeValue64 first_offset[] = {100, 200};
    static const char *const labels[] = {"display time in use", "earlier display time"};
    for (int k = 0; k < 2; ++k) {
        Media m = video_media(movie, NULL, 0);
        BeginMediaEdits(m);
        AddMediaSample2(m, bytes, 16, 100, first_offset[k], (SampleDescriptionHandle)d, 1, 0, NULL);
        st = NULL;
        QTSampleTableCreateMutable(NULL, 600, NULL, &st);
        QTSampleTableAddSampleDescription(st, (SampleDescriptionHandle)d, 0, &id);
        QTSampleTableAddSampleReferences(st, 0, 16, 100, 0, 1, mediaSampleNotSync, id, NULL);
        TimeValue64 at = -7;
        OSErr err = AddSampleTableToMedia(m, st, 1, 1, &at);
        EndMediaEdits(m);
        printf("%s err %d at %lld samples %ld\n", labels[k], err, at, GetMediaSampleCount(m));
        sample_times(labels[k], m, 1);
        sample_times(labels[k], m, 2);
        QTSampleTableRelease(st);
    }
}

static void interesting_times(Movie movie)
{
    static const struct {
        const char *name;
        long flags;
        Fixed rate;
    } kinds[] = {
        {"samples", nextTimeMediaSample, fixed1},
        {"samples back", nextTimeMediaSample, -fixed1},
        {"samples edge", nextTimeMediaSample | nextTimeEdgeOK, fixed1},
        {"samples back edge", nextTimeMediaSample | nextTimeEdgeOK, -fixed1},
        {"sync", nextTimeSyncSample, fixed1},
        {"sync back", nextTimeSyncSample, -fixed1},
        {"steps", nextTimeStep, fixed1},
        {"steps back", nextTimeStep, -fixed1},
        {"track edits", nextTimeTrackEdit, fixed1},
        {"track edits back", nextTimeTrackEdit, -fixed1},
    };
    static const TimeValue times[] = {-1, 0, 150, 200, 250, 300, 500, 600, 650, 700, 900, 901};
    static UInt8 bytes[16];
    ImageDescriptionHandle d = raw_description(2);
    Media m = video_media(movie, NULL, 0);
    BeginMediaEdits(m);
    for (int k = 0; k < 6; ++k)
        AddMediaSample2(m, bytes, 16, 100, 0, (SampleDescriptionHandle)d, 1, k % 3 ? mediaSampleNotSync : 0, NULL);
    EndMediaEdits(m);
    Track track = GetMediaTrack(m);
    InsertMediaIntoTrack(track, 200, 50, 300, fixed1);
    InsertMediaIntoTrack(track, 600, 200, 300, fixed1);
    OSType type = VideoMediaType;
    for (unsigned k = 0; k < sizeof(kinds) / sizeof(*kinds); ++k) {
        printf("movie %s:", kinds[k].name);
        for (unsigned i = 0; i < sizeof(times) / sizeof(*times); ++i) {
            TimeValue at = -7, dur = -7;
            GetMovieNextInterestingTime(movie, kinds[k].flags, 1, &type, times[i], kinds[k].rate, &at, &dur);
            OSErr err = GetMoviesError();
            if (err) printf(" %ld:err %d", (long)times[i], err);
            else printf(" %ld:%ld+%ld", (long)times[i], (long)at, (long)dur);
        }
        printf("\n");
        if (kinds[k].flags & nextTimeSyncSample) continue;
        printf("track %s:", kinds[k].name);
        for (unsigned i = 0; i < sizeof(times) / sizeof(*times); ++i) {
            TimeValue at = -7, dur = -7;
            GetTrackNextInterestingTime(track, kinds[k].flags, times[i], kinds[k].rate, &at, &dur);
            printf(" %ld:%ld+%ld", (long)times[i], (long)at, (long)dur);
        }
        printf("\n");
    }
    SetMovieActiveSegment(movie, 250, 200);
    TimeValue at = -7, dur = -7, back = -7, back_dur = -7;
    GetMovieNextInterestingTime(movie, nextTimeMediaSample, 1, &type, 0, fixed1, &at, &dur);
    GetMovieNextInterestingTime(movie, nextTimeMediaSample, 1, &type, 900, -fixed1, &back, &back_dur);
    printf("active segment first %ld+%ld last %ld+%ld", (long)at, (long)dur, (long)back, (long)back_dur);
    GetMovieNextInterestingTime(movie, (short)(nextTimeMediaSample | nextTimeIgnoreActiveSegment), 1, &type, 0, fixed1,
                                &at, &dur);
    printf(" ignored %ld+%ld\n", (long)at, (long)dur);
    static OSType found[] = {VisualMediaCharacteristic, AudioMediaCharacteristic, SoundMediaType};
    for (int k = 0; k < 3; ++k) {
        at = dur = -7;
        GetMovieNextInterestingTime(movie, (short)(nextTimeMediaSample | nextTimeIgnoreActiveSegment), 1, &found[k], 0, fixed1,
                                    &at, &dur);
        printf("%s %ld+%ld%s", k ? "" : "by kind:", (long)at, (long)dur, k < 2 ? "," : "\n");
    }
    printf("sample outside an edit session %d", AddMediaSample2(m, bytes, 16, 100, 0, (SampleDescriptionHandle)d, 1, 0, NULL));
    printf(" error %d", GetMoviesError());
    printf(" then %d\n", GetMoviesError());
    GetMovieIndTrack(movie, 5);
    printf("no such track index %d", GetMoviesError());
    GetMovieTrack(movie, 77);
    printf(" id %d\n", GetMoviesError());
}

int main(void)
{
    EnterMovies();
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    plain_media(movie);
    reordered_media(movie);
    QTSampleDescriptionID id1 = 0, id2 = 0;
    QTMutableSampleTableRef st = sample_tables(&id1, &id2);
    if (st) {
        table_edits(st);
        media_tables(movie, st);
        QTSampleTableRelease(st);
    }
    display_errors(movie);
    DisposeMovie(movie);
    movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    interesting_times(movie);
    DisposeMovie(movie);
    printf("done\n");
    return 0;
}
