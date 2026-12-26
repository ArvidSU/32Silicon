// sdk: 10.6
// What the names AppKit and Foundation export hold: games compare and archive them.
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define SHOW(name) printf("%s = %s\n", #name, name ? [name UTF8String] : "(null)")

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    SHOW(NSApplicationDidHideNotification); SHOW(NSApplicationDidUnhideNotification); SHOW(NSApplicationWillUnhideNotification);
    SHOW(NSBackgroundColorAttributeName); SHOW(NSUnderlineStyleAttributeName);
    SHOW(NSCalibratedRGBColorSpace); SHOW(NSCalibratedWhiteColorSpace); SHOW(NSDeviceWhiteColorSpace);
    SHOW(NSDeviceResolution); SHOW(NSFilePosixPermissions);
    SHOW(NSLocalizedDescriptionKey); SHOW(NSLocalizedFailureReasonErrorKey); SHOW(NSUnderlyingErrorKey);
    SHOW(NSOSStatusErrorDomain); SHOW(NSPOSIXErrorDomain);
    SHOW(NSPasteboardTypeString); SHOW(NSStringPboardType); SHOW(NSTIFFPboardType);
    SHOW(NSViewFrameDidChangeNotification);
    SHOW(NSWindowDidBecomeKeyNotification); SHOW(NSWindowDidBecomeMainNotification); SHOW(NSWindowDidDeminiaturizeNotification);
    SHOW(NSWindowDidExposeNotification); SHOW(NSWindowDidMiniaturizeNotification); SHOW(NSWindowDidMoveNotification);
    SHOW(NSWindowDidResignKeyNotification); SHOW(NSWindowDidResignMainNotification); SHOW(NSWindowDidResizeNotification);
    printf("versions: appkit %.2f foundation %.2f corefoundation %.2f\n", NSAppKitVersionNumber, NSFoundationVersionNumber,
           kCFCoreFoundationVersionNumber);

    NSRect r = NSMakeRect(1, 2, 3, 4), s = r;
    printf("rects equal %d", NSEqualRects(r, s));
    s.size.height = 5;
    printf(" %d empty ones %d\n", NSEqualRects(r, s), NSEqualRects(NSMakeRect(0, 0, 0, 1), NSMakeRect(0, 0, 1, 0)));
    printf("sizes equal %d %d\n", NSEqualSizes(r.size, NSMakeSize(3, 4)), NSEqualSizes(r.size, s.size));
    printf("nan equal %d\n", NSEqualSizes(NSMakeSize(0.0f / 0.0f, 1), NSMakeSize(0.0f / 0.0f, 1)));
    printf("zero point %.0f %.0f\n", NSZeroPoint.x, NSZeroPoint.y);
    printf("user name %d\n", !strcmp([NSUserName() UTF8String], getlogin() ? getlogin() : "") || [NSUserName() length] > 0);

    char *pages = NSAllocateMemoryPages(5000);
    int zero = 1;
    for (int k = 0; k < 8192; ++k) zero &= pages[k] == 0;
    printf("pages aligned %d zeroed %d\n", ((unsigned long)pages & (NSPageSize() - 1)) == 0, zero);
    memset(pages, 7, 8192);
    NSDeallocateMemoryPages(pages, 5000);
    printf("page size %u log %u round %u %u\n", (unsigned)NSPageSize(), (unsigned)NSLogPageSize(), (unsigned)NSRoundUpToMultipleOfPageSize(5000),
           (unsigned)NSRoundDownToMultipleOfPageSize(5000));

    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"s32-types.txt"];
    NSFileManager *files = [NSFileManager defaultManager];
    NSDictionary *attributes = [NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithInt:0640], NSFilePosixPermissions,
                                                                          [NSNumber numberWithUnsignedInt:'TEXT'], NSFileHFSTypeCode,
                                                                          [NSNumber numberWithUnsignedInt:'ttxt'], NSFileHFSCreatorCode, nil];
    printf("create %d\n", [files createFileAtPath:path contents:[NSData dataWithBytes:"x" length:1] attributes:attributes]);
    NSDictionary *back = [files attributesOfItemAtPath:path error:NULL];
    printf("permissions %o type %s\n", [[back objectForKey:NSFilePosixPermissions] intValue], [NSHFSTypeOfFile(path) UTF8String]);
    printf("type from code %s back %d\n", [NSFileTypeForHFSTypeCode('APPL') UTF8String], NSHFSTypeCodeFromFileType(@"'APPL'") == 'APPL');
    [files setAttributes:[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:0400] forKey:NSFilePosixPermissions] ofItemAtPath:path error:NULL];
    printf("changed to %o\n", [[[files attributesOfItemAtPath:path error:NULL] objectForKey:NSFilePosixPermissions] intValue]);
    NSString *plain = [path stringByAppendingString:@"2"];
    [@"y" writeToFile:plain atomically:NO encoding:NSASCIIStringEncoding error:NULL];
    printf("no type: %s missing file: %s\n", [[NSHFSTypeOfFile(plain) description] UTF8String],
           NSHFSTypeOfFile(@"/no/such/file") ? [NSHFSTypeOfFile(@"/no/such/file") UTF8String] : "(nil)");

    NSError *error = nil;
    [NSData dataWithContentsOfFile:@"/no/such/file" options:0 error:&error];
    NSError *under = [[error userInfo] objectForKey:NSUnderlyingErrorKey];
    printf("error %s %d under %s %d\n", [[error domain] UTF8String], (int)[error code], under ? [[under domain] UTF8String] : "-", (int)[under code]);
    printf("described %s\n", [[error localizedDescription] UTF8String]);
    error = [NSError errorWithDomain:NSPOSIXErrorDomain code:2 userInfo:nil];
    printf("posix: %s reason %s\n", [[error localizedDescription] UTF8String], [[error localizedFailureReason] UTF8String]);
    error = [NSError errorWithDomain:NSOSStatusErrorDomain code:-43 userInfo:nil];
    printf("osstatus: %s reason %s\n", [[error localizedDescription] UTF8String],
           [error localizedFailureReason] ? [[error localizedFailureReason] UTF8String] : "(nil)");
    error = [NSError errorWithDomain:@"mine" code:3
                            userInfo:[NSDictionary dictionaryWithObjectsAndKeys:@"broke", NSLocalizedDescriptionKey, @"why", NSLocalizedFailureReasonErrorKey, nil]];
    printf("mine: %s reason %s\n", [[error localizedDescription] UTF8String], [[error localizedFailureReason] UTF8String]);
    error = [NSError errorWithDomain:@"mine" code:3
                            userInfo:[NSDictionary dictionaryWithObject:@"why" forKey:NSLocalizedFailureReasonErrorKey]];
    printf("only a reason: %s\n", [[error localizedDescription] UTF8String]);
    error = [NSError errorWithDomain:@"mine" code:3 userInfo:nil];
    printf("nothing: %s\n", [[error localizedDescription] UTF8String]);
    [files removeItemAtPath:path error:NULL];
    [files removeItemAtPath:plain error:NULL];
    [pool release];
    return 0;
}
