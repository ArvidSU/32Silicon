// sdk: 10.6
// framework: Cocoa
// framework: WebKit
// framework: JavaScriptCore
#import <Cocoa/Cocoa.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import <WebKit/WebKit.h>

static JSValueRef twice(JSContextRef c, JSObjectRef f, JSObjectRef this, size_t n, const JSValueRef v[], JSValueRef *exception)
{
    return JSValueMakeNumber(c, n ? 2 * JSValueToNumber(c, v[0], exception) : 0);
}

@interface Watcher : NSObject {
@public
    int loaded;
}
@end

@implementation Watcher
- (void)webView:(WebView *)sender didFinishLoadForFrame:(WebFrame *)frame { loaded = 1; }
@end

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    [[NSBundle bundleWithPath:@"/System/Library/Frameworks/WebKit.framework"] load];
    WebView *web = [[NSClassFromString(@"WebView") alloc] initWithFrame:NSMakeRect(0, 0, 200, 100)];
    Watcher *watcher = [Watcher new];
    [web setFrameLoadDelegate:watcher];
    [[web mainFrame] loadHTMLString:@"<html><body><script>var answer = 21; function hi(who) { return 'hi ' + who; }</script></body></html>" baseURL:nil];
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:10];
    while (!watcher->loaded && [end timeIntervalSinceNow] > 0) [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    printf("loaded %d\n", watcher->loaded);

    JSGlobalContextRef js = [[web mainFrame] globalContext];
    JSObjectRef window = JSContextGetGlobalObject(js);
    JSStringRef name = JSStringCreateWithUTF8CString("twice"), answer = JSStringCreateWithUTF8CString("answer");
    printf("context %d window %d answer %g\n", js != NULL, window != NULL, JSValueToNumber(js, JSObjectGetProperty(js, window, answer, NULL), NULL));
    JSObjectSetProperty(js, window, name, JSObjectMakeFunctionWithCallback(js, name, twice), kJSPropertyAttributeNone, NULL);
    printf("page calls the program: %s\n", [[web stringByEvaluatingJavaScriptFromString:@"String(twice(answer))"] UTF8String]);
    printf("script object says %s\n", [[[web windowScriptObject] callWebScriptMethod:@"hi" withArguments:[NSArray arrayWithObject:@"there"]] UTF8String]);
    printf("same window %d\n", [[web windowScriptObject] JSObject] == window);
    for (int k = 0; k < 5000; ++k) JSObjectMake(js, NULL, NULL);
    JSGarbageCollect(js);
    printf("still there %g\n", JSValueToNumber(js, JSObjectGetProperty(js, window, answer, NULL), NULL));
    [web close];
    [web release];
    [pool release];
    printf("closed\n");
    return 0;
}
