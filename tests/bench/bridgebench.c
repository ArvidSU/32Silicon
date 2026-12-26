#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach_time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void report(const char *name, clock_t start, unsigned calls)
{
    double ns = (double)(clock() - start) / CLOCKS_PER_SEC * 1e9 / calls;
    printf("%s: %.1f ns/call\n", name, ns);
}

int main(int argc, char **argv)
{
    unsigned scale = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
    unsigned n = 1000000 * scale;
    volatile const char *volatile text = "hello, bridge";
    unsigned long sum = 0;

    clock_t t = clock();
    for (unsigned i = 0; i < n; ++i) sum += strlen((const char *)text);
    report("libc strlen", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += mach_absolute_time() & 1;
    report("libsystem mach_absolute_time", t, n);

    CFStringRef s = CFStringCreateWithCString(NULL, "hello, bridge", kCFStringEncodingUTF8);
    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += (unsigned long)CFStringGetLength(s);
    report("cf CFStringGetLength", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += CFBagGetTypeID();
    report("generated CFBagGetTypeID", t, n);

    CFAttributedStringRef a = CFAttributedStringCreate(NULL, s, NULL);
    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += (unsigned long)CFAttributedStringGetLength(a);
    report("generated CFAttributedStringGetLength", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += CFAttributedStringGetString(a) == s;
    report("generated CFAttributedStringGetString", t, n);

    CFMutableArrayRef array = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(array, s);
    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += CFArrayGetValueAtIndex(array, 0) == s;
    report("cf CFArrayGetValueAtIndex", t, n);

    unsigned short buffer[16];
    t = clock();
    for (unsigned i = 0; i < n / 4; ++i) {
        CFStringGetCharacters(s, CFRangeMake(0, 5), buffer);
        sum += buffer[0];
    }
    report("cf CFStringGetCharacters", t, n / 4);

    CFRelease(array);
    CFRelease(a);
    CFRelease(s);
    printf("sum %lu\n", sum);
    return 0;
}
