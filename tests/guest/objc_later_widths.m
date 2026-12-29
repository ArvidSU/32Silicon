// sdk: 10.6
/* Methods that came after 10.6 with 64-bit options, counts and times, and one with a CGFloat; the constant of 10.7's random numbers. */
#import <Cocoa/Cocoa.h>
#include <dlfcn.h>
#include <stdio.h>

@interface NSProcessInfo (Later)
- (id)beginActivityWithOptions:(uint64_t)options reason:(NSString *)reason;
- (void)endActivity:(id)activity;
- (void)performActivityWithOptions:(uint64_t)options reason:(NSString *)reason usingBlock:(void (^)(void))block;
@end
@interface NSTimer (Later)
- (void)setTolerance:(NSTimeInterval)tolerance;
- (NSTimeInterval)tolerance;
@end
@interface NSObject (Later)
+ (NSString *)stringFromByteCount:(long long)count countStyle:(NSInteger)style;
- (void)setSpacing:(CGFloat)spacing;
- (CGFloat)spacing;
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSProcessInfo *info = [NSProcessInfo processInfo];
    uint64_t awake = 1ull << 40 | 1 << 20 | 1 << 15 | 1 << 14;
    id activity = [info beginActivityWithOptions:awake reason:@"a game is running"];
    printf("activity %d\n", activity != nil);
    [info endActivity:activity];
    __block int ran = 0;
    [info performActivityWithOptions:awake reason:@"once more" usingBlock:^{ ++ran; }];
    printf("performed %d\n", ran);
    NSTimer *timer = [NSTimer timerWithTimeInterval:60 target:info selector:@selector(processName) userInfo:nil repeats:YES];
    [timer setTolerance:7.25];
    printf("tolerance %g\n", [timer tolerance]);
    printf("%s\n", [[NSClassFromString(@"NSByteCountFormatter") stringFromByteCount:5000000000ll countStyle:0] UTF8String]);
    [NSApplication sharedApplication];
    id stack = [[NSClassFromString(@"NSStackView") alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    [stack setSpacing:12.5];
    printf("spacing %g\n", [stack spacing]);
    uint8_t bytes[32] = {0};
    const void *const *standard = dlsym(RTLD_DEFAULT, "kSecRandomDefault");
    int (*random_bytes)(const void *, size_t, uint8_t *) = dlsym(RTLD_DEFAULT, "SecRandomCopyBytes");
    int sum = 0, failed = random_bytes(*standard, sizeof(bytes), bytes);
    for (size_t k = 0; k < sizeof(bytes); ++k) sum += bytes[k];
    printf("random numbers %d %d\n", failed, sum > 0);
    [pool drain];
    return 0;
}
