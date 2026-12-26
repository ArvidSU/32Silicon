#import <Foundation/Foundation.h>

static void show(const char *name, NSNumber *n)
{
    printf("%s '%s' text %s char %d short %d int %d unsigned %u long %ld long long %lld ulong long %llu float %g double %.12g bool %d\n", name, [n objCType], [[n description] UTF8String],
           [n charValue], [n shortValue], [n intValue], [n unsignedIntValue], [n longValue], [n longLongValue], [n unsignedLongLongValue], [n floatValue], [n doubleValue], [n boolValue]);
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    show("yes", [NSNumber numberWithBool:YES]);
    show("no", [NSNumber numberWithBool:NO]);
    show("char", [NSNumber numberWithChar:-100]);
    show("char small", [NSNumber numberWithChar:5]);
    show("uchar", [NSNumber numberWithUnsignedChar:100]);
    show("uchar big", [NSNumber numberWithUnsignedChar:200]);
    show("short", [NSNumber numberWithShort:-1000]);
    show("ushort", [NSNumber numberWithUnsignedShort:1000]);
    show("ushort big", [NSNumber numberWithUnsignedShort:60000]);
    show("int", [NSNumber numberWithInt:-100000]);
    show("uint", [NSNumber numberWithUnsignedInt:100000]);
    show("uint big", [NSNumber numberWithUnsignedInt:4000000000u]);
    show("long", [NSNumber numberWithLong:-100000]);
    show("ulong", [NSNumber numberWithUnsignedLong:100000]);
    show("ulong big", [NSNumber numberWithUnsignedLong:4000000000ul]);
    show("integer", [NSNumber numberWithInteger:-100000]);
    show("uinteger", [NSNumber numberWithUnsignedInteger:100000]);
    show("uinteger big", [NSNumber numberWithUnsignedInteger:4000000000u]);
    show("long long", [NSNumber numberWithLongLong:-100000]);
    show("long long big", [NSNumber numberWithLongLong:5000000000LL]);
    show("ulong long", [NSNumber numberWithUnsignedLongLong:100000]);
    show("ulong long big", [NSNumber numberWithUnsignedLongLong:18000000000000000000ULL]);
    show("float", [NSNumber numberWithFloat:1.5f]);
    show("float whole", [NSNumber numberWithFloat:100000]);
    show("double", [NSNumber numberWithDouble:2.25]);
    show("init int", [[[NSNumber alloc] initWithInt:100] autorelease]);
    show("init long", [[[NSNumber alloc] initWithLong:100] autorelease]);
    show("init integer", [[[NSNumber alloc] initWithInteger:100] autorelease]);
    show("init unsigned", [[[NSNumber alloc] initWithUnsignedInt:100] autorelease]);
    int i = 100;
    short s = 100;
    char ch = 100;
    long l = 100;
    long long q = 100;
    float f = 100;
    double d = 100;
    show("cf int", (NSNumber *)CFNumberCreate(NULL, kCFNumberIntType, &i));
    show("cf long", (NSNumber *)CFNumberCreate(NULL, kCFNumberLongType, &l));
    show("cf index", (NSNumber *)CFNumberCreate(NULL, kCFNumberCFIndexType, &l));
    show("cf integer", (NSNumber *)CFNumberCreate(NULL, kCFNumberNSIntegerType, &l));
    show("cf short", (NSNumber *)CFNumberCreate(NULL, kCFNumberShortType, &s));
    show("cf char", (NSNumber *)CFNumberCreate(NULL, kCFNumberCharType, &ch));
    show("cf long long", (NSNumber *)CFNumberCreate(NULL, kCFNumberLongLongType, &q));
    show("cf float", (NSNumber *)CFNumberCreate(NULL, kCFNumberFloatType, &f));
    show("cf cgfloat", (NSNumber *)CFNumberCreate(NULL, kCFNumberCGFloatType, &f));
    show("cf double", (NSNumber *)CFNumberCreate(NULL, kCFNumberDoubleType, &d));
    NSNumber *made[] = {[NSNumber numberWithChar:100], [NSNumber numberWithInt:100], [NSNumber numberWithLong:100], [NSNumber numberWithUnsignedInt:4000000000u], [NSNumber numberWithLongLong:100],
                        [NSNumber numberWithFloat:100], [NSNumber numberWithDouble:0.1], [NSNumber numberWithBool:YES]};
    for (int k = 0; k < 8; ++k)
        printf("cf type %d size %d float %d byte count %d\n", (int)CFNumberGetType((CFNumberRef)made[k]), (int)CFNumberGetByteSize((CFNumberRef)made[k]), CFNumberIsFloatType((CFNumberRef)made[k]),
               CFGetTypeID(made[k]) == CFBooleanGetTypeID());
    NSString *text = @"<plist version=\"1.0\"><array><integer>100</integer><integer>-7</integer><integer>5000000000</integer><real>1.5</real><true/></array></plist>";
    NSArray *list = [NSPropertyListSerialization propertyListFromData:[text dataUsingEncoding:NSUTF8StringEncoding] mutabilityOption:0 format:NULL errorDescription:NULL];
    for (NSNumber *n in list) show("plist", n);
    list = [@"{a = 5; b = 1.5;}" propertyList];
    printf("old plist %s\n", [[[list valueForKey:@"a"] description] UTF8String]);
    int same = 0;
    for (int k = -300; k < 300; ++k) same += [[NSNumber numberWithInt:k] hash] == (unsigned)(k < 0 ? -k : k) * 2654435761u;
    printf("hashes %d\n", same);
    printf("compare %d %d %d\n", [[NSNumber numberWithInt:1] isEqual:[NSNumber numberWithBool:YES]], [[NSNumber numberWithInt:2] isEqual:[NSNumber numberWithDouble:2]],
           (int)[[NSNumber numberWithUnsignedInt:4000000000u] compare:[NSNumber numberWithInt:1]]);
    NSScanner *scanner = [NSScanner scannerWithString:@"99999999999 12"];
    int scanned = 0;
    printf("scan %d", [scanner scanInt:&scanned]);
    printf(" %d", scanned);
    NSInteger whole = 0;
    printf(" %d", [scanner scanInteger:&whole]);
    printf(" %ld\n", (long)whole);
    printf("text %d %ld %lld\n", [@"99999999999" intValue], (long)[@"99999999999" integerValue], [@"99999999999" longLongValue]);
    [pool drain];
    return 0;
}
