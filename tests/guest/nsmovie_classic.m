#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>
#include <unistd.h>
#include "qt_decls.h"

extern void GetMediaHandlerDescription(Media theMedia, OSType *mediaType, unsigned char *creatorName,
                                       OSType *creatorManufacturer);

@interface NSMovie (Classic)
- (id)initWithURL:(NSURL *)url byReference:(BOOL)byRef;
- (id)initWithPasteboard:(NSPasteboard *)pasteboard;
- (NSURL *)URL;
+ (NSArray *)movieUnfilteredFileTypes;
+ (NSArray *)movieUnfilteredPasteboardTypes;
+ (BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard;
@end

static void put16(FILE *f, int v)
{
    fputc(v & 255, f);
    fputc((v >> 8) & 255, f);
}

static void put32(FILE *f, long v)
{
    put16(f, (int)(v & 0xffff));
    put16(f, (int)((v >> 16) & 0xffff));
}

static void write_wave(const char *path)
{
    enum { RATE = 22050 };
    FILE *f = fopen(path, "wb");
    fwrite("RIFF", 1, 4, f);
    put32(f, 36 + RATE * 2);
    fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16);
    put16(f, 1);
    put16(f, 1);
    put32(f, RATE);
    put32(f, RATE * 2);
    put16(f, 2);
    put16(f, 16);
    fwrite("data", 1, 4, f);
    put32(f, RATE * 2);
    for (int k = 0; k < RATE; ++k) put16(f, (int)lround(8000 * sin(2 * M_PI * 440 * k / RATE)));
    fclose(f);
}

static void write_movie(const char *path)
{
    static const unsigned char colors[2][4] = {{0xFF, 0xFF, 0, 0}, {0xFF, 0, 0, 0xFF}};
    Movie movie = qt_color_movie(4, 2, colors, 2, 1);
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, &ref, &type);
    CFRelease(text);
    Movie flat = FlattenMovieDataToDataRef(movie, flattenAddMovieToDataFork, ref, type, 'TVOD', 0,
                                           createMovieFileDeleteCurFile);
    if (flat) DisposeMovie(flat);
    DisposeMovie(movie);
}

static void describe(const char *label, NSMovie *movie)
{
    Movie m = movie ? (Movie)[movie QTMovie] : NULL;
    if (!m) {
        printf("%s: movie %d, QuickTime movie 0\n", label, movie != nil);
        return;
    }
    OSType type = 0;
    Track track = GetMovieIndTrack(m, 1);
    if (track) GetMediaHandlerDescription(GetTrackMedia(track), &type, NULL, NULL);
    printf("%s: duration %.2f s, tracks %ld, ", label, (double)GetMovieDuration(m) / GetMovieTimeScale(m),
           GetMovieTrackCount(m));
    qt_print_type("first track", type);
}

static int contains(NSArray *list, NSString *item)
{
    for (id value in list)
        if ([value isKindOfClass:[NSString class]] && [value caseInsensitiveCompare:item] == NSOrderedSame) return 1;
    return 0;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    EnterMovies();
    NSString *dir = [NSString stringWithUTF8String:getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/"];
    NSString *wave = [dir stringByAppendingPathComponent:@"nsmovie-tone.wav"];
    NSString *mov = [dir stringByAppendingPathComponent:@"nsmovie-colors.mov"];
    write_wave([wave fileSystemRepresentation]);
    write_movie([mov fileSystemRepresentation]);

    NSMovie *sound = [[NSMovie alloc] initWithURL:[NSURL fileURLWithPath:wave] byReference:YES];
    describe("wave by reference", sound);
    printf("wave URL matches %d\n", [[[sound URL] path] isEqualToString:wave]);
    Movie playing = sound ? (Movie)[sound QTMovie] : NULL;
    if (playing) {
        StartMovie(playing);
        for (int k = 0; k < 20; ++k) {
            MoviesTask(playing, 0);
            usleep(20000);
        }
        printf("wave plays %d\n", GetMovieTime(playing, NULL) > 0);
        StopMovie(playing);
    }

    NSMovie *colors = [[NSMovie alloc] initWithURL:[NSURL fileURLWithPath:mov] byReference:NO];
    describe("movie by contents", colors);

    NSMovie *missing = [[NSMovie alloc] initWithURL:[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"absent.mov"]]
                                        byReference:YES];
    printf("missing file gives nil %d\n", missing == nil);

    static const unsigned char red[1][4] = {{0xFF, 0xFF, 0, 0}};
    Movie own = qt_color_movie(4, 2, red, 1, 1);
    NSMovie *wrapped = [[NSMovie alloc] initWithMovie:(id)own];
    printf("wrapped movie returned %d, URL nil %d\n", wrapped && (Movie)[wrapped QTMovie] == own, [wrapped URL] == nil);
    NSMovie *copied = [wrapped copy];
    printf("copy has the movie %d, a movie of its own %ld\n", copied && (Movie)[copied QTMovie] == own,
           copied ? (long)GetMovieDuration((Movie)[copied QTMovie]) : -1L);
    [copied release];
    printf("movie outlives the copy %d\n", GetMovieTrackCount(own) == 1);
    [wrapped release];
    for (int byReference = 0; byReference < 2; ++byReference) {
        NSMovie *first = [[NSMovie alloc] initWithURL:[NSURL fileURLWithPath:mov] byReference:byReference];
        NSMovie *second = [NSUnarchiver unarchiveObjectWithData:[NSArchiver archivedDataWithRootObject:first]];
        printf("by reference %d: URL %d, unarchived movie %d URL %d\n", byReference, [first URL] != nil,
               second && [second QTMovie] ? (int)GetMovieTrackCount((Movie)[second QTMovie]) : -1, [second URL] != nil);
        [first release];
    }

    NSArray *types = [NSMovie movieUnfilteredFileTypes];
    printf("file types mov %d mp4 %d mp3 %d wav %d aiff %d\n", contains(types, @"mov"), contains(types, @"mp4"),
           contains(types, @"mp3"), contains(types, @"wav"), contains(types, @"aiff"));
    printf("pasteboard types %s\n", [[[NSMovie movieUnfilteredPasteboardTypes] componentsJoinedByString:@" "] UTF8String]);

    NSPasteboard *board = [NSPasteboard pasteboardWithUniqueName];
    [board declareTypes:[NSArray arrayWithObject:NSFilenamesPboardType] owner:nil];
    [board setPropertyList:[NSArray arrayWithObject:wave] forType:NSFilenamesPboardType];
    printf("pasteboard with a sound file can init %d\n", [NSMovie canInitWithPasteboard:board]);
    NSMovie *pasted = [[NSMovie alloc] initWithPasteboard:board];
    describe("from the pasteboard", pasted);
    [pasted release];
    [board declareTypes:[NSArray arrayWithObject:NSFilenamesPboardType] owner:nil];
    [board setPropertyList:[NSArray arrayWithObject:mov] forType:NSFilenamesPboardType];
    printf("pasteboard with a movie file can init %d\n", [NSMovie canInitWithPasteboard:board]);
    Handle whole = NewHandle(0);
    PutMovieIntoHandle((Movie)[colors QTMovie], whole);
    NSString *flavor = [[NSMovie movieUnfilteredPasteboardTypes] objectAtIndex:0];
    [board declareTypes:[NSArray arrayWithObject:flavor] owner:nil];
    [board setData:[NSData dataWithBytes:*whole length:GetHandleSize(whole)] forType:flavor];
    printf("pasteboard with a movie can init %d\n", [NSMovie canInitWithPasteboard:board]);
    pasted = [[NSMovie alloc] initWithPasteboard:board];
    describe("movie from the pasteboard", pasted);
    [board releaseGlobally];

    [pasted release];
    [colors release];
    [sound release];
    unlink([wave fileSystemRepresentation]);
    unlink([mov fileSystemRepresentation]);
    ExitMovies();
    [pool release];
    return 0;
}
