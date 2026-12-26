// sdk: 10.6
#import <Foundation/Foundation.h>
#include <stdio.h>

static int deallocs;

@interface Quitter : NSObject
- (void)quit:(NSNotification *)note;
@end

@implementation Quitter
- (void)quit:(NSNotification *)note
{
    printf("quit: %s\n", [[note name] UTF8String]);
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [self dealloc];
}
- (void)dealloc
{
    ++deallocs;
    printf("dealloc %d\n", deallocs);
    [super dealloc];
}
@end

@interface Listener : NSObject
@end

@implementation Listener
- (void)heard:(NSNotification *)note
{
    printf("listener heard %s\n", [[note name] UTF8String]);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    Quitter *quitter = [[Quitter alloc] init];
    Listener *listener = [[Listener alloc] init];
    [center addObserver:quitter selector:@selector(quit:) name:@"Quit" object:nil];
    [center addObserver:listener selector:@selector(heard:) name:@"Quit" object:nil];
    [center postNotificationName:@"Quit" object:nil];
    printf("after post: %d dealloc\n", deallocs);
    [center postNotificationName:@"Quit" object:nil];
    printf("after second post: %d dealloc\n", deallocs);

    Quitter *plain = [[Quitter alloc] init];
    [plain dealloc];
    printf("plain: %d deallocs\n", deallocs);
    Quitter *counted = [[Quitter alloc] init];
    [counted release];
    printf("released: %d deallocs\n", deallocs);
    [center removeObserver:listener];
    [listener release];
    [pool release];
    return 0;
}
