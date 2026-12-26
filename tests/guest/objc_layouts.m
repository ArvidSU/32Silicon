#import <Foundation/Foundation.h>

typedef struct { int id; float at; } Pair;
typedef struct { char tag; double value; short list[3]; } Mixed;

@interface Target : NSObject {
    int total;
}
@end
@implementation Target
- (int)add:(int)a to:(short)b { return total = a + b; }
- (double)scale:(float)f by:(double)d { return f * d; }
- (NSRect)grow:(NSRect)r by:(float)n { return NSInsetRect(r, -n, -n); }
- (NSRange)range:(NSRange)r plus:(unsigned)n { r.length += n; return r; }
- (Pair)pair:(Pair)p { p.id++; p.at *= 2; return p; }
- (NSString *)join:(NSString *)a with:(NSString *)b { return [a stringByAppendingString:b]; }
- (BOOL)flip:(BOOL)b { return !b; }
- (long long)big:(long long)v { return v * 2; }
- (void)fill:(int *)out with:(int)v { *out = v; }
- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel
{
    if (sel == @selector(unknown:with:)) return [NSMethodSignature signatureWithObjCTypes:"i@:i@"];
    return [super methodSignatureForSelector:sel];
}
- (void)forwardInvocation:(NSInvocation *)invocation
{
    int number, result;
    NSString *text;
    [invocation getArgument:&number atIndex:2];
    [invocation getArgument:&text atIndex:3];
    printf("forwarded %s %d %s\n", [NSStringFromSelector([invocation selector]) UTF8String], number, [text UTF8String]);
    result = number * 3;
    [invocation setReturnValue:&result];
}
@end

static void type(const char *name, NSValue *v) { printf("%s '%s'\n", name, [v objCType]); }

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    type("bool", [NSNumber numberWithBool:YES]);
    type("char", [NSNumber numberWithChar:1]);
    type("uchar", [NSNumber numberWithUnsignedChar:200]);
    type("short", [NSNumber numberWithShort:1]);
    type("ushort", [NSNumber numberWithUnsignedShort:1]);
    type("int", [NSNumber numberWithInt:1]);
    type("uint", [NSNumber numberWithUnsignedInt:1]);
    type("uint big", [NSNumber numberWithUnsignedInt:4000000000u]);
    type("long", [NSNumber numberWithLong:1]);
    type("ulong", [NSNumber numberWithUnsignedLong:1]);
    type("integer", [NSNumber numberWithInteger:1]);
    type("uinteger", [NSNumber numberWithUnsignedInteger:1]);
    type("long long", [NSNumber numberWithLongLong:1]);
    type("ulong long", [NSNumber numberWithUnsignedLongLong:1]);
    type("float", [NSNumber numberWithFloat:1]);
    type("double", [NSNumber numberWithDouble:1]);
    type("decimal", [NSDecimalNumber one]);
    NSRect rect = NSMakeRect(1, 2, 3, 4);
    type("rect", [NSValue valueWithRect:rect]);
    type("point", [NSValue valueWithPoint:rect.origin]);
    type("size", [NSValue valueWithSize:rect.size]);
    type("range", [NSValue valueWithRange:NSMakeRange(3, 4)]);
    type("pointer", [NSValue valueWithPointer:&rect]);
    type("object", [NSValue valueWithNonretainedObject:pool]);
    printf("compare %d %d %d %d\n", !strcmp([[NSValue valueWithRect:rect] objCType], @encode(NSRect)), !strcmp([[NSValue valueWithPoint:rect.origin] objCType], @encode(NSPoint)),
           !strcmp([[NSValue valueWithSize:rect.size] objCType], @encode(NSSize)), !strcmp([[NSValue valueWithRange:NSMakeRange(1, 2)] objCType], @encode(NSRange)));

    struct { NSRect r; int guard; } box = {{{0, 0}, {0, 0}}, 1234};
    [[NSValue valueWithRect:rect] getValue:&box.r];
    printf("getValue rect %g %g guard %d\n", box.r.origin.y, box.r.size.height, box.guard);
    NSValue *made = [NSValue valueWithBytes:&rect objCType:@encode(NSRect)];
    printf("bytes rect '%s' %g equal %d\n", [made objCType], [made rectValue].size.width, [made isEqual:[NSValue valueWithRect:rect]]);
    struct { int n; int guard; } number = {0, 77};
    [[NSNumber numberWithInt:-9] getValue:&number.n];
    printf("getValue int %d guard %d\n", number.n, number.guard);
    [[NSNumber numberWithInteger:-10] getValue:&number.n];
    printf("getValue integer %d guard %d\n", number.n, number.guard);
    [[NSNumber numberWithLong:-11] getValue:&number.n];
    printf("getValue long %d guard %d\n", number.n, number.guard);
    [[NSNumber numberWithFloat:2.5] getValue:&number.n];
    printf("getValue float %g guard %d\n", *(float *)&number.n, number.guard);
    Pair pair = {5, 1.5}, back = {0, 0};
    made = [NSValue valueWithBytes:&pair objCType:@encode(Pair)];
    [made getValue:&back];
    printf("pair '%s' %d %g\n", [made objCType], back.id, back.at);
    Mixed mixed = {'x', 2.25, {1, 2, 3}}, copy;
    memset(&copy, 0, sizeof(copy));
    made = [NSValue value:&mixed withObjCType:@encode(Mixed)];
    [made getValue:&copy];
    printf("mixed '%s' %c %g %d\n", [made objCType], copy.tag, copy.value, copy.list[2]);
    int whole = 42;
    made = [NSValue valueWithBytes:&whole objCType:@encode(int)];
    whole = 0;
    [made getValue:&whole];
    printf("int value '%s' %d\n", [made objCType], whole);
    void *p = [[NSValue valueWithPointer:&rect] pointerValue];
    printf("pointer %d object %d\n", p == &rect, [[NSValue valueWithNonretainedObject:pool] nonretainedObjectValue] == pool);

    Target *target = [[Target new] autorelease];
    const char *names[] = {"add:to:", "scale:by:", "grow:by:", "range:plus:", "pair:", "join:with:", "flip:", "big:", "fill:with:"};
    for (int k = 0; k < 9; ++k) {
        NSMethodSignature *s = [target methodSignatureForSelector:sel_registerName(names[k])];
        printf("signature %s args %d frame %d returns '%s' length %d", names[k], (int)[s numberOfArguments], (int)[s frameLength], [s methodReturnType], (int)[s methodReturnLength]);
        for (int j = 0; j < (int)[s numberOfArguments]; ++j) printf(" '%s'", [s getArgumentTypeAtIndex:j]);
        printf("\n");
    }
    NSMethodSignature *system = [@"text" methodSignatureForSelector:@selector(substringWithRange:)];
    printf("system signature '%s' '%s' frame %d\n", [system methodReturnType], [system getArgumentTypeAtIndex:2], (int)[system frameLength]);
    system = [@"text" methodSignatureForSelector:@selector(characterAtIndex:)];
    printf("system signature '%s' '%s' %d\n", [system methodReturnType], [system getArgumentTypeAtIndex:2], (int)[system methodReturnLength]);
    system = [@"text" methodSignatureForSelector:@selector(length)];
    printf("system signature '%s' %d\n", [system methodReturnType], (int)[system methodReturnLength]);
    system = [NSNumber instanceMethodSignatureForSelector:@selector(doubleValue)];
    printf("system signature '%s' %d\n", [system methodReturnType], (int)[system methodReturnLength]);
    NSMethodSignature *own = [NSMethodSignature signatureWithObjCTypes:"d@:{_NSRect={_NSPoint=ff}{_NSSize=ff}}sq"];
    printf("own signature %d frame %d '%s' oneway %d\n", (int)[own numberOfArguments], (int)[own frameLength], [own getArgumentTypeAtIndex:3], [own isOneway]);

#define CALL(sel) \
    NSInvocation *i = [NSInvocation invocationWithMethodSignature:[target methodSignatureForSelector:sel]]; \
    [i setTarget:target]; \
    [i setSelector:sel];
    { CALL(@selector(add:to:)) int a = 30, r = 0; short b = 12; [i setArgument:&a atIndex:2]; [i setArgument:&b atIndex:3]; [i invoke]; [i getReturnValue:&r]; printf("invoke add %d", r);
      short kept = 0; [i getArgument:&kept atIndex:3]; printf(" kept %d\n", kept); }
    { CALL(@selector(scale:by:)) float a = 1.5; double b = 4, r = 0; [i setArgument:&a atIndex:2]; [i setArgument:&b atIndex:3]; [i invoke]; [i getReturnValue:&r]; printf("invoke scale %g\n", r); }
    { CALL(@selector(grow:by:)) struct { NSRect r; int guard; } out = {{{0, 0}, {0, 0}}, 55}; float n = 1; [i setArgument:&rect atIndex:2]; [i setArgument:&n atIndex:3]; [i invoke]; [i getReturnValue:&out.r];
      printf("invoke grow %g %g %g %g guard %d\n", out.r.origin.x, out.r.origin.y, out.r.size.width, out.r.size.height, out.guard); }
    { CALL(@selector(range:plus:)) NSRange r = {4, 5}; unsigned n = 6; [i setArgument:&r atIndex:2]; [i setArgument:&n atIndex:3]; [i invokeWithTarget:target]; [i getReturnValue:&r]; printf("invoke range %u %u\n", r.location, r.length); }
    { CALL(@selector(pair:)) Pair q = {7, 2.5}; [i setArgument:&q atIndex:2]; [i invoke]; [i getReturnValue:&q]; printf("invoke pair %d %g\n", q.id, q.at); }
    { CALL(@selector(join:with:)) NSString *a = @"left", *b = @"right", *r = nil; [i setArgument:&a atIndex:2]; [i setArgument:&b atIndex:3]; [i retainArguments]; [i invoke]; [i getReturnValue:&r]; printf("invoke join %s retained %d\n", [r UTF8String], [i argumentsRetained]); }
    { CALL(@selector(flip:)) struct { BOOL b; char guard[7]; } v = {NO, "guard!"}; [i setArgument:&v.b atIndex:2]; [i invoke]; [i getReturnValue:&v.b]; printf("invoke flip %d %s\n", v.b, v.guard); }
    { CALL(@selector(big:)) long long v = 5000000000LL; [i setArgument:&v atIndex:2]; [i invoke]; [i getReturnValue:&v]; printf("invoke big %lld\n", v); }
    { CALL(@selector(fill:with:)) int slot = 0, *at = &slot, v = 99; [i setArgument:&at atIndex:2]; [i setArgument:&v atIndex:3]; [i invoke]; printf("invoke fill %d\n", slot); }
    { NSInvocation *i = [NSInvocation invocationWithMethodSignature:[@"some text" methodSignatureForSelector:@selector(rangeOfString:)]]; NSString *find = @"text"; NSRange r = {0, 0};
      [i setSelector:@selector(rangeOfString:)]; [i setArgument:&find atIndex:2]; [i invokeWithTarget:@"some text"]; [i getReturnValue:&r]; printf("invoke system %u %u\n", r.location, r.length); }
    printf("forward result %d\n", (int)[(id)target unknown:14 with:@"words"]);

    NSMutableData *data = [NSMutableData data];
    NSArchiver *archiver = [[NSArchiver alloc] initForWritingWithMutableData:data];
    long l = -123456;
    unsigned short us = 65000;
    int list[4] = {1, 2, 3, 4};
    [archiver encodeValueOfObjCType:@encode(NSRect) at:&rect];
    [archiver encodeValueOfObjCType:@encode(Pair) at:&pair];
    [archiver encodeValueOfObjCType:@encode(long) at:&l];
    [archiver encodeValuesOfObjCTypes:"Sf", &us, &pair.at];
    [archiver encodeArrayOfObjCType:@encode(int) count:4 at:list];
    [archiver encodePoint:rect.origin];
    [archiver encodeObject:@"end"];
    [archiver encodeBytes:"raw" length:3];
    [archiver release];
    printf("archive %d\n", (int)[data length]);
    NSUnarchiver *reader = [[NSUnarchiver alloc] initForReadingWithData:data];
    struct { NSRect r; int guard; } read = {{{0, 0}, {0, 0}}, 66};
    int numbers[5] = {0, 0, 0, 0, 88};
    float f = 0;
    l = us = 0;
    memset(&pair, 0, sizeof(pair));
    [reader decodeValueOfObjCType:@encode(NSRect) at:&read.r];
    [reader decodeValueOfObjCType:@encode(Pair) at:&pair];
    [reader decodeValueOfObjCType:@encode(long) at:&l];
    [reader decodeValuesOfObjCTypes:"Sf", &us, &f];
    [reader decodeArrayOfObjCType:@encode(int) count:4 at:numbers];
    NSPoint point = [reader decodePoint];
    NSString *end = [reader decodeObject];
    unsigned length = 0;
    const char *raw = [reader decodeBytesWithReturnedLength:&length];
    printf("read %g %g guard %d pair %d %g long %ld values %u %g list %d %d %g %s %u %.3s\n", read.r.origin.x, read.r.size.height, read.guard, pair.id, pair.at, l, us, f, numbers[3], numbers[4], point.y, [end UTF8String], length, raw);
    NSUInteger size = 0, alignment = 0;
    const char *next = NSGetSizeAndAlignment("{Mixed=cd[3s]}i", &size, &alignment);
    printf("size %u alignment %u next '%s'\n", (unsigned)size, (unsigned)alignment, next);
    [pool drain];
    return 0;
}
