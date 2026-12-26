// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <objc/objc-class.h>
#include <objc/objc-runtime.h>
#include <stdio.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

/* what SDLMain.m of SDL 1.2 did: an application class that takes NSApplication's place */
@interface GameApplication : NSApplication
@end
static int terminated;
@implementation GameApplication
- (void)terminate:(id)sender { ++terminated; }
- (BOOL)isGame { return YES; }
@end

@interface GameWindow : NSWindow
@end
@implementation GameWindow
- (NSString *)title { return [NSString stringWithFormat:@"<%@>", [super title]]; }
- (BOOL)canBecomeKeyWindow { return YES; }
@end

@interface OwnWindow : NSWindow
@end
@implementation OwnWindow
@end

@interface Dog : NSObject {
    int legs;
}
+ (Dog *)dog;
+ (int)kinds;
- (int)speak;
- (int)legs;
@end
@implementation Dog
+ (Dog *)dog { return [[[self alloc] init] autorelease]; }
+ (int)kinds { return 1; }
- (id)init { if ((self = [super init])) legs = 4; return self; }
- (int)speak { return 2; }
- (int)legs { return legs; }
@end

@interface Puppy : Dog
@end
@implementation Puppy
- (int)speak { return 10 + [super speak]; }
@end

@interface Wolf : Dog
@end
@implementation Wolf
+ (int)kinds { return 5 + [super kinds]; }
- (int)speak { return 100 + [super speak]; }
- (int)legs { return -[super legs]; }
@end

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [GameApplication poseAsClass:[NSApplication class]];
    NSApplication *app = [NSApplication sharedApplication];
    printf("application is a game %d same %d", [app respondsToSelector:@selector(isGame)], app == NSApp);
    [NSApp terminate:nil];
    printf(" terminate reached it %d\n", terminated);
    Dog *early = [Dog dog];
    [Wolf poseAsClass:[Dog class]];
    Dog *late = [Dog dog];
    printf("early speaks %d legs %d; late speaks %d legs %d kinds %d; puppy speaks %d legs %d kinds %d\n", [early speak], [early legs], [late speak], [late legs], [Dog kinds],
           [[Puppy dog] speak], [[Puppy dog] legs], [Puppy kinds]);
    printf("by name speaks %d original speaks %d", [[NSClassFromString(@"Dog") dog] speak], [[(id)objc_getOrigClass("Dog") dog] speak]);
    printf(" kind of %d %d\n", [late isKindOfClass:[Dog class]], [[Puppy dog] isKindOfClass:[Dog class]]);
    [GameWindow poseAsClass:[NSWindow class]];
    NSRect frame = NSMakeRect(100, 100, 200, 100);
    NSWindow *window = [[NSWindow alloc] initWithContentRect:frame styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered defer:YES];
    [window setTitle:@"text"];
    printf("window title %s", [[window title] UTF8String]);
    window = [[NSWindow alloc] initWithContentRect:frame styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:YES];
    printf(" borderless becomes key %d", [window canBecomeKeyWindow]);
    window = [[OwnWindow alloc] initWithContentRect:frame styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered defer:YES];
    [window setTitle:@"own"];
    printf(" own class %s\n", [[window title] UTF8String]);
    [pool release];
    return 0;
}
