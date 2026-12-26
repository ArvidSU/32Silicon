#import <Foundation/Foundation.h>
#include <stdio.h>

static NSString *const kListKey = @"ListKey";
static NSString *const kShelfName = @"ShelfList";

@interface Watcher : NSObject {
@public
    int same;
}
@end

@implementation Watcher
- (void)changed:(NSNotification *)note
{
    same = [[note userInfo] objectForKey:kListKey] == kShelfName;
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:kShelfName, kListKey, nil];
    printf("dictionary value same %d\n", [d objectForKey:kListKey] == kShelfName);
    NSArray *a = [NSArray arrayWithObject:kShelfName];
    printf("array element same %d\n", [a objectAtIndex:0] == kShelfName);
    NSMutableDictionary *m = [NSMutableDictionary dictionary];
    [m setObject:kShelfName forKey:kListKey];
    printf("mutable value same %d\n", [m objectForKey:kListKey] == kShelfName);
    printf("copy same %d\n", [kShelfName copy] == kShelfName);
    Watcher *w = [[Watcher alloc] init];
    [[NSNotificationCenter defaultCenter] addObserver:w selector:@selector(changed:) name:@"Changed" object:nil];
    [[NSNotificationCenter defaultCenter] postNotificationName:@"Changed" object:nil userInfo:d];
    printf("notification value same %d\n", w->same);
    [pool release];
    return 0;
}
