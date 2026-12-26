// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface IvarPartner : NSObject
@end

@implementation IvarPartner
@end

@interface IvarOwner : NSObject {
    IvarPartner *_partner;
    IvarPartner *plain;
    IvarPartner *_spare;
    int awoke;
}
@end

@implementation IvarOwner
- (void)awakeFromNib
{
    ++awoke;
}

- (void)report
{
    printf("_partner %d plain %d _spare %d different %d awoke %d\n", [_partner isKindOfClass:[IvarPartner class]],
           [plain isKindOfClass:[IvarPartner class]], [_spare isKindOfClass:[IvarPartner class]], _partner != plain, awoke);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSNib *nib = [[NSNib alloc] initWithContentsOfURL:[NSURL fileURLWithPath:@"objc_nib_ivars.nib"]];
    IvarOwner *owner = [[IvarOwner alloc] init];
    NSArray *objects = nil;
    BOOL ok = [nib instantiateNibWithOwner:owner topLevelObjects:&objects];
    printf("loaded %d\n", (int)ok);
    [owner report];
    [nib release];
    [pool release];
    return 0;
}
