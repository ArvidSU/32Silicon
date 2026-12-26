#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "qt_decls.h"

typedef struct {
    long long timeValue;
    long timeScale;
    long flags;
} QTTime;
typedef struct {
    QTTime time;
    QTTime duration;
} QTTimeRange;
typedef ComponentInstance MovieController;

@class QTMovie;
@interface QTMedia : NSObject
- (Media)quickTimeMedia;
@end
@interface QTTrack : NSObject
- (QTMedia *)media;
- (Track)quickTimeTrack;
- (BOOL)isEnabled;
@end
@interface QTMovie : NSObject
- (id)initWithAttributes:(NSDictionary *)attributes error:(NSError **)error;
- (NSDictionary *)movieAttributes;
- (NSArray *)tracks;
- (NSArray *)tracksOfMediaType:(NSString *)type;
- (QTTime)duration;
- (void)setSelection:(QTTimeRange)selection;
- (QTTime)selectionStart;
- (QTTime)selectionDuration;
- (void)insertSegmentOfMovie:(QTMovie *)movie timeRange:(QTTimeRange)range atTime:(QTTime)time;
- (void)deleteSegment:(QTTimeRange)segment;
- (void)setIdling:(BOOL)state;
- (BOOL)isIdling;
- (void)setRate:(float)rate;
- (Movie)quickTimeMovie;
- (MovieController)quickTimeMovieController;
+ (void)enterQTKitOnThread;
+ (void)exitQTKitOnThread;
@end

extern NSString *const QTMovieFileNameAttribute;
extern NSString *const QTMovieEditableAttribute;
extern NSString *const QTMovieHasVideoAttribute;
extern NSString *const QTMediaTypeVideo;
extern NSString *const QTMovieRateDidChangeNotification;
extern QTTime QTMakeTime(long long timeValue, long timeScale);
extern QTTimeRange QTMakeTimeRange(QTTime time, QTTime duration);
extern Movie MCGetIndMovie(MovieController mc, short index);

@interface Listener : NSObject {
@public
    int heard;
}
@end
@implementation Listener
- (void)rateChanged:(NSNotification *)note
{
    heard++;
}
@end

static void write_movie(const char *path)
{
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, &ref, &type);
    CFRelease(text);
    DataHandler storage = NULL;
    Movie movie = NULL;
    CreateMovieStorage(ref, type, 'TVOD', (ScriptCode)-1, createMovieFileDeleteCurFile, &storage, &movie);
    Track track = NewMovieTrack(movie, 64 << 16, 48 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 30, ref, type);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 64;
    (*d)->height = 48;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle data = NewHandleClear(64 * 48 * 4);
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, 64 * 48 * 4, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
    AddMediaSample(media, data, 0, 64 * 48 * 4, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 2, 0x10000);
    AddMovieToStorage(movie, storage);
    CloseMovieStorage(storage);
    DisposeMovie(movie);
}

static void time_line(const char *label, QTTime t)
{
    printf("%s %lld/%ld\n", label, t.timeValue, t.timeScale);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    EnterMovies();
    char path[1024];
    snprintf(path, sizeof(path), "%s/qtkit-model.mov", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    write_movie(path);

    NSError *error = nil;
    NSDictionary *attributes = [NSDictionary dictionaryWithObjectsAndKeys:[NSString stringWithUTF8String:path],
                                                                          QTMovieFileNameAttribute,
                                                                          [NSNumber numberWithBool:YES],
                                                                          QTMovieEditableAttribute, nil];
    QTMovie *movie = [[QTMovie alloc] initWithAttributes:attributes error:&error];
    printf("opened %d error %d\n", movie != nil, error != nil);
    time_line("duration", [movie duration]);
    NSDictionary *all = [movie movieAttributes];
    printf("has video %d editable %d\n", [[all objectForKey:QTMovieHasVideoAttribute] boolValue],
           [[all objectForKey:QTMovieEditableAttribute] boolValue]);

    NSArray *tracks = [movie tracks];
    QTTrack *track = [tracks count] ? [tracks objectAtIndex:0] : nil;
    printf("tracks %lu video %lu enabled %d same track %d\n", (unsigned long)[tracks count],
           (unsigned long)[[movie tracksOfMediaType:QTMediaTypeVideo] count], [track isEnabled],
           [track quickTimeTrack] == GetMovieIndTrack([movie quickTimeMovie], 1));
    printf("media samples %ld\n", GetMediaSampleCount([[track media] quickTimeMedia]));

    [movie setSelection:QTMakeTimeRange(QTMakeTime(10, 600), QTMakeTime(20, 600))];
    time_line("selection start", [movie selectionStart]);
    time_line("selection duration", [movie selectionDuration]);
    [movie insertSegmentOfMovie:movie timeRange:QTMakeTimeRange(QTMakeTime(0, 600), QTMakeTime(40, 600))
                         atTime:QTMakeTime(40, 600)];
    time_line("after insert", [movie duration]);
    [movie deleteSegment:QTMakeTimeRange(QTMakeTime(0, 600), QTMakeTime(40, 600))];
    time_line("after delete", [movie duration]);

    [movie setIdling:NO];
    int idle_off = [movie isIdling];
    [movie setIdling:YES];
    printf("idling %d %d\n", idle_off, [movie isIdling]);
    [QTMovie enterQTKitOnThread];
    [QTMovie exitQTKitOnThread];
    printf("threading calls returned\n");

    Listener *listener = [[Listener alloc] init];
    [[NSNotificationCenter defaultCenter] addObserver:listener selector:@selector(rateChanged:)
                                                 name:QTMovieRateDidChangeNotification object:movie];
    [movie setRate:1.0f];
    [movie setRate:0.0f];
    [[NSNotificationCenter defaultCenter] removeObserver:listener];
    printf("rate notifications %d\n", listener->heard > 0);

    MovieController mc = [movie quickTimeMovieController];
    printf("controller %d same %d movie %d\n", mc != NULL, [movie quickTimeMovieController] == mc,
           MCGetIndMovie(mc, 0) == [movie quickTimeMovie]);
    [movie release];
    [listener release];
    unlink(path);
    ExitMovies();
    [pool release];
    return 0;
}
