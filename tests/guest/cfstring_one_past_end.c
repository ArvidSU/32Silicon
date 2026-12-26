#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

int main(void)
{
    CFStringRef s = CFStringCreateWithCString(NULL, "abc", kCFStringEncodingUTF8);
    UniChar buffer[5] = {0xffff, 0xffff, 0xffff, 0xffff, 0xffff};
    CFStringGetCharacters(s, CFRangeMake(0, CFStringGetLength(s) + 1), buffer);
    printf("%c%c%c terminator %d untouched %d\n", buffer[0], buffer[1], buffer[2], buffer[3] == 0, buffer[4] == 0xffff);
    CFRelease(s);
    return 0;
}
