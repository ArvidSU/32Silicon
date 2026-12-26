#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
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

@interface QTTrack : NSObject
- (Track)quickTimeTrack;
- (NSString *)mediaType;
- (NSString *)codecName;
- (NSString *)videoFormatString;
- (BOOL)hasMPEGCharacteristics;
@end

@interface QTMovie : NSObject
+ (id)movieWithAttributes:(NSDictionary *)attributes error:(NSError **)error;
- (Movie)quickTimeMovie;
- (id)attributeForKey:(NSString *)key;
- (void)setSelection:(QTTimeRange)selection;
- (BOOL)hasVideo;
- (BOOL)hasAudio;
- (BOOL)hasDuration;
- (BOOL)isLinear;
- (long)trackCount;
- (int)movieType;
- (NSSize)naturalSize;
- (long long)dataSize;
- (long)dataRate;
- (long)timeScale;
- (long)loadState;
- (float)staticFrameRate;
- (QTTrack *)trackByIndexAndType:(long)index type:(OSType)type flags:(long)flags;
- (BOOL)containsTrackType:(OSType)type;
- (NSData *)userDataOfType:(OSType)type;
- (NSString *)controllerType;
- (NSDictionary *)annotations;
- (void)setApertureMode:(NSString *)mode;
- (BOOL)hasSubtitles;
- (NSArray *)subtitleTracks;
- (NSArray *)alternateTracks;
- (BOOL)isDRMProtected;
- (BOOL)isStreaming;
- (BOOL)isVRMovie;
- (BOOL)saveable;
- (void)setLoops:(BOOL)loops;
- (BOOL)loops;
- (QTTimeRange)selection;
- (BOOL)canPerformCopyOperation;
- (NSString *)sourceString;
@end

extern NSString *const QTMovieFileNameAttribute;
extern NSString *const QTMovieDelegateAttribute;
extern NSString *const QTMovieApertureModeAttribute;
extern NSString *const QTMovieApertureModeClean;
extern NSString *const QTMovieLoopsAttribute;
extern NSString *const QTMovieMovieStructureAvailableCallbackAttribute;
extern NSString *const QTMovieUsesPreferredLanguageAttribute;
extern NSString *const QTMovieMutedDidChangeNotification;
extern NSString *const QTTrackLanguageAttribute;
extern NSString *const QTKitErrorValue;
extern NSString *QTStringForOSType(OSType type);
extern OSType QTOSTypeForString(NSString *string);
extern OSErr AddUserDataText(UserData theUserData, Handle data, OSType udType, long index, short itlRegionTag);
extern QTTime QTMakeTime(long long timeValue, long timeScale);
extern QTTimeRange QTMakeTimeRange(QTTime time, QTTime duration);

static void structure_available(Movie movie, OSType what, OSType state) {}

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
    Handle controller = NewHandle(4);
    memcpy(*controller, "\0std", 4);
    AddUserData(GetMovieUserData(movie), controller, 'ctyp');
    Handle comment = NewHandle(5);
    memcpy(*comment, "hello", 5);
    AddUserDataText(GetMovieUserData(movie), comment, 0xA9636D74, 1, 0);
    AddMovieToStorage(movie, storage);
    CloseMovieStorage(storage);
    DisposeMovie(movie);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    EnterMovies();
    printf("constants %d %d %d %d %d\n",
           [QTMovieMovieStructureAvailableCallbackAttribute isEqualToString:@"QTMovieMovieStructureAvailableCallbackAttribute"],
           [QTMovieUsesPreferredLanguageAttribute isEqualToString:@"QTMovieUsesPreferredLanguageAttribute"],
           [QTMovieMutedDidChangeNotification isEqualToString:@"QTMovieMutedDidChangeNotification"],
           [QTTrackLanguageAttribute isEqualToString:@"QTTrackLanguageAttribute"],
           [QTKitErrorValue isEqualToString:@"QTKitErrorValue"]);

    char path[1024];
    snprintf(path, sizeof(path), "%s/qtkit-player.mov", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    write_movie(path);
    NSDictionary *attributes = [NSDictionary dictionaryWithObjectsAndKeys:
        [NSString stringWithUTF8String:path], QTMovieFileNameAttribute,
        [NSValue valueWithPointer:(void *)structure_available], QTMovieMovieStructureAvailableCallbackAttribute,
        [[[NSObject alloc] init] autorelease], QTMovieDelegateAttribute,
        [NSNumber numberWithBool:YES], QTMovieUsesPreferredLanguageAttribute,
        QTMovieApertureModeClean, QTMovieApertureModeAttribute, nil];
    NSError *error = nil;
    QTMovie *movie = [QTMovie movieWithAttributes:attributes error:&error];
    printf("attributes %lu opened %d error %d\n", (unsigned long)[attributes count], movie != nil, error != nil);
    printf("video %d audio %d duration %d linear %d tracks %ld type %d\n", [movie hasVideo], [movie hasAudio],
           [movie hasDuration], [movie isLinear], [movie trackCount], [movie movieType]);
    NSSize size = [movie naturalSize];
    printf("natural %.0f x %.0f scale %ld load %ld\n", size.width, size.height, [movie timeScale], [movie loadState]);
    printf("data size %lld rate %ld fps %.1f\n", [movie dataSize], [movie dataRate], [movie staticFrameRate]);

    QTTrack *video = [movie trackByIndexAndType:1 type:'vide' flags:1];
    printf("video track %d same %d sound track %d\n", video != nil,
           [video quickTimeTrack] == GetMovieIndTrack([movie quickTimeMovie], 1),
           [movie trackByIndexAndType:1 type:'soun' flags:1] != nil);
    printf("media type %s codec %s format %s mpeg %d\n", [[video mediaType] UTF8String], [[video codecName] UTF8String],
           [[video videoFormatString] UTF8String], [video hasMPEGCharacteristics]);
    printf("contains vide %d soun %d\n", [movie containsTrackType:'vide'], [movie containsTrackType:'soun']);
    printf("ctyp %lu controller %s comment %s\n", (unsigned long)[[movie userDataOfType:'ctyp'] length],
           [[movie controllerType] UTF8String], [[[movie annotations] objectForKey:@"cmmt"] UTF8String]);
    printf("subtitles %d %lu alternates %lu drm %d streaming %d vr %d saveable %d\n", [movie hasSubtitles],
           (unsigned long)[[movie subtitleTracks] count], (unsigned long)[[movie alternateTracks] count],
           [movie isDRMProtected], [movie isStreaming], [movie isVRMovie], [movie saveable]);
    printf("source %s\n", [[[movie sourceString] lastPathComponent] UTF8String]);

    printf("aperture clean %d\n", [[movie attributeForKey:QTMovieApertureModeAttribute] isEqual:QTMovieApertureModeClean]);
    [movie setApertureMode:@"clas"];
    printf("aperture after clas %d\n", [[movie attributeForKey:QTMovieApertureModeAttribute] isEqual:QTMovieApertureModeClean]);
    [movie setApertureMode:@"clea"];
    printf("aperture after clea %d\n", [[movie attributeForKey:QTMovieApertureModeAttribute] isEqual:QTMovieApertureModeClean]);
    [movie setLoops:YES];
    printf("loops %d attribute %d\n", [movie loops], [[movie attributeForKey:QTMovieLoopsAttribute] boolValue]);
    printf("copy %d", [movie canPerformCopyOperation]);
    [movie setSelection:QTMakeTimeRange(QTMakeTime(10, 600), QTMakeTime(5, 600))];
    QTTimeRange selection = [movie selection];
    printf(" then %d selection %lld+%lld/%ld\n", [movie canPerformCopyOperation], selection.time.timeValue,
           selection.duration.timeValue, selection.duration.timeScale);

    printf("strings %s %s [%s]\n", [QTStringForOSType('vide') UTF8String], [QTStringForOSType(0x00737464) UTF8String],
           [QTStringForOSType(0) UTF8String]);
    printf("types %d %d %d\n", QTOSTypeForString(@"soun") == 'soun', QTOSTypeForString(@"std") == 0x00737464,
           QTOSTypeForString(nil) == 0);
    unlink(path);
    ExitMovies();
    [pool release];
    return 0;
}
