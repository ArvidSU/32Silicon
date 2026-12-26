// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <Carbon/Carbon.h>
#include <stdio.h>

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    int attributes[] = {kHIWindowBitCloseBox, kHIWindowBitCompositing, 0};
    HIRect bounds = CGRectMake(100, 100, 400, 300);
    WindowRef window = NULL;
    OSStatus err = HIWindowCreate(kDocumentWindowClass, attributes, NULL, kHICoordSpaceScreenPixel, &bounds, &window);
    NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)];
    HIViewRef hiview = NULL;
    OSStatus made = HICocoaViewCreate(view, 0, &hiview);
    printf("window %d, cocoa view %d %d, same view %d\n", (int)err, (int)made, hiview != NULL, HICocoaViewGetView(hiview) == view);
    HIViewRef content = NULL;
    HIViewFindByID(HIViewGetRoot(window), kHIViewWindowContentID, &content);
    HIViewAddSubview(content, hiview);
    HIRect frame = CGRectMake(20, 30, 200, 100);
    HIViewSetFrame(hiview, &frame);
    HIViewSetVisible(hiview, true);
    ShowWindow(window);
    NSRect f = [view frame];
    printf("in a window %d, frame %.0f %.0f %.0f %.0f, hidden %d\n", [view window] != nil, f.origin.x, f.origin.y,
           f.size.width, f.size.height, [view isHidden]);
    HIViewSetVisible(hiview, false);
    printf("hidden after HIViewSetVisible false %d\n", [view isHidden]);
    DisposeWindow(window);
    printf("removed with the window %d\n", [view superview] == nil);
    [view release];
    [pool release];
    return 0;
}
