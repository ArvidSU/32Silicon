#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include "qt_decls.h"

typedef struct {
    long long timeValue;
    long timeScale;
    long flags;
} QTTime;

@interface QTMovie : NSObject <NSCoding, NSCopying>
+ (id)movieWithQuickTimeMovie:(Movie)movie disposeWhenDone:(BOOL)dispose error:(NSError **)error;
- (Movie)quickTimeMovie;
- (QTTime)duration;
- (id)attributeForKey:(NSString *)key;
@end

extern NSString *const QTMovieURLAttribute;
extern NSString *const QTMovieIsActiveAttribute;
extern NSString *const QTMovieNaturalSizeAttribute;
extern QTTime QTMakeTime(long long timeValue, long timeScale);
extern NSComparisonResult QTTimeCompare(QTTime time, QTTime otherTime);

static Movie small_movie(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 64 << 16, 48 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 30, NULL, 0);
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
    return movie;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    EnterMovies();
    Movie movie = small_movie();
    NSError *error = nil;
    QTMovie *wrapped = [QTMovie movieWithQuickTimeMovie:movie disposeWhenDone:NO error:&error];
    QTTime duration = [wrapped duration];
    printf("wrapped %d same movie %d duration %lld/%ld\n", wrapped != nil, [wrapped quickTimeMovie] == movie,
           duration.timeValue, duration.timeScale);

    NSMutableData *coded = [NSMutableData data];
    NSKeyedArchiver *archiver = [[NSKeyedArchiver alloc] initForWritingWithMutableData:coded];
    [wrapped encodeWithCoder:archiver];
    [archiver finishEncoding];
    [archiver release];
    NSKeyedUnarchiver *reader = [[NSKeyedUnarchiver alloc] initForReadingWithData:coded];
    NSData *moov = [reader decodeObjectForKey:@"kCoderMovie"];
    [reader release];
    const unsigned char *bytes = [moov bytes];
    printf("coder movie %d moov %d\n", moov != nil, moov && [moov length] > 8 && !memcmp(bytes + 4, "moov", 4));

    NSData *archive = [NSKeyedArchiver archivedDataWithRootObject:wrapped];
    QTMovie *restored = [NSKeyedUnarchiver unarchiveObjectWithData:archive];
    QTTime again = [restored duration];
    printf("restored class %s duration %lld/%ld tracks %ld\n", [NSStringFromClass([restored class]) UTF8String],
           again.timeValue, again.timeScale, GetMovieTrackCount([restored quickTimeMovie]));
    NSSize size = [[restored attributeForKey:QTMovieNaturalSizeAttribute] sizeValue];
    printf("natural size %.0f %.0f\n", size.width, size.height);

    printf("constants %d %d\n", [QTMovieURLAttribute isEqualToString:@"QTMovieURLAttribute"],
           [QTMovieIsActiveAttribute isEqualToString:@"QTMovieIsActiveAttribute"]);
    printf("compare same %ld less %ld\n", (long)QTTimeCompare(QTMakeTime(1200, 600), QTMakeTime(2, 1)),
           (long)QTTimeCompare(QTMakeTime(1, 600), QTMakeTime(2, 600)));
    DisposeMovie(movie);
    ExitMovies();
    [pool release];
    return 0;
}
