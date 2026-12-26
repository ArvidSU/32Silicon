// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NibPartner : NSObject
- (NSString *)greeting;
@end

@implementation NibPartner
- (NSString *)greeting
{
    return @"hello from the partner";
}
@end

@interface NibController : NSObject {
    NibPartner *partner;
    int awoke;
}
- (NibPartner *)partner;
- (int)awoke;
@end

@implementation NibController
- (void)awakeFromNib
{
    ++awoke;
    printf("awake, partner says %s\n", [[partner greeting] UTF8String]);
}

- (NibPartner *)partner
{
    return partner;
}

- (int)awoke
{
    return awoke;
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSNib *nib = [[NSNib alloc] initWithContentsOfURL:[NSURL fileURLWithPath:@"objc_nib.nib"]];
    NSArray *objects = nil;
    BOOL ok = [nib instantiateNibWithOwner:nil topLevelObjects:&objects];
    NibController *controller = nil;
    int partners = 0;
    for (id object in objects) {
        if ([object isKindOfClass:[NibController class]]) controller = object;
        if ([object isKindOfClass:[NibPartner class]]) ++partners;
    }
    printf("loaded %d controller %d partners %d\n", (int)ok, controller != nil, partners);
    printf("outlet %d awoke %d class %s\n", [[controller partner] isKindOfClass:[NibPartner class]], [controller awoke],
           [NSStringFromClass([controller class]) UTF8String]);
    [nib release];
    [pool release];
    return 0;
}
