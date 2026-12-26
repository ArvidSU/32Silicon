// sdk: 10.6
// A program that starts itself again, as Firefox does after its profile window. AppKit opens arguments that are no options as
// documents, and the second copy was given none.
#import <Cocoa/Cocoa.h>
#include <crt_externs.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>

@interface Watcher : NSObject
@end
@implementation Watcher
- (BOOL)application:(NSApplication *)app openFile:(NSString *)name
{
    printf("asked to open a file\n");
    return YES;
}
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    printf("launched\n");
    [self performSelector:@selector(leave) withObject:nil afterDelay:0.5];
}
- (void)leave
{
    fflush(stdout);
    exit(0);
}
@end

int main(int argc, char **argv)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    if (!getenv("SECOND_COPY")) {
        char *again[] = {argv[0], "-colour", "blue", NULL};
        pid_t pid = 0;
        int status = 0;
        setenv("SECOND_COPY", "1", 1);
        fflush(stdout);
        printf("start: %d\n", posix_spawn(&pid, argv[0], NULL, NULL, again, *_NSGetEnviron()));
        fflush(stdout);
        waitpid(pid, &status, 0);
        printf("second copy ended with %d\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
        return 0;
    }
    NSArray *given = [[NSProcessInfo processInfo] arguments];
    printf("arguments: %d, main has %d\n", (int)[given count], argc);
    for (int k = 1; k < argc; ++k)
        printf("  %s %s\n", argv[k], k < (int)[given count] ? [[given objectAtIndex:k] UTF8String] : "none");
    printf("first is the program: %d\n", [[given objectAtIndex:0] isEqual:[NSString stringWithUTF8String:argv[0]]]);
    printf("option: %s\n", [[[NSUserDefaults standardUserDefaults] stringForKey:@"colour"] UTF8String]);
    [NSApplication sharedApplication];
    [NSApp setDelegate:[[Watcher alloc] init]];
    [NSApp run];
    [pool drain];
    return 0;
}
