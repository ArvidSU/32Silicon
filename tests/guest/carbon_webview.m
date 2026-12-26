// sdk: 10.6
// framework: Carbon
// framework: Cocoa
// framework: WebKit
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#import <WebKit/CarbonUtils.h>
#import <WebKit/HIWebView.h>
#import <WebKit/WebKit.h>

static int loaded;
static char titled[64];

@interface Watcher : NSObject
@end

@implementation Watcher
- (void)webView:(WebView *)sender didFinishLoadForFrame:(WebFrame *)frame { loaded = 1; }
- (void)webView:(WebView *)sender didReceiveTitle:(NSString *)title forFrame:(WebFrame *)frame { strlcpy(titled, [title UTF8String], sizeof(titled)); }
@end

static void place(const char *what, HIViewRef v)
{
    WebView *web = HIWebViewGetWebView(v);
    HIRect r;
    HIViewGetFrame(v, &r);
    NSRect f = [web frame];
    printf("%s: view %g %g %g %g web %g %g visible %d\n", what, r.origin.x, r.origin.y, r.size.width, r.size.height, f.size.width, f.size.height,
           HIViewIsVisible(v));
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    setvbuf(stdout, NULL, _IONBF, 0);
    WebInitForCarbon();
    HIViewRef v = NULL, content = NULL;
    printf("create %d", (int)HIWebViewCreate(&v));
    printf(" %d\n", v != NULL);
    ControlKind kind = {0, 0};
    GetControlKind(v, &kind);
    CFStringRef name = HIObjectCopyClassID((HIObjectRef)v);
    printf("kind %x %x class %s\n", (int)kind.signature, (int)kind.kind, [(NSString *)name UTF8String]);
    WebView *web = HIWebViewGetWebView(v);
    printf("web view %d %d\n", [web isKindOfClass:NSClassFromString(@"WebView")], web == HIWebViewGetWebView(v));
    place("new", v);

    Rect bounds = {100, 100, 400, 500};
    WindowRef w = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowCompositingAttribute | kWindowStandardHandlerAttribute, &bounds, &w);
    HIViewFindByID(HIViewGetRoot(w), kHIViewWindowContentID, &content);
    printf("add %d\n", (int)HIViewAddSubview(content, v));
    HIRect frame = {{20, 30}, {300, 200}};
    HIViewSetFrame(v, &frame);
    HIViewSetVisible(v, true);
    ShowWindow(w);
    place("placed", v);

    [web setFrameLoadDelegate:[Watcher new]];
    [[web mainFrame] loadHTMLString:@"<html><head><title>Hello</title></head><body><p id=a>some text</p></body></html>" baseURL:nil];
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:10];
    while ((!loaded || !titled[0]) && [end timeIntervalSinceNow] > 0) RunCurrentEventLoop(0.05);
    printf("title %s\n", titled);
    printf("loaded %d\n", loaded);
    printf("script %s\n", [[web stringByEvaluatingJavaScriptFromString:@"document.getElementById('a').innerText + ' ' + window.innerWidth"] UTF8String]);
    frame.size.width = 250;
    HIViewSetFrame(v, &frame);
    RunCurrentEventLoop(0.1);
    place("narrower", v);
    HIViewSetVisible(v, false);
    place("hidden", v);
    printf("none %d %d\n", HIWebViewGetWebView(content) != nil, HIWebViewGetWebView(NULL) != nil);

    HIViewRef cocoa = NULL;
    HICocoaViewCreate(NULL, 0, &cocoa);
    printf("cocoa view class %s\n", [(NSString *)HIObjectCopyClassID((HIObjectRef)cocoa) UTF8String]);

    NSImage *image = [[[NSImage alloc] initWithSize:NSMakeSize(8, 4)] autorelease];
    [image lockFocus];
    [[NSColor redColor] set];
    NSRectFill(NSMakeRect(0, 0, 8, 4));
    [image unlockFocus];
    image = [[[NSImage alloc] initWithData:[image TIFFRepresentation]] autorelease];
    CGImageRef cg = WebConvertNSImageToCGImageRef(image);
    printf("image %d", cg != NULL);
    if (cg) {
        unsigned char pixel[8 * 4 * 4] = {0};
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGContextRef context = CGBitmapContextCreate(pixel, 8, 4, 8, 32, rgb, kCGImageAlphaPremultipliedLast);
        CGContextDrawImage(context, CGRectMake(0, 0, 8, 4), cg);
        printf(" %d %d kept %d red %d alpha %d", (int)CGImageGetWidth(cg), (int)CGImageGetHeight(cg), CFGetRetainCount(cg) > 0, pixel[0] > 200, pixel[3]);
    }
    printf("\n");
    DisposeWindow(w);
    [pool release];
    return 0;
}
