// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>

static void tell(const char *what, NSException *e)
{
    NSString *reason = [e reason];
    NSRange at = [reason rangeOfString:@"0x"];
    if (at.length) reason = [[reason substringToIndex:at.location] stringByAppendingString:@"0x..."];
    printf("%s: %s: %s\n", what, [[e name] UTF8String], reason ? [reason UTF8String] : "(null)");
}

#define TRY(what, ...) \
    @try { \
        __VA_ARGS__; \
        printf("%s: nothing\n", what); \
    } @catch (NSException *e) { \
        tell(what, e); \
    }

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *s = [NSString stringWithFormat:@"one %s", "three"], *none = nil;
    NSMutableString *m = [NSMutableString stringWithString:@"one three"];
    NSArray *a = [NSArray arrayWithObjects:@"a", @"b", nil], *one = [NSArray arrayWithObject:@"a"], *empty = [NSArray array];
    NSMutableArray *ma = [NSMutableArray arrayWithArray:a];
    NSDictionary *d = [NSDictionary dictionaryWithObject:@"v" forKey:@"k"];
    NSMutableDictionary *md = [NSMutableDictionary dictionaryWithDictionary:d];
    NSMutableSet *set = [NSMutableSet setWithObject:@"x"];
    NSData *data = [NSData dataWithBytes:"0123456789" length:10];
    NSMutableData *mdata = [NSMutableData dataWithData:data];
    TRY("character", [s characterAtIndex:50]);
    TRY("constant character", [@"abc" characterAtIndex:3]);
    TRY("mutable character", [m characterAtIndex:50]);
    TRY("substring", [s substringWithRange:NSMakeRange(5, 100)]);
    TRY("constant substring", [@"abc" substringWithRange:NSMakeRange(5, 100)]);
    TRY("from", [s substringFromIndex:100]);
    TRY("to", [s substringToIndex:100]);
    TRY("range of", [s rangeOfString:none]);
    TRY("append nil", [m appendString:none]);
    TRY("by appending nil", [s stringByAppendingString:none]);
    TRY("delete", [m deleteCharactersInRange:NSMakeRange(5, 100)]);
    TRY("replace", [m replaceCharactersInRange:NSMakeRange(5, 100) withString:@"x"]);
    TRY("replace with nil", [m replaceCharactersInRange:NSMakeRange(0, 1) withString:none]);
    TRY("insert", [m insertString:@"x" atIndex:100]);
    TRY("insert nil", [m insertString:none atIndex:0]);
    TRY("replace occurrences", [m replaceOccurrencesOfString:@"a" withString:@"b" options:0 range:NSMakeRange(5, 100)]);
    TRY("set nil", [m setString:none]);
    TRY("init nil", [[[NSString alloc] initWithString:none] autorelease]);
    TRY("string with nil", [NSString stringWithString:none]);
    TRY("utf8 null", [NSString stringWithUTF8String:NULL]);
    TRY("components nil", [s componentsSeparatedByString:none]);
    TRY("compare nil", printf("%ld ", (long)[s compare:none]));
    TRY("path nil", [s stringByAppendingPathComponent:none]);
    TRY("get characters", { unichar u[200]; [s getCharacters:u range:NSMakeRange(5, 100)]; });
    TRY("object", [a objectAtIndex:2]);
    TRY("single object", [one objectAtIndex:1]);
    TRY("empty object", [empty objectAtIndex:0]);
    TRY("mutable object", [ma objectAtIndex:5]);
    TRY("negative object", [a objectAtIndex:-1]);
    TRY("add nil", [ma addObject:nil]);
    TRY("insert object", [ma insertObject:@"c" atIndex:9]);
    TRY("insert nil object", [ma insertObject:nil atIndex:0]);
    TRY("remove at", [ma removeObjectAtIndex:9]);
    TRY("replace object", [ma replaceObjectAtIndex:9 withObject:@"c"]);
    TRY("replace with nil object", [ma replaceObjectAtIndex:0 withObject:nil]);
    TRY("exchange", [ma exchangeObjectAtIndex:0 withObjectAtIndex:9]);
    TRY("remove range", [ma removeObjectsInRange:NSMakeRange(1, 9)]);
    TRY("subarray", [a subarrayWithRange:NSMakeRange(1, 9)]);
    TRY("array with nil", [NSArray arrayWithObject:nil]);
    TRY("remove last", [[NSMutableArray array] removeLastObject]);
    TRY("change constant", [(NSMutableArray *)a addObject:@"c"]);
    TRY("dictionary nil value", [md setObject:nil forKey:@"k"]);
    TRY("dictionary nil key", [md setObject:@"v" forKey:nil]);
    TRY("remove nil key", [md removeObjectForKey:nil]);
    TRY("object for nil", [md objectForKey:nil]);
    TRY("change constant dictionary", [(NSMutableDictionary *)d setObject:@"v" forKey:@"k"]);
    TRY("dictionary with nil", [NSDictionary dictionaryWithObject:nil forKey:@"k"]);
    TRY("counts", [NSDictionary dictionaryWithObjects:a forKeys:one]);
    TRY("set nil object", [set addObject:nil]);
    TRY("set with nil", [NSSet setWithObject:nil]);
    TRY("subdata", [data subdataWithRange:NSMakeRange(5, 100)]);
    TRY("data bytes", { char out[200]; [data getBytes:out range:NSMakeRange(5, 100)]; });
    TRY("data replace", [mdata replaceBytesInRange:NSMakeRange(50, 4) withBytes:"abcd"]);
    TRY("unknown selector", [(id)s performSelector:@selector(notThere)]);
    TRY("unknown class selector", [(id)[NSString class] performSelector:@selector(notThere:) withObject:nil]);
    TRY("undefined key", [s valueForKey:@"nothing"]);
    TRY("set undefined key", [[[[NSObject alloc] init] autorelease] setValue:@"x" forKey:@"nothing"]);
    TRY("number nil compare", printf("%ld ", (long)[[NSNumber numberWithInt:1] compare:nil]));
    TRY("raise", [NSException raise:@"Mine" format:@"%d %@", 5, @"x"]);
    TRY("parse", [NSException raise:NSParseErrorException format:@"%@", @"y"]);
    TRY("task", { NSTask *t = [[[NSTask alloc] init] autorelease]; [t setLaunchPath:@"/no/such/tool"]; [t launch]; });
    TRY("task no path", { NSTask *t = [[[NSTask alloc] init] autorelease]; [t launch]; });
    TRY("task status", { NSTask *t = [[[NSTask alloc] init] autorelease]; [t terminationStatus]; });
    TRY("handle closed", { NSFileHandle *h = [NSFileHandle fileHandleForReadingAtPath:@"/etc/passwd"]; [h closeFile]; [h readDataOfLength:4]; });
    TRY("invocation index", { NSInvocation *i = [NSInvocation invocationWithMethodSignature:[s methodSignatureForSelector:@selector(length)]]; int v = 0; [i setArgument:&v atIndex:7]; });
    TRY("signature nil", [NSInvocation invocationWithMethodSignature:nil]);
    TRY("predicate", [NSPredicate predicateWithFormat:@"a === b c"]);
    TRY("unarchive", [NSKeyedUnarchiver unarchiveObjectWithData:data]);
    TRY("old unarchive", [NSUnarchiver unarchiveObjectWithData:data]);
    TRY("menu item", [[[[NSMenu alloc] initWithTitle:@"m"] autorelease] itemAtIndex:3]);
    TRY("menu insert", [[[[NSMenu alloc] initWithTitle:@"m"] autorelease] insertItem:[[[NSMenuItem alloc] init] autorelease] atIndex:3]);
    TRY("menu nil", [[[[NSMenu alloc] initWithTitle:@"m"] autorelease] addItem:nil]);
    TRY("menu item twice", { NSMenu *n = [[[NSMenu alloc] initWithTitle:@"m"] autorelease]; NSMenuItem *i = [[[NSMenuItem alloc] init] autorelease]; [n addItem:i]; [n addItem:i]; });
    TRY("color space", [[NSColor colorWithCalibratedWhite:1 alpha:1] redComponent]);
    TRY("unlock", [[[[NSImage alloc] initWithSize:NSMakeSize(2, 2)] autorelease] unlockFocus]);
    TRY("url nil", [NSURL URLWithString:nil]);
    TRY("file url nil", [NSURL fileURLWithPath:nil]);
    TRY("index past", [[NSIndexSet indexSetWithIndex:NSNotFound] count]);
    [pool drain];
    return 0;
}
