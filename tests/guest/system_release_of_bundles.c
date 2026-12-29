// sdk: 10.6
/* An app whose program file names no SDK runs on the system that its Info.plist names, also inside another app. */
#include <CoreServices/CoreServices.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const struct {
    const char *what, *bundle, *info;
} apps[] = {
    {"made with the 10.9 SDK", "Made.app", "<key>DTSDKName</key><string>macosx10.9</string>"},
    {"asks for 10.8.3 on i386", "Asks.app",
     "<key>LSMinimumSystemVersion</key><string>10.6</string><key>LSMinimumSystemVersionByArchitecture</key>"
     "<dict><key>i386</key><string>10.8.3</string><key>x86_64</key><string>10.9</string></dict>"},
    {"asks for 10.9", "Outer.app", "<key>LSMinimumSystemVersion</key><string>10.9</string>"},
    {"inside that, asks for 10.7.5", "Outer.app/Contents/MacOS/Asks.app", "<key>LSMinimumSystemVersion</key><string>10.7.5</string>"},
    {"inside that, asks for nothing", "Outer.app/Contents/MacOS/Plain.app", ""},
};

enum { VERSION_MIN_MACOSX = 0x24 }; /* its command, size, system and SDK */

/* A copy whose file names no SDK */
static int copy_program(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb"), *out = fopen(to, "wb");
    static union {
        struct mach_header header;
        char bytes[1 << 20];
    } file;
    size_t size = in ? fread(file.bytes, 1, sizeof(file), in) : 0;
    if (!size || size == sizeof(file) || !out) return 1;
    struct load_command *command = (struct load_command *)(&file.header + 1);
    for (uint32_t k = 0; k < file.header.ncmds; ++k) {
        if (command->cmd == VERSION_MIN_MACOSX) ((uint32_t *)command)[3] = 0;
        command = (struct load_command *)((char *)command + command->cmdsize);
    }
    fclose(in);
    return fwrite(file.bytes, 1, size, out) != size || fclose(out) || chmod(to, 0755);
}

int main(int argc, char **argv)
{
    if (getenv("S32_TEST_BUNDLE")) {
        SInt32 minor = 0, bugfix = 0;
        Gestalt(gestaltSystemVersionMinor, &minor);
        Gestalt(gestaltSystemVersionBugFix, &bugfix);
        printf("10.%d.%d\n", (int)minor, (int)bugfix);
        return 0;
    }
    char runtime[1024] = "", contents[1024], path[1100], command[4096];
    FILE *f = popen("ps -o comm= -p $PPID", "r");
    if (!f || !fgets(runtime, sizeof(runtime), f)) return 1;
    pclose(f);
    runtime[strcspn(runtime, "\n")] = 0;
    for (size_t k = 0; k < sizeof(apps) / sizeof(apps[0]); ++k) {
        snprintf(contents, sizeof(contents), "%s/%s/Contents", getenv("TMPDIR"), apps[k].bundle);
        snprintf(command, sizeof(command), "mkdir -p '%s/MacOS'", contents);
        snprintf(path, sizeof(path), "%s/MacOS/game", contents);
        if (system(command) || copy_program(argv[0], path)) return 2;
        snprintf(path, sizeof(path), "%s/Info.plist", contents);
        if (!(f = fopen(path, "w"))) return 3;
        fprintf(f, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>"
                   "<key>CFBundleExecutable</key><string>game</string>%s</dict></plist>\n", apps[k].info);
        fclose(f);
        printf("%s: ", apps[k].what);
        fflush(stdout);
        snprintf(command, sizeof(command), "S32_TEST_BUNDLE=1 '%s' '%s/MacOS/game'", runtime, contents);
        if (system(command)) return 4;
    }
    return 0;
}
