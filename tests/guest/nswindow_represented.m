// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

static int calls;
static NSString *last;

@interface ProjectWindow : NSWindow
@end

@implementation ProjectWindow
- (void)setRepresentedFilename:(NSString *)path
{
    ++calls;
    [last release];
    last = [path copy];
    [super setRepresentedFilename:path];
}
@end

@interface ProjectDocument : NSDocument
@end

@implementation ProjectDocument
- (NSData *)dataOfType:(NSString *)type error:(NSError **)error
{
    return [NSData data];
}

- (BOOL)readFromData:(NSData *)data ofType:(NSString *)type error:(NSError **)error
{
    return YES;
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
    NSString *path = [[NSString stringWithUTF8String:dir] stringByAppendingPathComponent:@"Represented Project.txt"];
    [[NSData data] writeToFile:path atomically:NO];

    ProjectWindow *window = [[ProjectWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 100)
                                                             styleMask:NSTitledWindowMask | NSClosableWindowMask
                                                               backing:NSBackingStoreBuffered defer:YES];
    NSWindowController *controller = [[NSWindowController alloc] initWithWindow:window];
    ProjectDocument *document = [[ProjectDocument alloc] init];
    [document setFileURL:[NSURL fileURLWithPath:path]];
    [document addWindowController:controller];
    [controller synchronizeWindowTitleWithDocumentName];
    printf("document window: override called %d, last %s, window %s\n", calls > 0,
           [[last lastPathComponent] UTF8String], [[[window representedFilename] lastPathComponent] UTF8String]);

    calls = 0;
    [window setRepresentedFilename:path];
    printf("direct call: override called %d time\n", calls);

    calls = 0;
    ProjectWindow *other = [[ProjectWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 100)
                                                            styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered
                                                                defer:YES];
    [other setRepresentedURL:nil];
    printf("no file: override called %d, last empty %d\n", calls > 0, last && [last length] == 0);

    NSWindow *plain = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 100) styleMask:NSTitledWindowMask
                                                    backing:NSBackingStoreBuffered defer:YES];
    calls = 0;
    [plain setRepresentedURL:[NSURL fileURLWithPath:path]];
    printf("plain window: override called %d, filename %s\n", calls,
           [[[plain representedFilename] lastPathComponent] UTF8String]);

    [document removeWindowController:controller];
    [controller release];
    [document release];
    [window release];
    [other release];
    [plain release];
    unlink([path fileSystemRepresentation]);
    [pool release];
    return 0;
}
