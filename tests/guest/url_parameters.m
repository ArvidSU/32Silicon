#import <Foundation/Foundation.h>
#include <stdio.h>

static const char *text(id value) { return value ? [[value description] UTF8String] : "(null)"; }

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    static const char *const specs[] = {"http://h/a;p", "http://h/a;p;q?r#f", "http://h/a;x/b", "http://h/a;x/b;y", "http://h/a;?q", "http://h/;p", "http://h;p", "http://h;p/a",
        "http://h/a?b;c", "http://h/a#b;c", "a;p", "b;p?q", ";p", "file:///tmp/a;b", "file://localhost/tmp/a;b/", "http://h/a%3Bb;c%20d", "mailto:x;y", "http://h/d/;p", "../e;f", "ftp://h/x;type=i"};
    NSURL *base = [NSURL URLWithString:@"http://base/one/two;three?four"];
    for (int k = 0; k < 20; ++k) {
        NSString *spec = [NSString stringWithUTF8String:specs[k]];
        for (int r = 0; r < 2; ++r) {
            NSURL *url = [NSURL URLWithString:spec relativeToURL:r ? base : nil];
            if (r && [spec rangeOfString:@":"].length) continue;
            printf("%s: nspath %s param %s query %s specifier %s last %s ext %s\n", specs[k], text([url path]), text([url parameterString]), text([url query]),
                   text([url resourceSpecifier]), text([url lastPathComponent]), text([url pathExtension]));
            CFURLRef c = (CFURLRef)url;
            Boolean absolute = 9;
            printf("  path %s", text((id)CFURLCopyPath(c)));
            printf(" strict %s", text((id)CFURLCopyStrictPath(c, &absolute)));
            printf(" %d param %s", absolute, text((id)CFURLCopyParameterString(c, CFSTR(""))));
            printf(" raw %s", text((id)CFURLCopyParameterString(c, NULL)));
            printf(" specifier %s", text((id)CFURLCopyResourceSpecifier(c)));
            printf(" file %s", text((id)CFURLCopyFileSystemPath(c, kCFURLPOSIXPathStyle)));
            printf(" last %s", text((id)CFURLCopyLastPathComponent(c)));
            printf(" dir %d", CFURLHasDirectoryPath(c));
            CFRange separators, range = CFURLGetByteRangeForComponent(c, kCFURLComponentPath, &separators);
            printf(" ranges %ld,%ld/%ld,%ld", range.location, range.length, separators.location, separators.length);
            range = CFURLGetByteRangeForComponent(c, kCFURLComponentParameterString, &separators);
            printf(" %ld,%ld/%ld,%ld", range.location, range.length, separators.location, separators.length);
            range = CFURLGetByteRangeForComponent(c, kCFURLComponentResourceSpecifier, &separators);
            printf(" %ld,%ld/%ld,%ld\n", range.location, range.length, separators.location, separators.length);
            printf("  absolute %s", text([url absoluteString]));
            printf(" add %s", text((id)CFURLCreateCopyAppendingPathComponent(NULL, c, CFSTR("z"), false)));
            printf(" less %s", text((id)CFURLCreateCopyDeletingLastPathComponent(NULL, c)));
            printf(" ext %s", text((id)CFURLCreateCopyAppendingPathExtension(NULL, c, CFSTR("e"))));
            printf(" standard %s\n", text([[url standardizedURL] absoluteString]));
        }
    }
    printf("file path with one: %s\n", text([NSURL fileURLWithPath:@"/tmp/a;b?c#d%e:f"]));
    [pool drain];
    return 0;
}
