// sdk: 10.6
#import <CoreServices/CoreServices.h>
#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <stdio.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

extern void NSRecordAllocationEvent(int type, id object, ...);

static const char *S(id value) { return value ? [[value description] UTF8String] : "(null)"; }

static void constants(void)
{
#define C(name) printf(#name " '%s'\n", S((id)name))
    C(NSCurrentLocaleDidChangeNotification); C(NSGenericException); C(NSMallocException); C(NSRangeException); C(NSRunLoopCommonModes); C(NSSystemTimeZoneDidChangeNotification);
    C(NSURLFileSizeKey); C(NSURLIsDirectoryKey); C(kCFErrorUnderlyingErrorKey); C(kCFLocaleCurrentLocaleDidChangeNotification); C(kCFPreferencesAnyUser);
    C(kCFStreamPropertySocketNativeHandle); C(kCFStreamPropertySocketRemoteHostName); C(kCFStreamPropertySocketRemotePortNumber); C(kCFTimeZoneSystemTimeZoneDidChangeNotification);
    C(kCFURLCreationDateKey); C(kCFURLFileLastModificationTime); C(kCFURLFileOwnerID); C(kCFURLFilePOSIXMode); C(kCFURLHTTPStatusCode); C(kCFURLHTTPStatusLine);
    C(kCFUserNotificationAlternateButtonTitleKey); C(kCFUserNotificationDefaultButtonTitleKey); C(kCFUserNotificationIconURLKey); C(kCFUserNotificationLocalizationURLKey);
    C(kCFUserNotificationOtherButtonTitleKey); C(kCFUserNotificationSoundURLKey);
    C(NSArgumentDomain); C(NSBundleDidLoadNotification); C(NSCocoaErrorDomain); C(NSConnectionReplyMode); C(NSDestinationInvalidException); C(NSFileBusy); C(NSFileCreationDate);
    C(NSFileHandleOperationException); C(NSFileModificationDate); C(NSFileOwnerAccountName); C(NSFilePathErrorKey); C(NSFileSize); C(NSFileType); C(NSFileTypeDirectory); C(NSGlobalDomain);
    C(NSInvalidReceivePortException); C(NSMachErrorDomain); C(NSMetadataQueryDidFinishGatheringNotification); C(NSObjectInaccessibleException); C(NSRegistrationDomain); C(NSThreadWillExitNotification);
    C(NSURLFileScheme); C(NSUserDefaultsDidChangeNotification); C(NSWillBecomeMultiThreadedNotification);
}

static const char *R(NSRect r)
{
    static char ring[8][80];
    static int turn;
    snprintf(ring[++turn & 7], 80, "%g,%g %gx%g", r.origin.x, r.origin.y, r.size.width, r.size.height);
    return ring[turn & 7];
}

static void geometry(void)
{
    const NSRect a = {{10.25f, 20.5f}, {30.5f, 40.75f}}, b = {{25, 30}, {100, 10}}, away = {{200, 200}, {5, 5}}, flat = {{12, 22}, {0, 10}}, negative = {{10, 10}, {-5, 5}};
    const NSRect all[] = {b, away, flat, negative, NSZeroRect};
    for (int k = 0; k < 5; ++k)
        printf("with %s: intersection %s union %s intersects %d empty %d\n", R(all[k]), R(NSIntersectionRect(a, all[k])), R(NSUnionRect(a, all[k])), NSIntersectsRect(a, all[k]), NSIsEmptyRect(all[k]));
    printf("integral %s of negative %s of empty %s offset %s\n", R(NSIntegralRect(a)), R(NSIntegralRect(NSMakeRect(-3.5f, -3.5f, 2.25f, 2.25f))), R(NSIntegralRect(flat)), R(NSOffsetRect(a, -1.5f, 100)));
    printf("equal points %d %d mouse in %d %d %d %d\n", NSEqualPoints(NSMakePoint(1, 2), NSMakePoint(1, 2)), NSEqualPoints(NSMakePoint(1, 2), NSMakePoint(1, 2.5f)),
           NSMouseInRect(NSMakePoint(25, 30), b, YES), NSMouseInRect(NSMakePoint(25, 30), b, NO), NSMouseInRect(NSMakePoint(25, 40), b, YES), NSMouseInRect(NSMakePoint(25, 40), b, NO));
    const char *points[] = {"{3, 4.5}", "3 4", "{-1e2,7", "nothing", "", "{1}"};
    for (int k = 0; k < 6; ++k) {
        NSPoint p = NSPointFromString([NSString stringWithUTF8String:points[k]]);
        NSSize s = NSSizeFromString([NSString stringWithUTF8String:points[k]]);
        printf("%s'%s' %g,%g %gx%g", k ? "; " : "", points[k], p.x, p.y, s.width, s.height);
    }
    printf("; nil %g\n", NSPointFromString(nil).x);
    printf("rect %s, %s, %s\n", R(NSRectFromString(@"{{1, 2}, {3, 4}}")), R(NSRectFromString(@"1 2 3 4")), R(NSRectFromString(@"{{1, 2}}")));
    printf("%s %s %s %s\n", S(NSStringFromPoint(NSMakePoint(1.5f, -2))), S(NSStringFromSize(NSMakeSize(1e6f, 0.1f))), S(NSStringFromRect(a)), S(NSStringFromRange(NSMakeRange(3, 4))));
    const float sizes[] = {0.1f, 1.23456789f, 1e7f, 16777216, 1e-5f, 123456.789f, -0.0f, 1.0f / 3, 1e20f, 100.05f, 0.7f, 2147483648.0f};
    for (int k = 0; k < 12; k += 2) printf("%s%s", k ? " " : "", S(NSStringFromPoint(NSMakePoint(sizes[k], sizes[k + 1]))));
    printf("\n%s\n", S(NSStringFromRect(NSMakeRect(0.1f, 0.2f, 100.3f, 1e9f))));
    printf("protocol %s\n", S(NSStringFromProtocol(@protocol(NSCopying))));
}

@interface Plain : NSObject {
@public
    int number;
}
@end
@implementation Plain
- (void)dealloc { printf("dealloc "); [super dealloc]; }
@end

static void logged(NSString *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    NSLogv(format, arguments);
    va_end(arguments);
}

static void objects(void)
{
    Plain *p = NSAllocateObject([Plain class], 16, NULL);
    printf("allocated %s number %d extra %d", object_getClassName(p), p->number, (int)NSExtraRefCount(p));
    NSIncrementExtraRefCount(p);
    printf(" more %d count %d", (int)NSExtraRefCount(p), (int)[p retainCount]);
    BOOL zero = NSDecrementExtraRefCountWasZero(p);
    printf(" was zero %d", zero);
    zero = NSDecrementExtraRefCountWasZero(p);
    printf(" again %d", zero);
    NSDeallocateObject(p);
    printf(" gone\n");
    char from[64], to[64];
    for (int k = 0; k < 64; ++k) from[k] = (char)k;
    NSCopyMemoryPages(from, to, 64);
    printf("copied %d real memory %d recorded", !memcmp(from, to, 64), NSRealMemoryAvailable() > 100000000);
    NSRecordAllocationEvent(1, p, NULL);
    printf(" full name %d home %d loaded classes key %s\n", [NSFullUserName() length] > 0, [NSHomeDirectoryForUser(NSUserName()) hasPrefix:@"/Users/"], S(NSLoadedClasses));
    logged(@"a line for %s, number %d", "the log", 5);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    constants();
    geometry();
    objects();
    [pool release];
    return 0;
}
