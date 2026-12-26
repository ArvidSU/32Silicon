// sdk: 10.6
// Options a program is started with count as settings, before all others.
#import <Foundation/Foundation.h>
#include <crt_externs.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>

static void show(NSUserDefaults *d, const char *name)
{
    NSString *key = [NSString stringWithUTF8String:name];
    id value = [d objectForKey:key];
    CFPropertyListRef other = CFPreferencesCopyAppValue((CFStringRef)key, kCFPreferencesCurrentApplication);
    NSString *kind = [value isKindOfClass:[NSString class]] ? @"string" : [value isKindOfClass:[NSArray class]] ? @"array"
                     : [value isKindOfClass:[NSDictionary class]] ? @"dictionary" : [value isKindOfClass:[NSData class]] ? @"data" : @"none";
    NSString *text = [[[value description] componentsSeparatedByString:@"\n"] componentsJoinedByString:@" "];
    printf("%s: %s %s, integer %d, bool %d, CFPreferences %s\n", name, [kind UTF8String], value ? [text UTF8String] : "-",
           (int)[d integerForKey:key], [d boolForKey:key], other ? [(id)other isEqual:value] ? "agrees" : "differs" : "has none");
    if (other) CFRelease(other);
}

int main(int argc, char **argv)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    if (!getenv("SECOND_COPY")) {
        char *again[] = {argv[0], "-colour", "blue", "-count", "12", "-on", "YES", "-list", "(a, b)", "-table", "{k = v;}",
                         "-first", "-second", "word", "loose", "-below", "-5", "--long", "text", "-twice", "1", "-twice", "2",
                         "-space", "two words", "-broken", "(a, b", "-bytes", "<0102>", "-last", NULL};
        pid_t pid = 0;
        int status = 0;
        setenv("SECOND_COPY", "1", 1);
        posix_spawn(&pid, argv[0], NULL, NULL, again, *_NSGetEnviron());
        waitpid(pid, &status, 0);
        return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    }
    NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
    const char *names[] = {"colour", "count", "on", "list", "table", "first", "second", "loose", "below", "5", "-long", "long", "twice",
                           "space", "broken", "bytes", "last"};
    for (unsigned k = 0; k < sizeof(names) / sizeof(*names); ++k) show(d, names[k]);
    printf("volatile domains have the arguments: %d\n", [[d volatileDomainNames] containsObject:NSArgumentDomain]);
    printf("in it: %d\n", (int)[[d volatileDomainForName:NSArgumentDomain] count]);
    printf("in the whole: %d\n", [[d dictionaryRepresentation] objectForKey:@"colour"] != nil);
    [d setObject:@"red" forKey:@"colour"];
    printf("set over an option: %s\n", [[d stringForKey:@"colour"] UTF8String]);
    [d removeObjectForKey:@"colour"];
    printf("removed: %s\n", [[d stringForKey:@"colour"] UTF8String]);
    [d registerDefaults:[NSDictionary dictionaryWithObjectsAndKeys:@"registered", @"count", @"registered", @"unset", nil]];
    printf("registered: %s, %s\n", [[d stringForKey:@"count"] UTF8String], [[d stringForKey:@"unset"] UTF8String]);
    [pool drain];
    return 0;
}
