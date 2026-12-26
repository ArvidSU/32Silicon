// sdk: 10.6
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    SInt32 v = 0, major = 0, minor = 0, bugfix = 0;
    Gestalt(gestaltSystemVersion, &v);
    Gestalt(gestaltSystemVersionMajor, &major);
    Gestalt(gestaltSystemVersionMinor, &minor);
    Gestalt(gestaltSystemVersionBugFix, &bugfix);
    printf("sysv %x, %d.%d.%d\n", (unsigned)v, (int)major, (int)minor, (int)bugfix);
    FILE *f = fopen("/System/Library/CoreServices/SystemVersion.plist", "r");
    char line[256];
    int next = 0;
    while (f && fgets(line, sizeof(line), f)) {
        if (next) {
            printf("plist %s", strchr(line, '<'));
            next = 0;
        }
        if (strstr(line, "<key>ProductVersion</key>") || strstr(line, "<key>ProductBuildVersion</key>")) next = 1;
    }
    if (f) fclose(f);
    return 0;
}
