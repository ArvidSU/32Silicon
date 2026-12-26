#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *relative(NSString *path, const char *home)
{
    const char *p = [path UTF8String];
    size_t n = strlen(home);
    return strncmp(p, home, n) == 0 ? p + n : p;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    const char *home = getenv("HOME");
    if (!home || !strstr(home, "s32-test-home")) {
        printf("HOME is not a test home; skipping\n");
        return 1;
    }
    printf("home %d\n", strcmp([NSHomeDirectory() UTF8String], home) == 0);
    NSArray *support = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
    NSArray *library = NSSearchPathForDirectoriesInDomains(NSLibraryDirectory, NSUserDomainMask, NO);
    printf("support %s library %s\n", relative([support objectAtIndex:0], home), [[library objectAtIndex:0] UTF8String]);
    printf("tilde %s abbreviated %s\n", relative([@"~/Saves/a.dat" stringByExpandingTildeInPath], home),
           [[[NSString stringWithUTF8String:home] stringByAppendingPathComponent:@"x"] stringByAbbreviatingWithTildeInPath]
               .UTF8String);
    NSURL *caches = [[[NSFileManager defaultManager] URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask]
        objectAtIndex:0];
    printf("caches %s\n", relative([caches path], home));
    NSURL *documents = [[NSFileManager defaultManager] URLForDirectory:NSDocumentDirectory inDomain:NSUserDomainMask
                                                     appropriateForURL:nil create:NO error:NULL];
    printf("documents %s\n", relative([documents path], home));
    NSString *standard = [[[NSString stringWithUTF8String:home] stringByAppendingPathComponent:@"b.dat"] stringByStandardizingPath];
    printf("standardized %d\n", (int)[[@"~/Saves/../b.dat" stringByStandardizingPath] isEqualToString:standard]);
    printf("temporary %d\n", (int)([NSTemporaryDirectory() length] > 0));
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    [defaults registerDefaults:[NSDictionary dictionaryWithObject:@"fallback" forKey:@"Missing"]];
    NSDictionary *literal = @{@"a" : @"1", @"b" : @"2"};
    NSArray *array = @[ @"x", @"y", @"z" ];
    printf("literals %lu %s %lu %s\n", (unsigned long)[literal count], [[literal objectForKey:@"b"] UTF8String],
           (unsigned long)[array count], [[array objectAtIndex:2] UTF8String]);
    [defaults setInteger:42 forKey:@"Level"];
    [defaults setObject:@"Guest" forKey:@"Name"];
    [defaults setBool:YES forKey:@"Full"];
    [defaults setFloat:0.75f forKey:@"Volume"];
    [defaults setDouble:1.5 forKey:@"Ratio"];
    printf("sync %d\n", (int)[defaults synchronize]);
    printf("defaults %ld %s %d %.2f %.2f %s\n", (long)[defaults integerForKey:@"Level"],
           [[defaults stringForKey:@"Name"] UTF8String], (int)[defaults boolForKey:@"Full"],
           [defaults floatForKey:@"Volume"], [defaults doubleForKey:@"Ratio"], [[defaults objectForKey:@"Missing"] UTF8String]);
    NSString *name = [[NSProcessInfo processInfo] processName];
    NSString *file = [NSString stringWithFormat:@"%s/Library/Preferences/%@.plist", home, name];
    if (![[NSFileManager defaultManager] fileExistsAtPath:file])
        file = [NSString stringWithFormat:@"%s/Library/Application Support/32Silicon/Preferences/%@.plist", home, name];
    NSDictionary *stored = [NSDictionary dictionaryWithContentsOfFile:file];
    printf("stored %d %s\n", [[stored objectForKey:@"Level"] intValue], [[stored objectForKey:@"Name"] UTF8String]);
    [defaults removeObjectForKey:@"Level"];
    [defaults synchronize];
    stored = [NSDictionary dictionaryWithContentsOfFile:file];
    printf("removed %d %lu\n", (int)([stored objectForKey:@"Level"] == nil), (unsigned long)[stored count]);
    [defaults setValue:@"High" forKey:@"Quality"];
    printf("kvc %s %s", [[defaults valueForKey:@"Quality"] UTF8String], [[defaults stringForKey:@"Quality"] UTF8String]);
    [defaults setValue:nil forKey:@"Quality"];
    printf(" cleared %d missing %d\n", (int)([defaults objectForKey:@"Quality"] == nil), (int)([defaults valueForKey:@"Nope"] == nil));
    [pool release];
    return 0;
}
