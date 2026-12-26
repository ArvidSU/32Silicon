// Key-value observing of guest objects: observers registered through the host's KVO,
// and Cocoa bindings, hear about changes when the guest itself calls the setter, not
// only when the host does. Expected output is the same program run natively (clang -arch
// arm64).
#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface Model : NSObject {
    NSString *title;
    int count;
}
- (NSString *)title;
- (void)setTitle:(NSString *)text;
- (int)count;
- (void)setCount:(int)n;
@end

@implementation Model
- (NSString *)title
{
    return title;
}

- (void)setTitle:(NSString *)text
{
    [title autorelease];
    title = [text copy];
}

- (int)count
{
    return count;
}

- (void)setCount:(int)n
{
    count = n;
}
@end

@interface Watcher : NSObject
@end

@implementation Watcher
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
    printf("observed %s = %s\n", [path UTF8String], [[[change objectForKey:NSKeyValueChangeNewKey] description] UTF8String]);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    Model *model = [[Model alloc] init];
    Model *other = [[Model alloc] init];
    Watcher *watcher = [[Watcher alloc] init];
    [model addObserver:watcher forKeyPath:@"title" options:NSKeyValueObservingOptionNew context:NULL];
    [model addObserver:watcher forKeyPath:@"count" options:NSKeyValueObservingOptionNew context:NULL];
    [model setTitle:@"one"];
    [model setCount:3];
    [model setValue:@"two" forKey:@"title"];
    [other setTitle:@"unwatched"];
    printf("model %s %d other %s same class %d\n", [[model title] UTF8String], [model count], [[other title] UTF8String],
           [model class] == [other class]);
    [model removeObserver:watcher forKeyPath:@"title"];
    [model removeObserver:watcher forKeyPath:@"count"];
    [model setTitle:@"three"];
    printf("after removal %s\n", [[model title] UTF8String]);

    NSTextField *field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 100, 20)];
    [field bind:@"value" toObject:model withKeyPath:@"title" options:nil];
    printf("bound %s\n", [[field stringValue] UTF8String]);
    [model setTitle:@"changed by the guest"];
    printf("bound %s\n", [[field stringValue] UTF8String]);
    [field unbind:@"value"];
    [field release];
    [watcher release];
    [other release];
    [model release];
    [pool release];
    return 0;
}
