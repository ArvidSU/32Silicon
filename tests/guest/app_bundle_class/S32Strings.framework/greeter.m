#import <Foundation/Foundation.h>

@interface S32Greeter : NSObject
+ (NSString *)greeting;
@end

@implementation S32Greeter
+ (NSString *)greeting
{
    return NSLocalizedStringFromTableInBundle(@"Hello", @"Greeting", [NSBundle bundleForClass:self], nil);
}
@end
