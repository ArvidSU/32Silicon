// sdk: 10.6
#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#import <QTKit/QTKit.h>
#import <WebKit/WebKit.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreData/CoreData.h>

int main(int argc, char **argv)
{
    [QTMovie class];
    [CALayer class];
    [NSManagedObject class];
    if (argc > 1) {
        int n = objc_getClassList(NULL, 0);
        Class *list = malloc(n * sizeof(Class));
        n = objc_getClassList(list, n);
        for (int k = 0; k < n; ++k)
            if (class_getName(list[k])[0] != '_') printf("%s %d\n", class_getName(list[k]), (int)class_getInstanceSize(list[k]));
        return 0;
    }
    const char *names[] = {"NSObject", "NSString", "NSView", "NSWindow", "NSApplication", "NSControl", "NSCell", "NSOpenGLView", "NSPanel", "NSDocument",
                           "NSThread", "NSImage", "NSBitmapImageRep", "NSTextField", "NSButton", "NSTableView", "QTMovie", "QTMovieView", "CALayer"};
    for (int k = 0; k < 19; ++k) printf("%s %d\n", names[k], (int)class_getInstanceSize(objc_getClass(names[k])));
    printf("meta %d\n", (int)class_getInstanceSize(object_getClass([NSObject class])));
    return 0;
}
