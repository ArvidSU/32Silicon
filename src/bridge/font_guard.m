#import <AppKit/AppKit.h>
#include <CoreText/CoreText.h>
#include <objc/runtime.h>

#include "cf.h"
#include "fonts.h"
#include "window.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static int same_name(CFStringRef a, CFStringRef b)
{
    return a && b && CFStringCompare(a, b, kCFCompareCaseInsensitive) == kCFCompareEqualTo;
}

static int listed(CFArrayRef names, CFStringRef name)
{
    int found = 0;
    for (CFIndex i = 0; names && i < CFArrayGetCount(names) && !found; ++i)
        found = same_name(CFArrayGetValueAtIndex(names, i), name);
    if (names) CFRelease(names);
    return found;
}

static int system_font(CFStringRef name)
{
    int found = 0;
    for (uint32_t type = kCTFontUIFontUser; type <= kCTFontUIFontControlContent && !found; ++type) {
        CTFontRef font = CTFontCreateUIFontForLanguage(type, 12, NULL);
        CFStringRef own = font ? CTFontCopyPostScriptName(font) : NULL;
        found = same_name(own, name);
        if (own) CFRelease(own);
        if (font) CFRelease(font);
    }
    return found;
}

/* A headless run must never make macOS offer to download a font. */
int s32_font_installed(CFStringRef name)
{
    if (!name || CFGetTypeID(name) != CFStringGetTypeID() || !CFStringGetLength(name)) return 0;
    if (CFStringGetCharacterAtIndex(name, 0) == '.') return system_font(name);
    if (@available(macOS 13.0, *)) {
        CTFontRef font = CTFontCreateWithNameAndOptions(name, 12, NULL, kCTFontOptionsPreventAutoDownload);
        const CFStringRef keys[] = {kCTFontPostScriptNameKey, kCTFontFamilyNameKey, kCTFontFullNameKey};
        int found = 0;
        for (int k = 0; font && k < 3 && !found; ++k) {
            CFStringRef own = CTFontCopyName(font, keys[k]);
            CFStringRef local = CTFontCopyLocalizedName(font, keys[k], NULL);
            found = same_name(own, name) || same_name(local, name);
            if (own) CFRelease(own);
            if (local) CFRelease(local);
        }
        if (font) CFRelease(font);
        return found;
    }
    return listed(CTFontManagerCopyAvailablePostScriptNames(), name) ||
           listed(CTFontManagerCopyAvailableFontFamilyNames(), name);
}

static int descriptor_installed(CTFontDescriptorRef descriptor)
{
    const CFStringRef keys[] = {kCTFontNameAttribute, kCTFontFamilyNameAttribute, kCTFontDisplayNameAttribute};
    for (int k = 0; descriptor && k < 3; ++k) {
        CFTypeRef name = CTFontDescriptorCopyAttribute(descriptor, keys[k]);
        if (!name) continue;
        int found = s32_font_installed(name);
        CFRelease(name);
        return found;
    }
    return 1;
}

static CTFontRef quiet_named(CFStringRef name, CGFloat size, const CGAffineTransform *matrix, CTFontOptions options)
{
    if (@available(macOS 13.0, *))
        return CTFontCreateWithNameAndOptions(name, size, matrix, options | kCTFontOptionsPreventAutoDownload);
    return CTFontCreateWithNameAndOptions(s32_font_installed(name) ? name : CFSTR("Helvetica"), size, matrix, options);
}

static CTFontRef quiet_described(CTFontDescriptorRef descriptor, CGFloat size, const CGAffineTransform *matrix,
                                 CTFontOptions options)
{
    if (@available(macOS 13.0, *))
        return CTFontCreateWithFontDescriptorAndOptions(descriptor, size, matrix,
                                                        options | kCTFontOptionsPreventAutoDownload);
    if (descriptor_installed(descriptor)) return CTFontCreateWithFontDescriptorAndOptions(descriptor, size, matrix, options);
    return CTFontCreateWithName(CFSTR("Helvetica"), size, matrix);
}

CTFontRef s32_font_named(CFStringRef name, double size, const CGAffineTransform *matrix)
{
    return s32_headless() ? quiet_named(name, size, matrix, kCTFontOptionsDefault)
                          : CTFontCreateWithName(name, size, matrix);
}

CTFontRef s32_font_described(CTFontDescriptorRef descriptor, double size)
{
    return s32_headless() ? quiet_described(descriptor, size, NULL, kCTFontOptionsDefault)
                          : CTFontCreateWithFontDescriptor(descriptor, size, NULL);
}

static CGAffineTransform *matrix_at(uint32_t address, CGAffineTransform *out)
{
    float v[6];
    if (!address) return NULL;
    memcpy(v, g2h(address), sizeof(v));
    *out = CGAffineTransformMake(v[0], v[1], v[2], v[3], v[4], v[5]);
    return out;
}

static void create(struct gcall *c, int by_name, CTFontOptions options)
{
    CGAffineTransform m, *matrix = matrix_at(A(c, 2), &m);
    CFTypeRef from = s32_cf_from_guest(A(c, 0));
    CTFontRef font = !from     ? NULL
                     : by_name ? quiet_named(from, AF(c, 1), matrix, options)
                               : quiet_described(from, AF(c, 1), matrix, options);
    R32(c, font ? cf_give(font) : 0);
}

BRIDGE(b_CTFontCreateWithName) { create(c, 1, kCTFontOptionsDefault); }
BRIDGE(b_CTFontCreateWithNameAndOptions) { create(c, 1, A(c, 3)); }
BRIDGE(b_CTFontCreateWithFontDescriptor) { create(c, 0, kCTFontOptionsDefault); }
BRIDGE(b_CTFontCreateWithFontDescriptorAndOptions) { create(c, 0, A(c, 3)); }

BRIDGE(b_CTFontCreateCopyWithFamily)
{
    CGAffineTransform m, *matrix = matrix_at(A(c, 2), &m);
    CFTypeRef font = s32_cf_from_guest(A(c, 0)), family = s32_cf_from_guest(A(c, 3));
    CTFontRef copy = font && s32_font_installed(family) ? CTFontCreateCopyWithFamily(font, AF(c, 1), matrix, family) : NULL;
    R32(c, copy ? cf_give(copy) : 0);
}

BRIDGE(b_CTFontDescriptorCreateMatchingFontDescriptor)
{
    CFTypeRef d = s32_cf_from_guest(A(c, 0));
    CTFontDescriptorRef match =
        d && descriptor_installed(d) ? CTFontDescriptorCreateMatchingFontDescriptor(d, s32_cf_from_guest(A(c, 1))) : NULL;
    R32(c, match ? cf_give(match) : 0);
}

BRIDGE(b_CTFontDescriptorCreateMatchingFontDescriptors)
{
    CFTypeRef d = s32_cf_from_guest(A(c, 0));
    CFArrayRef matches =
        d && descriptor_installed(d) ? CTFontDescriptorCreateMatchingFontDescriptors(d, s32_cf_from_guest(A(c, 1))) : NULL;
    R32(c, matches ? cf_give(matches) : 0);
}

BRIDGE(b_CGFontCreateWithFontName)
{
    CFTypeRef name = s32_cf_from_guest(A(c, 0));
    CGFontRef font = s32_font_installed(name) ? CGFontCreateWithFontName(name) : NULL;
    R32(c, font ? cf_give(font) : 0);
}

BRIDGE(b_CGContextSelectFont)
{
    CFTypeRef g = s32_cf_from_guest(A(c, 0));
    CFStringRef name = A(c, 1) ? CFStringCreateWithCString(NULL, g2h(A(c, 1)), kCFStringEncodingMacRoman) : NULL;
    if (g && s32_font_installed(name))
        CGContextSelectFont((CGContextRef)g, g2h(A(c, 1)), AF(c, 2), (CGTextEncoding)A(c, 3));
    if (name) CFRelease(name);
}

static const struct bridge_def defs[] = {
    BFN("_CTFontCreateWithName", b_CTFontCreateWithName),
    BFN("_CTFontCreateWithNameAndOptions", b_CTFontCreateWithNameAndOptions),
    BFN("_CTFontCreateWithFontDescriptor", b_CTFontCreateWithFontDescriptor),
    BFN("_CTFontCreateWithFontDescriptorAndOptions", b_CTFontCreateWithFontDescriptorAndOptions),
    BFN("_CTFontCreateCopyWithFamily", b_CTFontCreateCopyWithFamily),
    BFN("_CTFontDescriptorCreateMatchingFontDescriptor", b_CTFontDescriptorCreateMatchingFontDescriptor),
    BFN("_CTFontDescriptorCreateMatchingFontDescriptors", b_CTFontDescriptorCreateMatchingFontDescriptors),
    BFN("_CGFontCreateWithFontName", b_CGFontCreateWithFontName),
    BFN("_CGContextSelectFont", b_CGContextSelectFont),
};

static void guard(SEL selector, id (^make)(IMP original))
{
    Method m = class_getClassMethod([NSFont class], selector);
    if (m) method_setImplementation(m, imp_implementationWithBlock(make(method_getImplementation(m))));
}

static void complete(SEL selector, int by_family)
{
    Method m = class_getInstanceMethod([NSFontManager class], selector);
    IMP original = m ? method_getImplementation(m) : NULL;
    if (!original) return;
    method_setImplementation(m, imp_implementationWithBlock(^NSArray *(id self) {
        NSArray *names = ((NSArray * (*)(id, SEL)) original)(self, selector);
        return [(NSArray *)s32_fonts_with_unlisted((CFArrayRef)names, by_family) autorelease];
    }));
}

void s32_font_guard_register(void)
{
    complete(@selector(availableFontFamilies), 1);
    complete(@selector(availableFonts), 0);
    if (!s32_headless()) return;
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
    SEL by_size = @selector(fontWithName:size:), by_matrix = @selector(fontWithName:matrix:);
    guard(by_size, ^id(IMP original) {
        return [[^NSFont *(id self, NSString *name, CGFloat size) {
            if (!s32_font_installed((CFStringRef)name)) return nil;
            return ((NSFont * (*)(id, SEL, NSString *, CGFloat)) original)(self, by_size, name, size);
        } copy] autorelease];
    });
    guard(by_matrix, ^id(IMP original) {
        return [[^NSFont *(id self, NSString *name, const CGFloat *matrix) {
            if (!s32_font_installed((CFStringRef)name)) return nil;
            return ((NSFont * (*)(id, SEL, NSString *, const CGFloat *)) original)(self, by_matrix, name, matrix);
        } copy] autorelease];
    });
    guard(@selector(fontWithDescriptor:size:), ^id(IMP original) {
        return [[^NSFont *(id self, NSFontDescriptor *descriptor, CGFloat size) {
            if (descriptor && !descriptor_installed((CTFontDescriptorRef)descriptor))
                return [(NSFont *)s32_font_described((CTFontDescriptorRef)descriptor, size) autorelease];
            return ((NSFont * (*)(id, SEL, NSFontDescriptor *, CGFloat)) original)(self, @selector(fontWithDescriptor:size:),
                                                                                    descriptor, size);
        } copy] autorelease];
    });
}
