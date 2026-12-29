// sdk: 10.6
// A long sound added in thousands of small samples, as games that decode their music into a movie do.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <QuickTime/QuickTime.h>

enum { COUNT = 6000, SIZE = 700 };

static void fill(unsigned char *bytes, int k)
{
    for (int j = 0; j < SIZE; ++j) bytes[j] = (unsigned char)(k * 31 + j * 7 + (k >> 8));
}

int main(void)
{
    alarm(60);
    EnterMovies();
    Movie movie = NewMovie(newMovieActive);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Handle memory = NewHandle(0), reference = NULL;
    PtrToHand(&memory, &reference, sizeof(memory));
    Media media = NewTrackMedia(track, SoundMediaType, 22050, reference, HandleDataHandlerSubType);
    SoundDescriptionHandle sound = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sound)->descSize = sizeof(SoundDescription);
    (*sound)->dataFormat = 'twos';
    (*sound)->numChannels = 1;
    (*sound)->sampleSize = 16;
    (*sound)->sampleRate = (UnsignedFixed)22050 << 16;
    Handle data = NewHandle(SIZE);
    int bad = 0;
    printf("begin %d\n", (int)BeginMediaEdits(media));
    for (int k = 0; k < COUNT; ++k) {
        fill((unsigned char *)*data, k);
        bad += AddMediaSample(media, data, 0, SIZE, 1, (SampleDescriptionHandle)sound, SIZE / 2, 0, NULL) != noErr;
    }
    printf("end %d, %d not added, duration %ld\n", (int)EndMediaEdits(media), bad, (long)GetMediaDuration(media));
    unsigned char want[SIZE];
    int wrong = 0;
    for (int k = 0; k < COUNT; k += 13) {
        fill(want, k);
        long size = 0, samples = 0;
        TimeValue at = 0, each = 0;
        OSErr err = GetMediaSample(media, data, SIZE, &size, k * (SIZE / 2), &at, &each, NULL, NULL, SIZE / 2, &samples, NULL);
        wrong += err || size != SIZE || memcmp(*data, want, SIZE);
    }
    printf("%d wrong\n", wrong);
    DisposeMovie(movie);
    return 0;
}
