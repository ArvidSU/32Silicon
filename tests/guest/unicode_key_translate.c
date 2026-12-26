// sdk: 10.6
// What the keys of the US keyboard type, with modifiers and dead keys.
#include <Carbon/Carbon.h>
#include <stdio.h>

static void show(const UCKeyboardLayout *layout, int key, int action, int modifiers, UInt32 *dead, int options)
{
    UniChar out[8] = {0};
    UniCharCount n = 99;
    UInt32 before = *dead;
    int err = UCKeyTranslate(layout, key, action, modifiers, LMGetKbdType(), options, dead, 8, &n, out);
    printf("key %d action %d modifiers %x dead %d: %d length %lu", key, action, modifiers, before != 0, err, n);
    for (UniCharCount k = 0; k < n && k < 8; ++k)
        printf(" %x", out[k]);
    printf(" dead %d\n", *dead != 0);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    CFStringRef wanted = CFSTR("com.apple.keylayout.US");
    const void *keys[] = {kTISPropertyInputSourceID}, *values[] = {wanted};
    CFArrayRef found = TISCreateInputSourceList(
        CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks),
        true);
    TISInputSourceRef source =
        found && CFArrayGetCount(found) ? (TISInputSourceRef)CFArrayGetValueAtIndex(found, 0) : NULL;
    CFDataRef data = source ? TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData) : NULL;
    printf("layout %d data %d\n", source != NULL, data != NULL);
    if (!data)
        return 0;
    const UCKeyboardLayout *layout = (const UCKeyboardLayout *)CFDataGetBytePtr(data);
    UInt32 dead = 0;
    for (int key = 0; key < 53; ++key)
        show(layout, key, kUCKeyActionDown, 0, &dead, 0);
    for (int m = 1; m < 32; m <<= 1) {
        dead = 0;
        show(layout, 0, kUCKeyActionDown, m, &dead, 0);
        dead = 0;
        show(layout, 18, kUCKeyActionDown, m, &dead, 0);
    }
    static const int special[] = {36,  48,  49,  51,  53,  65,  67,  71,  76,  82, 96,
                                  105, 115, 117, 119, 122, 123, 124, 125, 126, 127};
    dead = 0;
    for (int k = 0; k < 21; ++k)
        show(layout, special[k], kUCKeyActionDown, 0, &dead, 0);
    dead = 0;
    show(layout, 14, kUCKeyActionDown, optionKey >> 8, &dead, 0);
    show(layout, 14, kUCKeyActionDown, 0, &dead, 0);
    show(layout, 14, kUCKeyActionDown, optionKey >> 8, &dead, 0);
    show(layout, 7, kUCKeyActionDown, 0, &dead, 0);
    show(layout, 14, kUCKeyActionDown, optionKey >> 8, &dead, 0);
    show(layout, 49, kUCKeyActionDown, 0, &dead, 0);
    show(layout, 14, kUCKeyActionDown, optionKey >> 8, &dead, kUCKeyTranslateNoDeadKeysMask);
    show(layout, 14, kUCKeyActionDown, optionKey >> 8, &dead, 0);
    show(layout, 14, kUCKeyActionUp, 0, &dead, 0);
    show(layout, 14, kUCKeyActionAutoKey, 0, &dead, 0);
    show(layout, 14, kUCKeyActionDisplay, optionKey >> 8, &dead, 0);
    show(layout, 14, kUCKeyActionDown, 0, &dead, 0);
    dead = 0;
    show(layout, 200, kUCKeyActionDown, 0, &dead, 0);
    show(layout, 0, 9, 0, &dead, 0);
    UniChar out[2];
    UniCharCount n = 0;
    printf("no room %d", (int)UCKeyTranslate(layout, 0, kUCKeyActionDown, 0, LMGetKbdType(), 0, &dead, 0, &n, out));
    printf(" %lu\n", n);
    return 0;
}
