// sdk: 10.6
// Text Input Source Services and the keyboard settings in low memory (TextInputSources.h,
// Events.h, LowMem.h): the names behind the property and type constants, the properties of an ASCII
// and of a Russian keyboard layout, choosing the layout that is chosen already, and key repeat times.
// The layouts and settings of the machine are only compared with each other.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static void text(const char *label, CFTypeRef s)
{
    char b[200] = "";
    if (s && CFGetTypeID(s) == CFStringGetTypeID()) CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8);
    printf("%s %s\n", label, s ? b : "none");
}

static CFArrayRef list(CFStringRef key, CFTypeRef value, Boolean all)
{
    const void *keys[] = {key}, *values[] = {value};
    CFDictionaryRef filter =
        CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFArrayRef found = TISCreateInputSourceList(filter, all);
    CFRelease(filter);
    return found;
}

static int yes(TISInputSourceRef s, CFStringRef key) { return TISGetInputSourceProperty(s, key) == kCFBooleanTrue; }

static void layout(CFStringRef id)
{
    CFArrayRef found = list(kTISPropertyInputSourceID, id, true);
    printf("found %d\n", found ? (int)CFArrayGetCount(found) : -1);
    if (!found || !CFArrayGetCount(found)) return;
    TISInputSourceRef s = (TISInputSourceRef)CFArrayGetValueAtIndex(found, 0);
    text("  id", TISGetInputSourceProperty(s, kTISPropertyInputSourceID));
    CFTypeRef type = TISGetInputSourceProperty(s, kTISPropertyInputSourceType);
    printf("  a keyboard layout %d, types ASCII %d, can be enabled %d and selected %d\n",
           type && CFEqual(type, kTISTypeKeyboardLayout), yes(s, kTISPropertyInputSourceIsASCIICapable),
           yes(s, kTISPropertyInputSourceIsEnableCapable), yes(s, kTISPropertyInputSourceIsSelectCapable));
    CFArrayRef languages = TISGetInputSourceProperty(s, kTISPropertyInputSourceLanguages);
    text("  first language", languages && CFArrayGetCount(languages) ? CFArrayGetValueAtIndex(languages, 0) : NULL);
    CFDataRef data = TISGetInputSourceProperty(s, kTISPropertyUnicodeKeyLayoutData);
    if (data && CFGetTypeID(data) == CFDataGetTypeID()) {
        const UCKeyboardLayout *keys = (const UCKeyboardLayout *)CFDataGetBytePtr(data);
        printf("  layout data format %04x, shift and A:", keys->keyLayoutHeaderFormat);
        UInt32 dead = 0;
        UniChar out[4];
        UniCharCount n = 0;
        UCKeyTranslate(keys, 0, kUCKeyActionDown, shiftKey >> 8, LMGetKbdType(), 0, &dead, 4, &n, out);
        for (UniCharCount k = 0; k < n; ++k) printf(" %04x", out[k]);
        printf("\n");
    }
    CFRelease(found);
}

int main(void)
{
    text("changed", kTISNotifySelectedKeyboardInputSourceChanged);
    text("ascii", kTISPropertyInputSourceIsASCIICapable);
    text("languages", kTISPropertyInputSourceLanguages);
    text("type", kTISPropertyInputSourceType);
    text("data", kTISPropertyUnicodeKeyLayoutData);
    text("layout", kTISTypeKeyboardLayout);
    layout(CFSTR("com.apple.keylayout.US"));
    layout(CFSTR("com.apple.keylayout.Russian"));

    TISInputSourceRef now = TISCopyCurrentKeyboardLayoutInputSource();
    printf("current: enabled %d selected %d layout data %d\n", yes(now, kTISPropertyInputSourceIsEnabled),
           yes(now, kTISPropertyInputSourceIsSelected), TISGetInputSourceProperty(now, kTISPropertyUnicodeKeyLayoutData) != NULL);
    printf("select it again %d\n", (int)TISSelectInputSource(now));
    TISInputSourceRef after = TISCopyCurrentKeyboardLayoutInputSource();
    printf("still selected %d\n", CFEqual(now, after));
    printf("select nothing %d\n", (int)TISSelectInputSource(NULL));
    text("unknown property", TISGetInputSourceProperty(now, CFSTR("no such property")));

    CFArrayRef enabled = list(kTISPropertyInputSourceType, kTISTypeKeyboardLayout, false);
    CFArrayRef all = list(kTISPropertyInputSourceType, kTISTypeKeyboardLayout, true);
    int other = 0, off = 0;
    for (CFIndex k = 0; k < CFArrayGetCount(all); ++k)
        other += !CFEqual(TISGetInputSourceProperty((TISInputSourceRef)CFArrayGetValueAtIndex(all, k), kTISPropertyInputSourceType),
                          kTISTypeKeyboardLayout);
    for (CFIndex k = 0; k < CFArrayGetCount(enabled); ++k)
        off += !yes((TISInputSourceRef)CFArrayGetValueAtIndex(enabled, k), kTISPropertyInputSourceIsEnabled);
    printf("more layouts than enabled ones %d, other types %d, not enabled %d\n", CFArrayGetCount(all) > CFArrayGetCount(enabled),
           other, off);

    printf("application encoding %d\n", (int)GetApplicationTextEncoding());
    printf("keyboard type %d\n", LMGetKbdType() > 0);
    int delay = LMGetKeyThresh(), repeat = LMGetKeyRepThresh();
    printf("the first repeat comes later than the next ones %d\n", delay > repeat && repeat > 0);
    LMSetKeyThresh(40);
    LMSetKeyRepThresh(8);
    printf("programs cannot change them %d\n", LMGetKeyThresh() == delay && LMGetKeyRepThresh() == repeat);
    return 0;
}
