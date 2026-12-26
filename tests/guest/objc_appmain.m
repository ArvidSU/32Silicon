#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface Launcher : NSObject
@end

@implementation Launcher
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    printf("launched %s %d\n", [NSStringFromClass([NSApp class]) UTF8String], (int)([NSApp delegate] == (id)self));
    NSLog(@"log line %@ %d", @"with object", 5);
    fflush(stdout);
    exit(0);
}
@end

int main(int argc, char **argv)
{
    [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    [NSApp setDelegate:(id)[[Launcher alloc] init]];
    printf("starting\n");
    return NSApplicationMain(argc, (const char **)argv);
}
