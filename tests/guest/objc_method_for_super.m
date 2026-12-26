// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface Counter : NSObject {
    int calls;
}
@end

@implementation Counter
- (NSString *)description
{
    if (++calls > 3) return @"recursed";
    IMP imp = [NSObject instanceMethodForSelector:_cmd];
    NSString *inherited = ((NSString * (*)(id, SEL))imp)(self, _cmd);
    return [NSString stringWithFormat:@"counter(%d) %@", calls, [inherited hasPrefix:@"<Counter"] ? @"inherited" : inherited];
}
@end

@interface Panel : NSView {
    int depth;
}
@end

@implementation Panel
- (NSRect)frame
{
    if (++depth > 3) return NSZeroRect;
    IMP imp = [NSView instanceMethodForSelector:_cmd];
    NSRect r = ((NSRect(*)(id, SEL))imp)(self, _cmd);
    --depth;
    return NSInsetRect(r, 1, 2);
}

- (BOOL)isFlipped
{
    IMP imp = [NSView instanceMethodForSelector:_cmd];
    return !((BOOL(*)(id, SEL))imp)(self, _cmd);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Counter *counter = [[Counter alloc] init];
    printf("%s\n", [[counter description] UTF8String]);
    Panel *panel = [[Panel alloc] initWithFrame:NSMakeRect(10, 20, 100, 50)];
    NSRect r = [panel frame];
    printf("frame %.0f %.0f %.0f %.0f flipped %d\n", r.origin.x, r.origin.y, r.size.width, r.size.height, [panel isFlipped]);
    [panel release];
    [counter release];
    [pool release];
    return 0;
}
