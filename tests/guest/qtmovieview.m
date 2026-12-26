#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "qt_decls.h"

typedef struct {
    long long timeValue;
    long timeScale;
    long flags;
} QTTime;

@interface QTMovie : NSObject <NSCoding>
+ (id)movieWithQuickTimeMovie:(Movie)movie disposeWhenDone:(BOOL)dispose error:(NSError **)error;
- (QTTime)duration;
@end

@interface QTMovieView : NSView
- (void)setMovie:(QTMovie *)movie;
- (QTMovie *)movie;
- (void)setFillColor:(NSColor *)color;
- (NSColor *)fillColor;
- (void)setControllerVisible:(BOOL)visible;
- (BOOL)isControllerVisible;
- (void)setEditable:(BOOL)editable;
- (BOOL)isEditable;
- (void)setPreservesAspectRatio:(BOOL)preserves;
- (BOOL)preservesAspectRatio;
- (NSRect)movieBounds;
- (float)controllerBarHeight;
@end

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
    AddMediaSample(media, data, 0, 64 * 48 * 4, 2, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 2, 0x10000);
    return movie;
}

static void rect_line(const char *label, NSRect r)
{
    printf("%s %.1f %.1f %.1f %.1f\n", label, r.origin.x, r.origin.y, r.size.width, r.size.height);
}

static void color_line(const char *label, NSColor *color)
{
    NSColor *c = [color colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    printf("%s %.0f %.0f %.0f\n", label, [c redComponent] * 255, [c greenComponent] * 255, [c blueComponent] * 255);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    EnterMovies();
    QTMovie *movie = [QTMovie movieWithQuickTimeMovie:small_movie() disposeWhenDone:YES error:NULL];
    QTMovieView *view = [[QTMovieView alloc] initWithFrame:NSMakeRect(0, 0, 200, 116)];
    printf("defaults controller %d editable %d preserves %d movie %d\n", [view isControllerVisible], [view isEditable],
           [view preservesAspectRatio], [view movie] != nil);
    color_line("default fill", [view fillColor]);
    [view setMovie:movie];
    printf("bar %.0f\n", [view controllerBarHeight]);
    rect_line("movie bounds", [view movieBounds]);

    [view setFillColor:[NSColor colorWithDeviceRed:1 green:0 blue:0 alpha:1]];
    [view setControllerVisible:NO];
    [view setEditable:YES];
    [view setPreservesAspectRatio:NO];
    printf("hidden bar %.0f\n", [view controllerBarHeight]);
    rect_line("full bounds", [view movieBounds]);

    NSMutableData *coded = [NSMutableData data];
    NSKeyedArchiver *archiver = [[NSKeyedArchiver alloc] initForWritingWithMutableData:coded];
    [view encodeWithCoder:archiver];
    [archiver finishEncoding];
    [archiver release];
    NSKeyedUnarchiver *reader = [[NSKeyedUnarchiver alloc] initForReadingWithData:coded];
    printf("keys controller %d editable %d preserves %d movie %d fill %d\n",
           [[reader decodeObjectForKey:@"kCoderControllerVisible"] boolValue], [[reader decodeObjectForKey:@"kCoderEditable"] boolValue],
           [[reader decodeObjectForKey:@"kCoderPreservesAspectRatio"] boolValue], [reader containsValueForKey:@"kCoderMovie"],
           [reader containsValueForKey:@"kCoderFillColor"]);
    [reader release];

    QTMovieView *restored = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:view]];
    QTTime duration = [[restored movie] duration];
    printf("restored %s controller %d editable %d preserves %d duration %lld/%ld\n",
           [NSStringFromClass([restored class]) UTF8String], [restored isControllerVisible], [restored isEditable],
           [restored preservesAspectRatio], duration.timeValue, duration.timeScale);
    color_line("restored fill", [restored fillColor]);
    [view release];
    ExitMovies();
    [pool release];
    return 0;
}
