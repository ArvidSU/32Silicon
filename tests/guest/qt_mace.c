// sdk: 10.6
// MACE 3:1 and 6:1 sound tracks, built from packets and imported from AIFF-C files: durations, sound descriptions and
// every sample movie audio extraction gives, from the start and from later times. The answers are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <QuickTime/QuickTime.h>
#include <stdio.h>
#include <string.h>

enum { MAX = 40000 };

static unsigned char packets[30000];
static float samples[MAX];

static MovieAudioExtractionRef begin(Movie movie, UInt32 *channels)
{
    MovieAudioExtractionRef session = NULL;
    AudioStreamBasicDescription a;
    memset(&a, 0, sizeof(a));
    OSStatus err = MovieAudioExtractionBegin(movie, 0, &session);
    if (!err)
        err = MovieAudioExtractionGetProperty(session, kQTPropertyClass_MovieAudioExtraction_Audio,
                                              kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof(a),
                                              &a, NULL);
    printf("%.0f Hz %lu channels, ", a.mSampleRate, (unsigned long)a.mChannelsPerFrame);
    *channels = a.mChannelsPerFrame;
    a.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagsNativeEndian;
    a.mBytesPerFrame = a.mBytesPerPacket = 4 * a.mChannelsPerFrame;
    if (!err)
        err = MovieAudioExtractionSetProperty(session, kQTPropertyClass_MovieAudioExtraction_Audio,
                                              kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof(a),
                                              &a);
    if (err) printf("extraction %ld, ", (long)err);
    return err ? NULL : session;
}

static void extract(Movie movie, long from)
{
    UInt32 channels = 0, total = 0, flags = 0;
    MovieAudioExtractionRef session = begin(movie, &channels);
    if (!session) {
        printf("no session\n");
        return;
    }
    if (from) {
        TimeRecord at;
        memset(&at, 0, sizeof(at));
        at.value.lo = from;
        at.scale = 22050;
        MovieAudioExtractionSetProperty(session, kQTPropertyClass_MovieAudioExtraction_Movie,
                                        kQTMovieAudioExtractionMoviePropertyID_CurrentTime, sizeof(at), &at);
        printf("from %ld ", from);
    }
    while (!(flags & kQTMovieAudioExtractionComplete) && (total + 500) * channels <= MAX) {
        AudioBufferList list = {1, {{channels, 500 * 4 * channels, samples + total * channels}}};
        UInt32 n = 500;
        OSStatus err = MovieAudioExtractionFillBuffer(session, &n, &list, &flags);
        if (err || (!n && !flags)) {
            printf("fill %ld ", (long)err);
            break;
        }
        total += n;
    }
    unsigned long sum = 0;
    for (UInt32 i = 0; i < total * channels; ++i) sum = sum * 31 + (unsigned short)(short)(samples[i] * 32768);
    printf("%lu frames %08lx, %d %d %d\n", (unsigned long)total, sum, (short)(samples[20 * channels] * 32768),
           (short)(samples[500 * channels] * 32768), (short)(samples[total * channels - 1] * 32768));
    MovieAudioExtractionEnd(session);
}

static void description(Movie movie)
{
    Media media = GetTrackMedia(GetMovieIndTrack(movie, 1));
    SoundDescriptionV1Handle sd = (SoundDescriptionV1Handle)NewHandle(0);
    GetMediaSampleDescription(media, 1, (SampleDescriptionHandle)sd);
    SoundDescription *d = &(*sd)->desc;
    printf("media %ld at %ld, %ld bytes; description %ld bytes version %d, %d channels %d bits, compression %d packet %d, "
           "rate %lx",
           GetMediaDuration(media), GetMediaTimeScale(media), GetMediaDataSize(media, 0, GetMediaDuration(media)),
           d->descSize, d->version, d->numChannels, d->sampleSize, d->compressionID, d->packetSize, d->sampleRate);
    if (d->version == 1)
        printf(", %lu samples %lu bytes a packet, %lu a frame, %lu a sample", (*sd)->samplesPerPacket, (*sd)->bytesPerPacket,
               (*sd)->bytesPerFrame, (*sd)->bytesPerSample);
    printf("\n");
    DisposeHandle((Handle)sd);
}

static void built(OSType format, int channels, int count)
{
    int each = (format == 'MAC3' ? 2 : 1) * channels;
    Handle store = NewHandle(0), ref = NULL, data = NULL;
    PtrToHand(&store, &ref, sizeof(store));
    PtrToHand(packets, &data, count * each);
    Movie movie = NewMovie(newMovieActive);
    SetMovieTimeScale(movie, 22050);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Media media = NewTrackMedia(track, SoundMediaType, 22050, ref, HandleDataHandlerSubType);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = format;
    (*sd)->dataRefIndex = 1;
    (*sd)->numChannels = channels;
    (*sd)->sampleSize = 8;
    (*sd)->compressionID = format == 'MAC3' ? threeToOne : sixToOne;
    (*sd)->packetSize = format == 'MAC3' ? threeToOnePacketSize : sixToOnePacketSize;
    (*sd)->sampleRate = rate22050hz;
    BeginMediaEdits(media);
    int err = AddMediaSample(media, data, 0, count * each, 1, (SampleDescriptionHandle)sd, count * 6, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, GetMediaDuration(media), fixed1);
    printf("added %d, ", err);
    extract(movie, 0);
    if (count > 1000) {
        extract(movie, 6000);
        extract(movie, 6003);
        extract(movie, count * 6 - 1001);
    }
    DisposeMovie(movie);
    DisposeHandle(data);
    DisposeHandle((Handle)sd);
}

static unsigned char *put(unsigned char *p, unsigned long value, int bytes)
{
    while (bytes--) *p++ = (unsigned char)(value >> (8 * bytes));
    return p;
}

static void imported(OSType format, int channels, int count)
{
    static unsigned char file[30200];
    int size = (format == 'MAC3' ? 2 : 1) * channels * count;
    unsigned char *p = file;
    p = put(put(put(p, 'FORM', 4), 74 + size, 4), 'AIFC', 4);
    p = put(put(put(p, 'FVER', 4), 4, 4), 0xA2805140, 4);
    p = put(put(put(put(put(p, 'COMM', 4), 34, 4), channels, 2), count, 4), 8, 2);
    p = put(put(put(put(p, 0x400D, 2), 0xAC440000, 4), 0, 4), format, 4);
    p = put(p, 10, 1);
    memcpy(p, format == 'MAC3' ? "MACE 3-to-1" : "MACE 6-to-1", 11);
    p = put(put(put(put(p + 11, 'SSND', 4), size + 8, 4), 0, 4), 0, 4);
    memcpy(p, packets, size);
    p += size;

    FSRef folder, made;
    HFSUniStr255 name = {8, {'m', 'a', 'c', 'e', '.', 'a', 'i', 'f'}}, fork;
    short fd = 0;
    FSGetDataForkName(&fork);
    FSFindFolder(kUserDomain, kTemporaryFolderType, true, &folder);
    if (!FSMakeFSRefUnicode(&folder, name.length, name.unicode, 0, &made)) FSDeleteObject(&made);
    FSCreateFileUnicode(&folder, name.length, name.unicode, 0, NULL, &made, NULL);
    FSOpenFork(&made, fork.length, fork.unicode, fsRdWrPerm, &fd);
    FSWriteFork(fd, fsAtMark, 0, p - file, file, NULL);
    FSCloseFork(fd);

    Handle ref = NULL;
    OSType kind = 0;
    Movie movie = NULL;
    short id = 0;
    QTNewDataReferenceFromFSRef(&made, 0, &ref, &kind);
    int err = NewMovieFromDataRef(&movie, newMovieActive, &id, ref, kind);
    printf("imported %d, ", err);
    if (movie) {
        extract(movie, 0);
        description(movie);
        DisposeMovie(movie);
    }
    FSDeleteObject(&made);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    EnterMovies();
    unsigned long seed = 1;
    for (unsigned i = 0; i < sizeof(packets); ++i) packets[i] = (unsigned char)((seed = seed * 1103515245 + 12345) >> 16);
    for (int k = 0; k < 4; ++k) {
        OSType format = k & 1 ? 'MAC6' : 'MAC3';
        int channels = k < 2 ? 1 : 2;
        printf("-- %s %s\n", k & 1 ? "6:1" : "3:1", channels == 1 ? "mono" : "stereo");
        built(format, channels, 400);
        imported(format, channels, 400);
    }
    printf("-- longer\n");
    built('MAC3', 1, 6000);
    built('MAC6', 1, 6000);
    built('MAC6', 2, 3000);
    return 0;
}
