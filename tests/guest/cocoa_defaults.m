// sdk: 10.6
#import <Cocoa/Cocoa.h>
#import <CoreData/CoreData.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include "cocoa_defaults.h"

static void show(id value)
{
    if (!value) printf("nil");
    else if ([value isKindOfClass:[NSString class]]) printf("'%s'", [[value stringByReplacingOccurrencesOfString:@"\n" withString:@"|"] UTF8String]);
    else if ([value isKindOfClass:[NSNumber class]]) printf("%s", [[value stringValue] UTF8String]);
    else if ([value isKindOfClass:[NSFont class]]) printf("%s %g", [[value fontName] UTF8String], [value pointSize]);
    else if ([value isKindOfClass:[NSColor class]]) {
        NSColor *plain = [value colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        if ([[value colorSpaceName] isEqual:NSNamedColorSpace]) printf("color %s", [[value colorNameComponent] UTF8String]);
        else if (plain) printf("color %.2f %.2f %.2f %.2f", [plain redComponent], [plain greenComponent], [plain blueComponent], [plain alphaComponent]);
        else printf("color");
    } else if ([value isKindOfClass:[NSArray class]] || [value isKindOfClass:[NSDictionary class]] || [value isKindOfClass:[NSSet class]])
        printf("%lu items", (unsigned long)[value count]);
    else if ([value isKindOfClass:[NSAttributedString class]]) printf("text '%s'", [[value string] UTF8String]);
    else printf("object");
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    const char *current = "";
    id object = nil;
    for (size_t k = 0; k < sizeof(rows) / sizeof(rows[0]); ++k) {
        if (strstr(rows[k].getter, "SpellingCorrection") || strstr(rows[k].getter, "TextCheckingTypes")) continue;
        SEL sel = sel_registerName(rows[k].getter);
        if (strcmp(current, rows[k].cls)) {
            current = rows[k].cls;
            Class cls = objc_getClass(current);
            object = nil;
            @try {
                if ([cls isSubclassOfClass:[NSView class]]) object = [[cls alloc] initWithFrame:NSMakeRect(0, 0, 100, 60)];
                else if ([cls isSubclassOfClass:[NSWindow class]])
                    object = [[cls alloc] initWithContentRect:NSMakeRect(20, 20, 100, 60) styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered defer:YES];
                else object = [[cls alloc] init];
            } @catch (NSException *e) {
                object = nil;
            }
            printf("%s: %s\n", current, object ? "made" : "none");
        }
        if (!object || ![object respondsToSelector:sel]) {
            if (object) printf("  %s missing\n", rows[k].getter);
            continue;
        }
        printf("  %s ", rows[k].getter);
        @try {
            switch (rows[k].kind) {
            case 'c': case 'B': printf("%d", ((signed char (*)(id, SEL))objc_msgSend)(object, sel)); break;
            case 'C': printf("%d", ((unsigned char (*)(id, SEL))objc_msgSend)(object, sel)); break;
            case 's': printf("%d", ((short (*)(id, SEL))objc_msgSend)(object, sel)); break;
            case 'S': printf("%d", ((unsigned short (*)(id, SEL))objc_msgSend)(object, sel)); break;
            case 'q': case 'Q': printf("%lld", ((long long (*)(id, SEL))objc_msgSend)(object, sel)); break;
            case 'f': printf("%g", ((float (*)(id, SEL))objc_msgSend_fpret)(object, sel)); break;
            case 'd': printf("%g", ((double (*)(id, SEL))objc_msgSend_fpret)(object, sel)); break;
            case '@': show(objc_msgSend(object, sel)); break;
            case 'z': case 'p': {
                NSSize v = ((NSSize (*)(id, SEL))objc_msgSend)(object, sel);
                printf("%g %g", v.width, v.height);
                break;
            }
            case 'g': {
                NSRange v = ((NSRange (*)(id, SEL))objc_msgSend)(object, sel);
                printf("%lu %lu", (unsigned long)v.location, (unsigned long)v.length);
                break;
            }
            case 'r': {
                NSRect v = ((NSRect (*)(id, SEL))objc_msgSend_stret)(object, sel);
                printf("%g %g %g %g", v.origin.x, v.origin.y, v.size.width, v.size.height);
                break;
            }
            default: printf("%ld", (long)objc_msgSend(object, sel));
            }
        } @catch (NSException *e) {
            printf("%s", [[e name] UTF8String]);
        }
        printf("\n");
    }
    [pool drain];
    return 0;
}
