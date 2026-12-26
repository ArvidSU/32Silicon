#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

/* a value as text: strings as they are, numbers, booleans, dates in seconds, arrays, dictionaries by key order */
static const char *show(CFTypeRef value)
{
    static char ring[16][2000];
    static int turn;
    char *out = ring[turn++ & 15];
    if (!value) return "(null)";
    CFTypeID type = CFGetTypeID(value);
    if (type == CFStringGetTypeID()) {
        if (!CFStringGetCString(value, out, 2000, kCFStringEncodingUTF8)) strcpy(out, "(not text)");
        for (char *p = out; *p; ++p)
            if (*p == '\n' || *p == '\r') *p = '~';
    } else if (type == CFNumberGetTypeID()) {
        double d = 0;
        CFNumberGetValue(value, kCFNumberDoubleType, &d);
        snprintf(out, 2000, "%g", d);
    } else if (type == CFBooleanGetTypeID()) {
        strcpy(out, CFBooleanGetValue(value) ? "true" : "false");
    } else if (type == CFDateGetTypeID()) {
        snprintf(out, 2000, "date %.3f", CFDateGetAbsoluteTime(value));
    } else if (type == CFDataGetTypeID()) {
        int n = snprintf(out, 2000, "<%ld:", CFDataGetLength(value));
        for (CFIndex k = 0; k < CFDataGetLength(value) && k < 40; ++k) n += snprintf(out + n, 2000 - n, "%02x", CFDataGetBytePtr(value)[k]);
        strcat(out, ">");
    } else if (type == CFURLGetTypeID()) {
        return show(CFURLGetString(value));
    } else if (type == CFLocaleGetTypeID()) {
        return show(CFLocaleGetIdentifier(value));
    } else if (type == CFTimeZoneGetTypeID()) {
        return show(CFTimeZoneGetName(value));
    } else if (type == CFArrayGetTypeID()) {
        strcpy(out, "[");
        for (CFIndex k = 0; k < CFArrayGetCount(value); ++k) {
            if (k) strlcat(out, ", ", 2000);
            strlcat(out, show(CFArrayGetValueAtIndex(value, k)), 2000);
        }
        strlcat(out, "]", 2000);
    } else if (type == CFDictionaryGetTypeID()) {
        CFIndex n = CFDictionaryGetCount(value);
        const void *keys[200], *values[200];
        if (n > 200) return "(big dictionary)";
        CFDictionaryGetKeysAndValues(value, keys, values);
        strcpy(out, "{");
        for (CFIndex k = 0; k < n; ++k) {
            CFIndex least = -1;
            for (CFIndex j = 0; j < n; ++j)
                if (keys[j] && (least < 0 || strcmp(show(keys[j]), show(keys[least])) < 0)) least = j;
            if (k) strlcat(out, ", ", 2000);
            strlcat(out, show(keys[least]), 2000);
            strlcat(out, "=", 2000);
            strlcat(out, show(values[least]), 2000);
            keys[least] = NULL;
        }
        strlcat(out, "}", 2000);
    } else {
        snprintf(out, 2000, "a %s", show(CFCopyTypeIDDescription(type)));
    }
    return out;
}

static inline CFStringRef str(const char *utf8) { return CFStringCreateWithCString(NULL, utf8, kCFStringEncodingUTF8); }

static inline CFNumberRef num(double d) { return CFNumberCreate(NULL, kCFNumberDoubleType, &d); }

static inline CFMutableArrayRef array_of(const char *words)
{
    CFMutableArrayRef array = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    char copy[500], *at = copy, *word;
    strlcpy(copy, words, sizeof(copy));
    while ((word = strsep(&at, " "))) CFArrayAppendValue(array, str(word));
    return array;
}
