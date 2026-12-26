// sdk: 10.6
// The Objective-C one-offs of docs/specs/objc-32bit.md: AppKit, Foundation, WebKit, Image
// Capture Core and ImageKit (Phase 2) and the QTKit additions (Phase 3). Expected results
// come from: the NSFont deprecation appendix (without metrics the glyph is stacked "with no
// gap", metricsExist NO, the advancement "the larger of the two glyphs' advancements");
// the NSApplication deprecation appendix (application:printFiles: is "Identical to
// application:printFile: except that ... multiple files") and the NSApplicationDelegate
// reference (the newer delegate method replaces it); NSWindow ("This method does nothing")
// and NSSavePanel.h ("does nothing"); NSNetServices.h and QA1306 (the string is the TXT
// record's strings separated by ASCII 1); NSHTTPCookieStorage.h ("A cookie storage object
// that will persist to the given file url"); the NSFileHandle reference
// (NSFileHandleReadCompletionNotification with NSFileHandleNotificationDataItem); the 10.6
// WebKit, ImageCaptureCore and ImageKit headers; QTTime.h and the NSValue/NSCoder QTKit
// Additions; the QTMovieLayer reference ("By default, the movie starts playing immediately
// at rate 1.0 from the beginning"); and the QTMovieView reference (add:, addScaled:,
// replace:, trim:, cut:, paste: and delete: raise when the movie is not editable; trim:
// keeps the selection). Host frameworks the runtime does not link are loaded with
// NSAddImage, as a guest program can. Runs headless.
#import <Cocoa/Cocoa.h>
#import <QTKit/QTKit.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

@interface Printer : NSObject {
@public
    int single, multiple;
    NSUInteger files;
}
@end
@implementation Printer
- (BOOL)application:(NSApplication *)sender printFile:(NSString *)filename
{
    ++single;
    return YES;
}
@end

@interface NewPrinter : NSObject {
@public
    int calls;
    NSUInteger files;
}
@end
@implementation NewPrinter
- (NSApplicationPrintReply)application:(NSApplication *)application printFiles:(NSArray *)names
                          withSettings:(NSDictionary *)settings
                       showPrintPanels:(BOOL)show
{
    ++calls;
    files = [names count];
    return NSPrintingSuccess;
}
@end

@interface Reader : NSObject {
@public
    NSData *data;
}
- (void)read:(NSNotification *)note;
@end
@implementation Reader
- (void)read:(NSNotification *)note { data = [[[note userInfo] objectForKey:NSFileHandleNotificationDataItem] retain]; }
@end

static const char *raised(void (^block)(void))
{
    @try {
        block();
    } @catch (NSException *e) {
        static char name[128];
        snprintf(name, sizeof(name), "%s", [[e name] UTF8String]);
        return name;
    }
    return "none";
}

static int same(CGFloat a, CGFloat b) { return fabs(a - b) < 0.01; }

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSApplication *app = [NSApplication sharedApplication];
    const char *tmp = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";

    NSFont *font = [NSFont systemFontOfSize:12];
    NSGlyph base = [font glyphWithName:@"A"], mark = [font glyphWithName:@"period"];
    printf("glyph position responds %d\n", [font respondsToSelector:@selector(positionOfGlyph:withRelation:toBaseGlyph:totalAdvancement:metricsExist:)]);
    if ([font respondsToSelector:@selector(positionOfGlyph:withRelation:toBaseGlyph:totalAdvancement:metricsExist:)]) {
        NSSize advance = NSZeroSize;
        BOOL metrics = YES;
        NSPoint above = [font positionOfGlyph:mark withRelation:2 /* NSGlyphAbove, NSFont.h, declared only below 10.5 */ toBaseGlyph:base totalAdvancement:&advance metricsExist:&metrics];
        NSRect b = [font boundingRectForGlyph:base], g = [font boundingRectForGlyph:mark];
        NSSize ab = [font advancementForGlyph:base], ag = [font advancementForGlyph:mark];
        NSPoint below = [font positionOfGlyph:mark withRelation:1 /* NSGlyphBelow */ toBaseGlyph:base totalAdvancement:NULL metricsExist:NULL];
        printf("glyph above x %d y %d below y %d advance %d metrics %d\n", same(above.x, NSMidX(b) - NSMidX(g)), same(above.y, NSMaxY(b) - NSMinY(g)),
               same(below.y, NSMinY(b) - NSMaxY(g)), same(advance.width, MAX(ab.width, ag.width)), metrics);
    }

    Printer *printer = [[Printer alloc] init];
    [app setDelegate:(id)printer];
    NSArray *names = [NSArray arrayWithObjects:@"/tmp/a.txt", @"/tmp/b.txt", nil];
    printf("print files responds %d\n", [app respondsToSelector:@selector(application:printFiles:)]);
    if ([app respondsToSelector:@selector(application:printFiles:)]) {
        [app application:app printFiles:names];
        NewPrinter *newer = [[NewPrinter alloc] init];
        [app setDelegate:(id)newer];
        [app application:app printFiles:names];
        printf("print files: old delegate %d new delegate %d files %u\n", printer->single, newer->calls, (unsigned)newer->files);
    }
    [app setDelegate:nil];
    printf("does nothing: menu changed %d select text %d submenu action %d\n",
           [NSWindow respondsToSelector:@selector(menuChanged:)], [NSSavePanel instancesRespondToSelector:@selector(selectText:)],
           [NSMenu instancesRespondToSelector:@selector(submenuAction:)]);
    if ([NSWindow respondsToSelector:@selector(menuChanged:)]) [NSWindow menuChanged:nil];
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"x"];
    if ([menu respondsToSelector:@selector(submenuAction:)]) [menu submenuAction:nil];

    NSPipe *pipe = [NSPipe pipe];
    Reader *reader = [[Reader alloc] init];
    [[NSNotificationCenter defaultCenter] addObserver:reader selector:@selector(read:) name:NSFileHandleReadCompletionNotification
                                               object:[pipe fileHandleForReading]];
    [[pipe fileHandleForReading] readInBackgroundAndNotify];
    [[pipe fileHandleForWriting] writeData:[@"abc" dataUsingEncoding:NSASCIIStringEncoding]];
    NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:2];
    while (!reader->data && [limit timeIntervalSinceNow] > 0)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
    printf("file handle read in background %d\n", reader->data && [reader->data isEqualToData:[@"abc" dataUsingEncoding:NSASCIIStringEncoding]]);
    NSString *bytes = [[NSString alloc] initWithBytes:"hello" length:5 encoding:NSASCIIStringEncoding];
    NSString *streamPath = [NSString stringWithFormat:@"%sobjc32.txt", tmp];
    NSOutputStream *output = [[NSOutputStream alloc] initToFileAtPath:streamPath append:NO];
    [output open];
    [output write:(const uint8_t *)"xyz" maxLength:3];
    [output close];
    NSInputStream *input = [[NSInputStream alloc] initWithFileAtPath:streamPath];
    [input open];
    uint8_t got[8] = {0};
    NSInteger n = [input read:got maxLength:sizeof(got)];
    [input close];
    printf("foundation inits: string %d streams %d %.3s task waits %d\n", [bytes isEqualToString:@"hello"], (int)n, got,
           [[[NSTask alloc] init] respondsToSelector:@selector(waitUntilExit)]);

    NSURL *jar = [NSURL fileURLWithPath:[NSString stringWithFormat:@"%scookies.plist", tmp]];
    [[NSFileManager defaultManager] removeItemAtURL:jar error:NULL];
    NSHTTPCookieStorage *storage = nil;
    if ([NSHTTPCookieStorage instancesRespondToSelector:@selector(initWithStorageLocation:)])
        storage = [[NSHTTPCookieStorage alloc] initWithStorageLocation:jar];
    NSHTTPCookie *cookie = [NSHTTPCookie cookieWithProperties:[NSDictionary dictionaryWithObjectsAndKeys:@"s32", NSHTTPCookieName,
                                                                                                       @"1", NSHTTPCookieValue,
                                                                                                       @"example.invalid", NSHTTPCookieDomain,
                                                                                                       @"/", NSHTTPCookiePath,
                                                                                                       [NSDate dateWithTimeIntervalSinceNow:3600],
                                                                                                       NSHTTPCookieExpires, nil]];
    [storage setCookie:cookie];
    NSHTTPCookieStorage *again = storage ? [[NSHTTPCookieStorage alloc] initWithStorageLocation:jar] : nil;
    BOOL shared = NO;
    for (NSHTTPCookie *c in [[NSHTTPCookieStorage sharedHTTPCookieStorage] cookies]) shared |= [[c name] isEqualToString:@"s32"];
    printf("cookie storage: made %d cookies %u file %d reread %u shared has it %d\n", storage != nil,
           (unsigned)[[storage cookies] count], [[NSFileManager defaultManager] fileExistsAtPath:[jar path]],
           (unsigned)[[again cookies] count], shared);

    NSNetService *service = [[NSNetService alloc] initWithDomain:@"local." type:@"_s32test._tcp." name:@"spec" port:9];
    printf("net service responds %d\n", [service respondsToSelector:@selector(setProtocolSpecificInformation:)]);
    if ([service respondsToSelector:@selector(setProtocolSpecificInformation:)]) {
        [service setProtocolSpecificInformation:@"txtvers=1\001path=/index.html"];
        NSData *txt = [service TXTRecordData];
        const unsigned char expected[] = "\011txtvers=1\020path=/index.html";
        printf("net service: txt %d back %d\n", txt && [txt isEqualToData:[NSData dataWithBytes:expected length:sizeof(expected) - 1]],
               [[service protocolSpecificInformation] isEqualToString:@"txtvers=1\001path=/index.html"]);
    }

    NSAddImage("/System/Library/Frameworks/WebKit.framework/WebKit", NSADDIMAGE_OPTION_RETURN_ON_ERROR);
    NSAddImage("/System/Library/Frameworks/ImageCaptureCore.framework/ImageCaptureCore", NSADDIMAGE_OPTION_RETURN_ON_ERROR);
    NSAddImage("/System/Library/Frameworks/Quartz.framework/Quartz", NSADDIMAGE_OPTION_RETURN_ON_ERROR);
    Class file = NSClassFromString(@"DOMFile"), isindex = NSClassFromString(@"DOMHTMLIsIndexElement");
    Class notation = NSClassFromString(@"DOMNotation"), device = NSClassFromString(@"ICDevice");
    Class browser = NSClassFromString(@"IKFilterBrowserPanel");
    printf("webkit: file %d %d %d isindex %d %d %d notation %d %d\n", file != nil, [file instancesRespondToSelector:@selector(fileName)],
           [file instancesRespondToSelector:@selector(fileSize)],
           isindex && [isindex superclass] == NSClassFromString(@"DOMHTMLInputElement"),
           [isindex instancesRespondToSelector:@selector(prompt)], [isindex instancesRespondToSelector:@selector(setPrompt:)],
           notation && [notation superclass] == NSClassFromString(@"DOMNode"), [notation instancesRespondToSelector:@selector(publicId)]);
    printf("image capture: device %d shared %d wifi %d button %d browser finish %d\n", device != nil,
           [device instancesRespondToSelector:@selector(isShared)],
           [device instancesRespondToSelector:@selector(hasConfigurableWiFiInterface)],
           [device instancesRespondToSelector:@selector(buttonPressed)], [browser instancesRespondToSelector:@selector(finish:)]);

    SMPTETime smpte;
    memset(&smpte, 0, sizeof(smpte));
    smpte.mType = kSMPTETimeType2997Drop;
    smpte.mFlags = kSMPTETimeValid;
    smpte.mHours = 1;
    smpte.mMinutes = 2;
    smpte.mSeconds = 3;
    smpte.mFrames = 4;
    smpte.mSubframes = 5;
    smpte.mSubframeDivisor = 80;
    smpte.mCounter = 6;
    printf("smpte responds %d\n", [NSValue respondsToSelector:@selector(valueWithSMPTETime:)]);
    if ([NSValue respondsToSelector:@selector(valueWithSMPTETime:)]) {
        NSValue *value = [NSValue valueWithSMPTETime:smpte];
        SMPTETime back = [value SMPTETimeValue];
        printf("smpte value: type %d same %d\n", !strcmp([value objCType], @encode(SMPTETime)), !memcmp(&back, &smpte, sizeof(smpte)));
        NSMutableData *archive = [NSMutableData data];
        NSKeyedArchiver *archiver = [[NSKeyedArchiver alloc] initForWritingWithMutableData:archive];
        [archiver encodeSMPTETime:smpte forKey:@"time"];
        [archiver finishEncoding];
        NSKeyedUnarchiver *unarchiver = [[NSKeyedUnarchiver alloc] initForReadingWithData:archive];
        SMPTETime decoded = [unarchiver decodeSMPTETimeForKey:@"time"];
        SMPTETime missing = [unarchiver decodeSMPTETimeForKey:@"absent"];
        SMPTETime zero;
        memset(&zero, 0, sizeof(zero));
        printf("smpte coder: same %d missing is zero %d\n", !memcmp(&decoded, &smpte, sizeof(smpte)), !memcmp(&missing, &zero, sizeof(zero)));
    }

    QTMovie *movie = [QTMovie movie];
    printf("movie layer class %d\n", NSClassFromString(@"QTMovieLayer") != nil);
    if (NSClassFromString(@"QTMovieLayer")) {
        QTMovieLayer *layer = [QTMovieLayer layerWithMovie:movie];
        QTMovieLayer *plain = [[QTMovieLayer alloc] initWithMovie:nil];
        [plain setMovie:movie];
        printf("movie layer: movie %d rate %.1f set %d is a layer %d\n", [layer movie] == movie, [movie rate], [plain movie] == movie,
               [layer isKindOfClass:[CALayer class]]);
    }
    QTMovieView *view = [[QTMovieView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    [view setMovie:movie];
    printf("movie view actions %d %d %d %d\n", [view respondsToSelector:@selector(add:)], [view respondsToSelector:@selector(addScaled:)],
           [view respondsToSelector:@selector(replace:)], [view respondsToSelector:@selector(trim:)]);
    printf("not editable: cut %s trim %s add scaled %s\n", raised(^{ [view cut:nil]; }), raised(^{ [view trim:nil]; }),
           raised(^{ [view addScaled:nil]; }));
    [pool release];
    return 0;
}
