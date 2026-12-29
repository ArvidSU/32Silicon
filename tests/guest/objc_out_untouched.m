#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

/* Out-parameters a method leaves alone, as programs that never set them pass them: whatever was on the stack. */

static id gone(int k)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    id old = nil;
    switch (k) {
    case 0: old = [NSError errorWithDomain:@"old" code:1 userInfo:nil]; break;
    case 1: old = [NSMutableString stringWithFormat:@"an old string that is long enough %d", k]; break;
    case 2: old = [NSMutableDictionary dictionaryWithObject:@"a" forKey:@"b"]; break;
    case 3: old = [NSMutableData dataWithLength:100]; break;
    }
    [pool drain];
    return old;
}

static const char *text(id object)
{
    return object ? [[object description] UTF8String] : "nil";
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSDictionary *plist = [NSDictionary dictionaryWithObjectsAndKeys:@"one", @"first", [NSNumber numberWithInt:2], @"second", nil];
    for (int k = 0; k < 4; ++k) {
        NSString *problem = gone(k);
        NSData *data = [NSPropertyListSerialization dataFromPropertyList:plist format:NSPropertyListXMLFormat_v1_0 errorDescription:&problem];
        printf("%d data %d\n", k, [data length] > 100);
        problem = gone(k);
        NSPropertyListFormat format = 0;
        id back = [NSPropertyListSerialization propertyListFromData:data mutabilityOption:NSPropertyListImmutable format:&format
                                                    errorDescription:&problem];
        printf("%d back %d format %d\n", k, [back isEqual:plist], (int)format);

        NSError *error = gone(k);
        NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"untouched-%d", (int)getpid()]];
        printf("%d write %d\n", k, [data writeToFile:path options:0 error:&error]);
        error = gone(k);
        printf("%d read %d\n", k, [[NSData dataWithContentsOfFile:path options:0 error:&error] isEqual:data]);
        error = gone(k);
        printf("%d attributes %d\n", k, [[[NSFileManager defaultManager] attributesOfItemAtPath:path error:&error] fileSize] == [data length]);
        error = gone(k);
        printf("%d remove %d\n", k, [[NSFileManager defaultManager] removeItemAtPath:path error:&error]);

        NSScanner *scanner = [NSScanner scannerWithString:@"word 12"];
        NSString *part = gone(k);
        printf("%d scan %d\n", k, [scanner scanString:@"other" intoString:&part]);
        part = gone(k);
        printf("%d digits %d\n", k, [scanner scanCharactersFromSet:[NSCharacterSet decimalDigitCharacterSet] intoString:&part]);
        part = gone(k);
        BOOL ok = [scanner scanUpToString:@" " intoString:&part];
        printf("%d word %d %s\n", k, ok, text(part));
    }

    NSString *kept = @"kept";
    int number = -7;
    float fraction = 1.5f;
    long long large = 0x7fffffff;
    NSScanner *scanner = [NSScanner scannerWithString:@"letters"];
    printf("none %d %d %d %d", [scanner scanInt:&number], [scanner scanFloat:&fraction], [scanner scanLongLong:&large],
           [scanner scanString:@"x" intoString:&kept]);
    printf(" left %d %g %lld %s\n", number, fraction, large, text(kept));

    NSError *first = nil, *second;
    [NSData dataWithContentsOfFile:@"/no/such/file" options:0 error:&first];
    second = first;
    printf("read %d ", [[NSData dataWithContentsOfFile:@"/etc/hosts" options:0 error:&second] length] > 0);
    printf("and the error stays %d %s %d\n", second == first, [[second domain] UTF8String], (int)[second code]);
    [pool drain];
    return 0;
}
