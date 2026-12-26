// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *text(id value) { return value ? [[value description] UTF8String] : "(null)"; }

@interface Ticker : NSObject {
@public
    int ticks;
    NSTimeInterval last;
}
@end
@implementation Ticker
- (void)tick:(NSTimer *)timer
{
    ++ticks;
    if (ticks == 1) printf("[tick valid %d interval %.3f info %s]", [timer isValid], [timer timeInterval], text([timer userInfo]));
    if (ticks == 3) [timer invalidate];
}
- (void)once { printf("[once]"); }
- (int)add:(int)a to:(short)b with:(double)c { return a + b + (int)c; }
@end

static void strings(void)
{
    static const unichar letters[] = {'h', 0xe9, 0x4e2d, 'z', 0};
    NSString *s = [NSString stringWithCharacters:letters length:4], *other = [[[NSString alloc] initWithCharacters:letters length:3] autorelease];
    printf("characters %s %s %lu %lu\n", [s UTF8String], [other UTF8String], (unsigned long)[s length], (unsigned long)[other length]);
    static const NSStringEncoding codes[] = {NSUTF8StringEncoding, NSASCIIStringEncoding, NSISOLatin1StringEncoding, NSMacOSRomanStringEncoding,
                                             NSUnicodeStringEncoding, NSUTF16LittleEndianStringEncoding, NSUTF32StringEncoding, NSShiftJISStringEncoding};
    for (int k = 0; k < 8; ++k) {
        char room[32];
        memset(room, '#', sizeof(room));
        BOOL ok = [s getCString:room maxLength:16 encoding:codes[k]];
        const char *c = [s cStringUsingEncoding:codes[k]];
        printf("encoding %lx bytes %lu most %lu get %d c %d can %d", (unsigned long)codes[k], (unsigned long)[s lengthOfBytesUsingEncoding:codes[k]],
               (unsigned long)[s maximumLengthOfBytesUsingEncoding:codes[k]], ok, c != NULL, [s canBeConvertedToEncoding:codes[k]]);
        if (ok) for (int b = 0; b < 12; ++b) printf(" %02x", (unsigned char)room[b]);
        NSData *data = [s dataUsingEncoding:codes[k] allowLossyConversion:YES];
        NSString *back = [[[NSString alloc] initWithData:data encoding:codes[k]] autorelease];
        printf(" lossy %lu back %s\n", (unsigned long)[data length], back ? [back UTF8String] : "(null)");
    }
    char small[8];
    for (int most = 0; most < 7; ++most) {
        memset(small, '#', sizeof(small));
        BOOL ok = [@"abcd" getCString:small maxLength:most encoding:NSUTF8StringEncoding];
        printf("most %d get %d %.8s|", most, ok, small[0] ? small : "-");
    }
    printf("\n");
    memset(small, '#', sizeof(small));
    printf("two byte letter cut %d", [@"ab\u00e9" getCString:small maxLength:4 encoding:NSUTF8StringEncoding]);
    printf(" %02x %02x %02x %02x\n", (unsigned char)small[0], (unsigned char)small[1], (unsigned char)small[2], (unsigned char)small[3]);
    printf("utf8 bad %s good %s cstring %s %s\n", text([[[NSString alloc] initWithUTF8String:"a\xff"] autorelease]),
           text([[[NSString alloc] initWithUTF8String:"a\xc3\xa9"] autorelease]), text([NSString stringWithCString:"plain"]),
           text([[[NSString alloc] initWithCString:"other"] autorelease]));
    NSMutableString *m = [NSMutableString stringWithCapacity:4];
    [m appendString:@"one two three"];
    [m deleteCharactersInRange:NSMakeRange(3, 4)];
    printf("deleted '%s'", [m UTF8String]);
    [m insertString:@"[x]" atIndex:0];
    [m replaceCharactersInRange:NSMakeRange(1, 1) withString:@"yy"];
    printf(" '%s' replaced %lu '%s'\n", [m UTF8String], (unsigned long)[m replaceOccurrencesOfString:@"e" withString:@"EE" options:0 range:NSMakeRange(0, [m length])], [m UTF8String]);
    @try {
        [m deleteCharactersInRange:NSMakeRange(5, 100)];
    } @catch (NSException *e) {
        printf("delete too much: %s\n", [[e name] UTF8String]);
    }
}

static void data(void)
{
    NSMutableData *d = [NSMutableData dataWithCapacity:100];
    printf("capacity length %lu", (unsigned long)[d length]);
    [d appendBytes:"hello" length:5];
    [d appendBytes:" there" length:7];
    ((char *)[d mutableBytes])[0] = 'J';
    printf(" %s %lu", (const char *)[d bytes], (unsigned long)[d length]);
    [d setLength:20];
    printf(" grown %d", ((const char *)[d bytes])[19]);
    char out[8] = "#######";
    [d getBytes:out length:5];
    printf(" got %s", out);
    [d getBytes:out range:NSMakeRange(6, 3)];
    printf(" range %s", out);
    [d replaceBytesInRange:NSMakeRange(0, 5) withBytes:"XY" length:2];
    printf(" replaced %s %lu\n", (const char *)[d bytes], (unsigned long)[d length]);
    static char fixed[] = "fixed memory";
    char *owned = malloc(100000);
    memset(owned, 'o', 100000);
    NSData *borrowed = [NSData dataWithBytesNoCopy:fixed length:12 freeWhenDone:NO], *taken = [NSData dataWithBytesNoCopy:owned length:100000 freeWhenDone:YES];
    printf("no copy same %d %d", [borrowed bytes] == fixed, [taken bytes] == owned);
    fixed[0] = 'F';
    printf(" seen %.5s", (const char *)[borrowed bytes]);
    NSData *copy = [[borrowed copy] autorelease];
    printf(" copy same %d equal %d %s\n", [copy bytes] == fixed, [copy isEqualToData:borrowed], text([borrowed subdataWithRange:NSMakeRange(0, 5)]));
}

static void collections(void)
{
    NSMutableArray *a = [NSMutableArray arrayWithCapacity:3];
    [a addObject:@"b"];
    [a insertObject:@"a" atIndex:0];
    [a insertObject:@"c" atIndex:2];
    [a addObject:@"a"];
    printf("array %s", text([a componentsJoinedByString:@","]));
    [a removeObject:@"a"];
    printf(" without a %s", text([a componentsJoinedByString:@","]));
    [a removeObject:@"zz"];
    [a insertObject:@"z" atIndex:1];
    [a exchangeObjectAtIndex:0 withObjectAtIndex:2];
    [a replaceObjectAtIndex:1 withObject:@"Q"];
    NSArray *copy = [NSArray arrayWithArray:a];
    [a removeAllObjects];
    printf(" copy %s count %lu\n", text([copy componentsJoinedByString:@","]), (unsigned long)[a count]);
    const char *bad[2] = {"insert past", "nil"};
    for (int k = 0; k < 2; ++k)
        @try {
            [a insertObject:k ? nil : @"x" atIndex:k ? 0 : 5];
        } @catch (NSException *e) {
            printf("%s: %s\n", bad[k], [[e name] UTF8String]);
        }
    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithCapacity:2];
    [d setObject:@"1" forKey:@"one"];
    [d setObject:@"2" forKey:@"two"];
    [d setObject:@"3" forKey:@"three"];
    printf("keys %s", text([[[d allKeys] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]));
    printf(" for 2 %s", text([[d allKeysForObject:@"2"] componentsJoinedByString:@","]));
    [d removeObjectForKey:@"two"];
    NSMutableDictionary *started = [[[NSMutableDictionary alloc] initWithCapacity:9] autorelease];
    [started addEntriesFromDictionary:d];
    printf(" started %lu\n", (unsigned long)[started count]);
    printf("numbers %lu %lu %lu %s\n", (unsigned long)[[NSNumber numberWithInt:-1] unsignedIntegerValue], (unsigned long)[[NSNumber numberWithDouble:3.99] unsignedIntegerValue],
           (unsigned long)[[NSNumber numberWithUnsignedInt:4000000000u] unsignedIntegerValue], text([NSNumber numberWithUnsignedInteger:3000000000u]));
}

static void timers(void)
{
    Ticker *t = [[[Ticker alloc] init] autorelease];
    NSTimer *timer = [NSTimer scheduledTimerWithTimeInterval:0.01 target:t selector:@selector(tick:) userInfo:@"info" repeats:YES];
    printf("timer valid %d interval %.2f due %d ", [timer isValid], [timer timeInterval], [[timer fireDate] timeIntervalSinceNow] < 0.02);
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:5];
    while ([timer isValid] && [end timeIntervalSinceNow] > 0) [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:end];
    printf(" ticks %d valid %d\n", t->ticks, [timer isValid]);
    Ticker *u = [[[Ticker alloc] init] autorelease];
    timer = [NSTimer timerWithTimeInterval:0 target:u selector:@selector(tick:) userInfo:nil repeats:NO];
    printf("zero interval %g ", [timer timeInterval]);
    [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSEventTrackingRunLoopMode];
    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate distantPast]];
    printf("other mode %d ", u->ticks);
    [[NSRunLoop currentRunLoop] runMode:NSEventTrackingRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:1]];
    printf("its mode %d valid %d\n", u->ticks, [timer isValid]);
    NSInvocation *call = [NSInvocation invocationWithMethodSignature:[u methodSignatureForSelector:@selector(once)]];
    [call setTarget:u];
    [call setSelector:@selector(once)];
    timer = [NSTimer scheduledTimerWithTimeInterval:0.001 invocation:call repeats:NO];
    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:1]];
    printf(" invocation timer valid %d\n", [timer isValid]);
    NSMethodSignature *s = [u methodSignatureForSelector:@selector(add:to:with:)];
    call = [NSInvocation invocationWithMethodSignature:s];
    int a = 5, sum = 0;
    short b = -2;
    double c = 7.5;
    [call setSelector:@selector(add:to:with:)];
    [call setArgument:&a atIndex:2];
    [call setArgument:&b atIndex:3];
    [call setArgument:&c atIndex:4];
    [call invokeWithTarget:u];
    [call getReturnValue:&sum];
    printf("signature %lu frame %lu return %s %lu arg 3 %s 4 %s same %d sum %d\n", (unsigned long)[s numberOfArguments], (unsigned long)[s frameLength], [s methodReturnType],
           (unsigned long)[s methodReturnLength], [s getArgumentTypeAtIndex:3], [s getArgumentTypeAtIndex:4], [[call methodSignature] isEqual:s], sum);
    printf("past %.0f future %.0f 1970 %.1f %.0f\n", [[NSDate distantPast] timeIntervalSinceReferenceDate], [[NSDate distantFuture] timeIntervalSinceReferenceDate],
           [[NSDate dateWithTimeIntervalSinceReferenceDate:12.5] timeIntervalSince1970], [[NSDate dateWithTimeIntervalSince1970:0] timeIntervalSinceReferenceDate]);
}

static void files(void)
{
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *start = [fm currentDirectoryPath], *root = [NSString stringWithFormat:@"%@/s32-files-%d", NSTemporaryDirectory(), getpid()];
    NSError *error = nil;
    NSString *deep = [root stringByAppendingPathComponent:@"a/b/c"];
    printf("start %d", [start isEqualToString:[[NSProcessInfo processInfo] environment] ? start : nil]);
    printf(" shallow %d", [fm createDirectoryAtPath:deep withIntermediateDirectories:NO attributes:nil error:&error]);
    printf(" %s %ld under %s", text([error domain]), (long)[error code], text([[[error userInfo] objectForKey:NSUnderlyingErrorKey] domain]));
    printf(" deep %d again %d", [fm createDirectoryAtPath:deep withIntermediateDirectories:YES attributes:[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:0700] forKey:NSFilePosixPermissions] error:&error],
           [fm createDirectoryAtPath:deep withIntermediateDirectories:YES attributes:nil error:NULL]);
    printf(" existing %d", [fm createDirectoryAtPath:deep withIntermediateDirectories:NO attributes:nil error:&error]);
    printf(" %s %ld\n", text([error domain]), (long)[error code]);
    printf("change %d", [fm changeCurrentDirectoryPath:root]);
    printf(" now %s missing %d still %s\n", [[[fm currentDirectoryPath] lastPathComponent] hasPrefix:@"s32-files-"] ? "there" : "elsewhere", [fm changeCurrentDirectoryPath:@"nowhere"],
           [[[fm currentDirectoryPath] lastPathComponent] hasPrefix:@"s32-files-"] ? "there" : "elsewhere");
    printf("write %d contents %s missing %s folder %s\n", [fm createFileAtPath:@"file" contents:[@"text" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil], text([fm contentsAtPath:@"file"]),
           text([fm contentsAtPath:@"none"]), text([fm contentsAtPath:@"a"]));
    NSDictionary *about = [fm attributesOfItemAtPath:@"a/b" error:NULL];
    printf("folder type %s permissions %lo\n", text([about fileType]), (unsigned long)[about filePosixPermissions]);
    about = [fm attributesOfItemAtPath:@"file" error:NULL];
    printf("file size %llu type %s created %d hidden extension %d code %lu\n", [about fileSize], text([about fileType]), fabs([[about fileCreationDate] timeIntervalSinceNow]) < 100, [about fileExtensionHidden], (unsigned long)[about fileHFSCreatorCode]);
    [fm changeCurrentDirectoryPath:start];
    printf("removed %d\n", [fm removeItemAtPath:root error:NULL]);
}

static void bundles(void)
{
    NSBundle *app = [NSBundle mainBundle], *kit = [NSBundle bundleForClass:[NSView class]];
    printf("app id %s info %d executable %s key %s\n", text([app bundleIdentifier]), [app infoDictionary] != nil, text([[app executablePath] lastPathComponent]) ? "yes" : "no", text([app objectForInfoDictionaryKey:@"Nothing"]));
    printf("kit id %s path %s executable %s key %s class %d none %d plugins %d\n", text([kit bundleIdentifier]), text([[kit bundlePath] lastPathComponent]), text([[kit executablePath] lastPathComponent]),
           text([kit objectForInfoDictionaryKey:@"CFBundleName"]), [kit classNamed:@"NSView"] == [NSView class], [app classNamed:@"NoSuchClass"] != Nil, [kit builtInPlugInsPath] != nil);
    printf("text %s %s %s\n", text([app localizedStringForKey:@"key" value:@"fallback" table:nil]), text([app localizedStringForKey:@"key" value:nil table:nil]), text([app localizedStringForKey:nil value:nil table:nil]));
    printf("system %d process %d named %d\n", [[[NSProcessInfo processInfo] operatingSystemVersionString] hasPrefix:@"Version 10."], [[NSProcessInfo processInfo] processIdentifier] == getpid(), [[[NSProcessInfo processInfo] processName] length] > 0);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    strings();
    data();
    collections();
    timers();
    files();
    bundles();
    [pool drain];
    return 0;
}
