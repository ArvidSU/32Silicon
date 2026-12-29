// sdk: 10.6
/* An app that asks for a later Mac OS X than 10.6 runs on that. */
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    SInt32 minor = 0, bugfix = 0;
    Gestalt(gestaltSystemVersionMinor, &minor);
    Gestalt(gestaltSystemVersionBugFix, &bugfix);
    printf("10.%d.%d\n", (int)minor, (int)bugfix);
    FILE *f = fopen("/System/Library/CoreServices/SystemVersion.plist", "r");
    char line[256];
    int next = 0;
    while (f && fgets(line, sizeof(line), f)) {
        if (next) printf("%s", strchr(line, '<'));
        next = strstr(line, "<key>ProductVersion</key>") != NULL;
    }
    if (f) fclose(f);
    return 0;
}
