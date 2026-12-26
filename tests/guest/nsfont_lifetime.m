#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

int main(void)
{
    NSAutoreleasePool *outer = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSFont *fonts[3];
    CGFloat sizes[3] = {37.25, 41.75, 53.5};
    for (int i = 0; i < 3; ++i) {
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        fonts[i] = [[NSFontManager sharedFontManager] fontWithFamily:@"Helvetica" traits:NSBoldFontMask weight:9
                                                                size:sizes[i]];
        [pool drain];
    }
    NSAutoreleasePool *churn = [[NSAutoreleasePool alloc] init];
    for (int i = 0; i < 2000; ++i) [[NSMutableString alloc] initWithFormat:@"%d", i];
    [churn drain];
    for (int i = 0; i < 3; ++i)
        printf("font %d: %.2f bold %d\n", i, (double)[fonts[i] pointSize],
               ([[NSFontManager sharedFontManager] traitsOfFont:fonts[i]] & NSBoldFontMask) != 0);
    [outer drain];
    return 0;
}
