#import <Foundation/Foundation.h>
#include <stdio.h>

@interface AppThing : NSObject
@end
@implementation AppThing
@end

@interface NSObject (Greeter)
+ (NSString *)greeting;
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSBundle *main = [NSBundle mainBundle];
    Class greeter = NSClassFromString(@"S32Greeter");
    NSBundle *found = greeter ? [NSBundle bundleForClass:greeter] : nil;
    printf("framework class bundle: %s, identifier %s\n", [[[found bundlePath] lastPathComponent] UTF8String],
           [[found bundleIdentifier] UTF8String]);
    printf("lookup from the app: %s\n", [[found localizedStringForKey:@"Hello" value:@"missing" table:@"Greeting"] UTF8String]);
    printf("lookup inside the framework: %s\n", greeter ? [[greeter greeting] UTF8String] : "(no class)");
    printf("app class bundle is the main bundle %d\n", [NSBundle bundleForClass:[AppThing class]] == main);
    printf("host class bundle: %s\n", [[[[NSBundle bundleForClass:[NSString class]] bundlePath] lastPathComponent] UTF8String]);
    [pool release];
    return 0;
}
