// sdk: 10.6
// The format descriptions QTTrack gives for sound and video media. Expected results are those of
// Mac OS X 10.7.5.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"
@interface QTMovie : NSObject
+ (id)movieWithQuickTimeMovie:(Movie)movie disposeWhenDone:(BOOL)dispose error:(NSError **)error; - (NSArray *)tracks; - (id)attributeForKey:(NSString *)k;
@end
@interface QTTrack : NSObject
- (id)attributeForKey:(NSString *)k; - (NSString *)audioFormatString; - (NSString *)videoFormatString; - (NSString *)codecName;
@end
static void show(Movie movie)
{
    QTMovie *m = [QTMovie movieWithQuickTimeMovie:movie disposeWhenDone:YES error:NULL];
    QTTrack *track = [[m tracks] objectAtIndex:0];
    NSString *audio = [track audioFormatString], *summary = [track attributeForKey:@"QTTrackFormatSummaryAttribute"];
    printf("[%s] codec [%s], %s\n", [summary UTF8String], [[track codecName] UTF8String],
           audio ? [audio isEqualToString:summary] ? "audio" : "other audio"
                 : [[track videoFormatString] isEqualToString:summary] ? "video" : "other video");
}

static Movie with_sound(OSType format, int channels, int bits, long rate)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Media media = NewTrackMedia(track, SoundMediaType, rate, NULL, 0);
    SoundDescriptionHandle d = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*d)->descSize = sizeof(SoundDescription);
    (*d)->dataFormat = format;
    (*d)->numChannels = channels;
    (*d)->sampleSize = bits;
    (*d)->sampleRate = rate << 16;
    Handle h = NewHandleClear(1200);
    BeginMediaEdits(media);
    AddMediaSample(media, h, 0, 1200, 1, (SampleDescriptionHandle)d, 100, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 100, 0x10000);
    return movie;
}

static Movie with_video(OSType format, int depth)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 8 << 16, 4 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = format;
    (*d)->width = 8;
    (*d)->height = 4;
    (*d)->depth = depth;
    (*d)->clutID = -1;
    (*d)->frameCount = 1;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    Handle h = NewHandleClear(1200);
    BeginMediaEdits(media);
    AddMediaSample(media, h, 0, 1200, 100, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 100, 0x10000);
    return movie;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    EnterMovies();
    show(with_sound('twos', 1, 16, 22050));
    show(with_sound('sowt', 2, 16, 44100));
    show(with_sound('raw ', 1, 8, 11025));
    show(with_sound('ima4', 2, 16, 44100));
    show(with_sound('ulaw', 1, 16, 8000));
    show(with_sound('twos', 6, 16, 48000));
    show(with_sound('mp4a', 2, 16, 44100));
    static const struct {
        OSType format;
        int depth;
    } video[] = {{'raw ', 32}, {'raw ', 24}, {'raw ', 16}, {'raw ', 8},  {'raw ', 1},  {'raw ', 40}, {'rle ', 32},
                 {'jpeg', 24}, {'cvid', 24}, {'cvid', 40}, {'rpza', 16}, {'smc ', 8},  {'SVQ1', 24}, {'SVQ3', 24},
                 {'mp4v', 24}, {'avc1', 24}, {'mjpa', 24}, {'zzzz', 24}};
    for (size_t k = 0; k < sizeof(video) / sizeof(video[0]); ++k) show(with_video(video[k].format, video[k].depth));
    ExitMovies();
    [pool release];
    return 0;
}
