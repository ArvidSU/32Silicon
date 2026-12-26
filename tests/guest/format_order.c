// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <stdarg.h>
#include <stdio.h>

static void both(const char *format, ...)
{
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    printf("%-14s c  [%s]\n", format, text);
    CFStringRef f = CFStringCreateWithCString(NULL, format, kCFStringEncodingASCII);
    va_start(args, format);
    CFStringRef s = CFStringCreateWithFormatAndArguments(NULL, NULL, f, args);
    va_end(args);
    text[0] = 0;
    CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%-14s cf [%s]\n", format, text);
    CFRelease(s);
    CFRelease(f);
}

int main(void)
{
    both("%10#llx|%d", 0x1234ULL, 7);
    both("%18#llx|%d", 0x123456789aULL, 7);
    both("%#10llx|%d", 0x1234ULL, 7);
    both("%6-d|%d", 42, 7);
    both("%6+d|%d", 42, 7);
    both("%6 d|%d", 42, 7);
    both("%6-+d|%d", 42, 7);
    both("%-6#x|%d", 42, 7);
    both("%60d|%d", 42, 7);
    both("%.3+d|%d", 42, 7);
    both("%8.3#x|%d", 42, 7);
    both("%.2#8x|%d", 42, 7);
    both("%6-s|%d", "ab", 7);
    both("%.1-6s|%d", "ab", 7);
    both("%8#.1f|%d", 2.0, 7);
    both("%l8d|%d", 42, 7);
    both("%h#x|%d", 0x12345, 7);
    both("%*-d|%d", 6, 42, 7);
    both("%-*d|%d", 6, 42, 7);
    both("%5*d|%d", 6, 42, 7);
    both("%lhd|%d", 0x12345, 7);
    both("%hld|%d", 0x12345, 7);
    both("%llhx|%d", 0x123456789aULL, 7);
    both("%lld|%d", 1LL << 40, 7);
    both("%l ld|%d", 1LL << 40, 7);
    both("%+ d|%d", 42, 7);
    both("% +d|%d", 42, 7);
    both("%-06d|%d", 42, 7);
    both("%0-6d|%d", 42, 7);
    both("%--6d|%d", 42, 7);
    both("%6--------d|%d", 42, 7);
    return 0;
}
