// sdk: 10.6
// NSWorkspace and NSTask start a 32-bit program, with the arguments, environment and folder it
// was given, and refuse what is missing. The program launches a copy of itself in a bundle of
// its own.
#import <Cocoa/Cocoa.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char base[1024], bundle[1100], program[1200], note[1200];

static void copy(const char *from, const char *to)
{
    FILE *a = fopen(from, "rb"), *b = fopen(to, "wb");
    char buffer[4096];
    size_t n;
    while (a && b && (n = fread(buffer, 1, sizeof(buffer), a)) > 0)
        fwrite(buffer, 1, n, b);
    if (a)
        fclose(a);
    if (b)
        fclose(b);
    chmod(to, 0755);
}

static int child(int argc, char **argv)
{
    char path[1200], final[1200], cwd[1024] = "?";
    uint32_t size = sizeof(path);
    _NSGetExecutablePath(path, &size);
    char *end = strstr(path, "/Helper.app");
    if (!end)
        return 0;
    strcpy(end, "/note.txt.new");
    FILE *f = fopen(path, "w");
    getcwd(cwd, sizeof(cwd));
    const char *value = getenv("S32_LAUNCH_VALUE");
    fprintf(f, "cwd %s value %s args", strcmp(cwd, "/") ? "folder" : "/", value ? value : "none");
    for (int k = 1; k < argc; ++k)
        fprintf(f, " %s", strncmp(argv[k], "-psn_", 5) ? argv[k] : "-psn");
    fclose(f);
    strcpy(final, path);
    final[strlen(final) - 4] = 0;
    rename(path, final);
    return 3;
}

static void wait_note(const char *label, int ok)
{
    char line[1024] = "nothing ran";
    for (int k = 0; k < 100 && ok && access(note, F_OK); ++k)
        usleep(50000);
    FILE *f = fopen(note, "r");
    if (f) {
        fgets(line, sizeof(line), f);
        fclose(f);
        unlink(note);
    }
    printf("%s %d: %s\n", label, ok, line);
    usleep(300000);
}

int main(int argc, char **argv)
{
    char self[1200];
    uint32_t size = sizeof(self);
    _NSGetExecutablePath(self, &size);
    if (strstr(self, "/Helper.app/"))
        return child(argc, argv);
    setvbuf(stdout, NULL, _IOLBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    realpath(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", base);
    snprintf(bundle, sizeof(bundle), "%s/Helper.app", base);
    snprintf(note, sizeof(note), "%s/note.txt", base);
    mkdir(bundle, 0755);
    snprintf(program, sizeof(program), "%s/Contents", bundle);
    mkdir(program, 0755);
    snprintf(program, sizeof(program), "%s/Contents/Info.plist", bundle);
    FILE *f = fopen(program, "w");
    fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist "
          "version=\"1.0\"><dict><key>CFBundleExecutable</key><string>Helper</string>"
          "<key>CFBundleIdentifier</key><string>org.example.s32helper</string><key>CFBundlePackageType</"
          "key><string>APPL</string>"
          "<key>LSBackgroundOnly</key><true/></dict></plist>\n",
          f);
    fclose(f);
    snprintf(program, sizeof(program), "%s/Contents/MacOS", bundle);
    mkdir(program, 0755);
    snprintf(program, sizeof(program), "%s/Contents/MacOS/Helper", bundle);
    copy(self, program);
    unlink(note);
    chdir(base);

    NSWorkspace *w = [NSWorkspace sharedWorkspace];
    NSString *path = [NSString stringWithUTF8String:bundle];
    wait_note("launchApplication:", [w launchApplication:path]);
    wait_note("launchApplication:showIcon:autolaunch:", [w launchApplication:path showIcon:NO autolaunch:NO]);
    wait_note("openFile:", [w openFile:path]);
    wait_note("openURL:", [w openURL:[NSURL fileURLWithPath:path]]);
    NSDictionary *settings = [NSDictionary
        dictionaryWithObjectsAndKeys:[NSArray arrayWithObjects:@"one", @"two words", nil],
                                     NSWorkspaceLaunchConfigurationArguments,
                                     [NSDictionary dictionaryWithObject:@"set" forKey:@"S32_LAUNCH_VALUE"],
                                     NSWorkspaceLaunchConfigurationEnvironment, nil];
    NSError *error = nil;
    NSRunningApplication *running = [w launchApplicationAtURL:[NSURL fileURLWithPath:path]
                                                      options:NSWorkspaceLaunchDefault
                                                configuration:settings
                                                        error:&error];
    wait_note("launchApplicationAtURL:", running != nil);
    printf("missing %d\n", [w launchApplication:@"/no/such/thing.app"]);
    printf("missing name %d\n", [w launchApplication:@"S32 No Such Application"]);
    printf("missing file %d\n", [w openFile:@"/no/such/thing.txt"]);
    printf("missing url %d\n", [w openURL:[NSURL fileURLWithPath:@"/no/such/thing.txt"]]);
    printf("unknown scheme %d\n", [w openURL:[NSURL URLWithString:@"zzqqx://hello"]]);
    error = nil;
    running = [w launchApplicationAtURL:[NSURL fileURLWithPath:@"/no/such/thing.app"]
                                options:0
                          configuration:[NSDictionary dictionary]
                                  error:&error];
    printf("missing at url %d %s %d\n", running != nil, [[error domain] UTF8String], (int)[error code]);

    NSTask *task = [[NSTask alloc] init];
    [task setLaunchPath:[NSString stringWithUTF8String:program]];
    [task setArguments:[NSArray arrayWithObjects:@"three", nil]];
    [task setCurrentDirectoryPath:[NSString stringWithUTF8String:base]];
    NSMutableDictionary *env = [[[[NSProcessInfo processInfo] environment] mutableCopy] autorelease];
    [env setObject:@"task" forKey:@"S32_LAUNCH_VALUE"];
    [task setEnvironment:env];
    [task launch];
    [task waitUntilExit];
    wait_note("NSTask", 1);
    printf("task status %d running %d\n", [task terminationStatus], [task isRunning]);
    task = [NSTask launchedTaskWithLaunchPath:[NSString stringWithUTF8String:program] arguments:[NSArray array]];
    [task waitUntilExit];
    wait_note("launchedTask", 1);
    printf("task status %d\n", [task terminationStatus]);
    [pool drain];
    return 0;
}
