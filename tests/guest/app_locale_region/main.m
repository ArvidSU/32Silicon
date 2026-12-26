#import <Foundation/Foundation.h>
#include <stdio.h>

static void show(const char *what, NSString *name, NSString *user)
{
    printf("%s: the user's language %d, the user's setting %d\n", what,
           [[name substringToIndex:2] isEqualToString:[user substringToIndex:2]], [name isEqualToString:user]);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *user = [(id)CFPreferencesCopyAppValue(CFSTR("AppleLocale"), kCFPreferencesCurrentApplication) autorelease];
    printf("the user's setting is there %d\n", user != nil);
    if (!user) user = @"en_US";
    NSArray *languages = [[NSUserDefaults standardUserDefaults] objectForKey:@"AppleLanguages"];
    printf("the user's languages are there %d, by CFPreferences %d\n", [languages count] > 0,
           [languages isEqual:[(id)CFPreferencesCopyAppValue(CFSTR("AppleLanguages"), kCFPreferencesCurrentApplication) autorelease]]);
    CFLocaleRef l = CFLocaleCopyCurrent();
    show("CFLocaleCopyCurrent", (id)CFLocaleGetIdentifier(l), user);
    show("currentLocale", [[NSLocale currentLocale] localeIdentifier], user);
    show("autoupdatingCurrentLocale", [[NSLocale autoupdatingCurrentLocale] localeIdentifier], user);
    NSDate *day = [NSDate dateWithTimeIntervalSinceReferenceDate:29000000];
    NSString *seen[2];
    for (int k = 0; k < 2; ++k) {
        NSDateFormatter *f = [[[NSDateFormatter alloc] init] autorelease];
        [f setFormatterBehavior:NSDateFormatterBehavior10_4];
        if (k) [f setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:user] autorelease]];
        [f setDateFormat:@"EEEE MMMM"];
        seen[k] = [f stringFromDate:day];
    }
    printf("a date is written in the user's language %d\n", [seen[0] isEqualToString:seen[1]]);
    printf("the program's language: %s\n", [[[[NSBundle mainBundle] preferredLocalizations] description] UTF8String]);
    [pool release];
    return 0;
}
