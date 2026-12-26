// sdk: 10.6
// The media handlers of every kind of media: which exist, their names and what MediaHasCharacteristic and
// GetMovieIndTrackType say of them, and public info. Expected results are those of Mac OS X 10.7.5.
#include <stdio.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static const char *four(OSType type)
{
    static char text[4][5];
    static int next;
    char *s = text[next++ & 3];
    for (int k = 0; k < 4; ++k) s[k] = (char)(type >> (24 - 8 * k));
    s[4] = 0;
    return s;
}

int main(void)
{
    static const OSType types[] = {'vide', 'soun', 'text', 'sprt', 'musi', 'MPEG', 'm1v ', 'm1a ', 'tmcd', 'gnrc',
                                   'twen', 'moov', 'flsh', 'qtvr', 'pano', 'obje', 'qtz ', 'hint', 'sbtl', 'clcp',
                                   'skin', 'odsm', 'sdsm', 'zzzz', 'mpeg', 'url '};
    static const OSType characteristics[] = {VisualMediaCharacteristic,
                                             AudioMediaCharacteristic,
                                             kCharacteristicCanSendVideo,
                                             kCharacteristicProvidesActions,
                                             kCharacteristicNonLinear,
                                             kCharacteristicCanStep,
                                             kCharacteristicHasNoDuration,
                                             kCharacteristicHasSkinData,
                                             kCharacteristicProvidesKeyFocus,
                                             kCharacteristicSupportsDisplayOffsets,
                                             kCharacteristicSupportsApertureModes,
                                             'vfrr',
                                             'zzzz'};
    EnterMovies();
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    for (size_t k = 0; k < sizeof(types) / sizeof(types[0]); ++k) {
        Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
        Media media = NewTrackMedia(track, types[k], 600, NULL, 0);
        printf("%s:", four(types[k]));
        if (!media) {
            printf(" none, err %d\n", GetMoviesError());
            DisposeMovieTrack(track);
            continue;
        }
        MediaHandler handler = GetMediaHandler(media);
        ComponentDescription d = {0};
        GetComponentInfo((Component)handler, &d, NULL, NULL, NULL);
        OSType type = 0, maker = 0;
        Str255 name = "";
        GetMediaHandlerDescription(media, &type, name, &maker);
        printf(" %s %s same %d \"%.*s\" %s:", four(d.componentType), four(d.componentSubType),
               handler == GetMediaHandler(media), name[0], name + 1, four(maker));
        for (size_t i = 0; i < sizeof(characteristics) / sizeof(characteristics[0]); ++i) {
            Boolean has = 9;
            ComponentResult err = MediaHasCharacteristic(handler, characteristics[i], &has);
            if (err) printf(" (%ld)", (long)err);
            else if (has) printf(" %s", four(characteristics[i]));
        }
        printf("\n");
    }
    printf("tracks that are visual %d audible %d with a frame rate %d\n",
           GetTrackID(GetMovieIndTrackType(movie, 1, VisualMediaCharacteristic, movieTrackCharacteristic)) != 0,
           GetTrackID(GetMovieIndTrackType(movie, 1, AudioMediaCharacteristic, movieTrackCharacteristic)) != 0,
           GetTrackID(GetMovieIndTrackType(movie, 1, 'vfrr', movieTrackCharacteristic | movieTrackEnabledOnly)) != 0);

    Media video = GetTrackMedia(GetMovieIndTrack(movie, 1));
    printf("no media: handler %d", GetMediaHandler(NULL) != NULL);
    printf(" err %d", GetMoviesError());
    printf(" display duration %ld", (long)GetMediaDisplayDuration(NULL));
    printf(" err %d\n", GetMoviesError());
    Boolean untouched = 7;
    printf("no handler: %ld", (long)MediaHasCharacteristic(NULL, VisualMediaCharacteristic, &untouched));
    printf(" output %d\n", untouched);

    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 4;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle h = NewHandleClear(64);
    printf("empty media: display duration %ld err %d\n", (long)GetMediaDisplayDuration(video), GetMoviesError());
    BeginMediaEdits(video);
    for (int k = 0; k < 3; ++k) AddMediaSample(video, h, 0, 64, 200, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(video);
    printf("three samples: display duration %ld err %d, duration %ld\n", (long)GetMediaDisplayDuration(video), GetMoviesError(),
           (long)GetMediaDuration(video));

    static const OSType selectors[] = {kMediaQTIdleFrequencySelector, 'zzzz'};
    for (size_t k = 0; k < sizeof(selectors) / sizeof(selectors[0]); ++k) {
        long info = -1;
        Size size = sizeof(info);
        printf("public info %s: get %ld", four(selectors[k]),
               (long)MediaGetPublicInfo(GetMediaHandler(video), selectors[k], &info, &size));
        printf(" size %ld info %ld", (long)size, info);
        printf(" set %ld\n", (long)MediaSetPublicInfo(GetMediaHandler(video), selectors[k], &info, sizeof(info)));
    }
    ExitMovies();
    return 0;
}
