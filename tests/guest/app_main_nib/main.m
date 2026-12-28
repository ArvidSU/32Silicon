#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

/* The property list names the main nib with its extension, Start.nib. */
static int awoke;

@interface NibObject : NSObject
@end
@implementation NibObject
- (void)awakeFromNib { ++awoke; }
@end

@interface Finish : NSObject
@end
@implementation Finish
- (void)now
{
    printf("the object in the main nib awoke %d\n", awoke);
    exit(0);
}
@end

int main(int argc, char **argv)
{
    [[NSAutoreleasePool alloc] init];
    [[[Finish alloc] init] performSelector:@selector(now) withObject:nil afterDelay:0.2];
    return NSApplicationMain(argc, (const char **)argv);
}
