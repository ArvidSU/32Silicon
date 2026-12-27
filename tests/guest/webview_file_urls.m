// sdk: 10.6
// framework: Cocoa
// framework: WebKit
// The addresses a web view reports for local pages: until macOS 10.12 WebKit kept the host of file://localhost/... addresses.
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#include <stdlib.h>
#include <unistd.h>

static NSString *folder;

static void show(const char *what, id address)
{
    NSString *text = [address isKindOfClass:[NSURL class]] ? [address absoluteString] : address;
    NSRange at = text ? [text rangeOfString:folder] : NSMakeRange(NSNotFound, 0);
    if (at.location != NSNotFound) text = [text stringByReplacingCharactersInRange:at withString:@"DIR/"];
    printf("  %s %s\n", what, text ? [text UTF8String] : "(null)");
}

@interface Watcher : NSObject {
@public
    int loaded, asked;
    NSString *expected;
}
@end

@implementation Watcher
- (void)webView:(WebView *)w decidePolicyForNavigationAction:(NSDictionary *)action request:(NSURLRequest *)request
          frame:(WebFrame *)frame decisionListener:(id)listener
{
    show("asked about", [request URL]);
    show("  document", [request mainDocumentURL]);
    show("  action", [action objectForKey:@"WebActionOriginalURLKey"]);
    if (expected) printf("    as given %d\n", [[[request URL] absoluteString] isEqualToString:expected]);
    ++asked;
    [listener use];
}
- (NSURLRequest *)webView:(WebView *)w resource:(id)identifier willSendRequest:(NSURLRequest *)request
         redirectResponse:(NSURLResponse *)response fromDataSource:(WebDataSource *)source
{
    show("request", [request URL]);
    return request;
}
- (void)webView:(WebView *)w didFinishLoadForFrame:(WebFrame *)frame { loaded = 1; }
@end

static void finish(WebView *web, Watcher *watcher)
{
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:10];
    while (!watcher->loaded && [end timeIntervalSinceNow] > 0)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    WebDataSource *source = [[web mainFrame] dataSource];
    printf("  loaded %d\n", watcher->loaded);
    show("frame", [web mainFrameURL]);
    show("source", [[source request] URL]);
    show("first", [[source initialRequest] URL]);
    show("response", [[source response] URL]);
    watcher->loaded = 0;
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    [[NSBundle bundleWithPath:@"/System/Library/Frameworks/WebKit.framework"] load];
    char name[] = "/private/tmp/webview_urls.XXXXXX";
    if (!mkdtemp(name)) return 1;
    NSString *path = [NSString stringWithUTF8String:name], *page = [path stringByAppendingPathComponent:@"first page.html"];
    folder = [[path stringByAppendingString:@"/"] retain];
    [@"<html><body><a href='second.html'>next</a><img src='a%20b.png'></body></html>" writeToFile:page atomically:NO encoding:NSUTF8StringEncoding error:NULL];
    [@"<html><body>second</body></html>" writeToFile:[path stringByAppendingPathComponent:@"second.html"] atomically:NO encoding:NSUTF8StringEncoding error:NULL];

    WebView *web = [[NSClassFromString(@"WebView") alloc] initWithFrame:NSMakeRect(0, 0, 200, 100) frameName:nil groupName:nil];
    Watcher *watcher = [Watcher new];
    [web setFrameLoadDelegate:watcher];
    [web setPolicyDelegate:watcher];
    [web setResourceLoadDelegate:watcher];

    printf("address with the host\n");
    watcher->expected = [NSString stringWithFormat:@"file://localhost%s/first%%20page.html", name];
    [web setMainFrameURL:watcher->expected];
    finish(web, watcher);
    printf("its link\n");
    watcher->expected = nil;
    [web stringByEvaluatingJavaScriptFromString:@"location.href = document.links[0].href"];
    finish(web, watcher);
    printf("back\n");
    [web goBack];
    finish(web, watcher);
    printf("address without it\n");
    watcher->expected = [NSString stringWithFormat:@"file://%s/first%%20page.html", name];
    [web setMainFrameURL:watcher->expected];
    finish(web, watcher);
    printf("from a path\n");
    NSURL *url = [NSURL fileURLWithPath:page];
    watcher->expected = [url absoluteString];
    [[web mainFrame] loadRequest:[NSURLRequest requestWithURL:url]];
    finish(web, watcher);
    printf("page in memory\n");
    watcher->expected = nil;
    [[web mainFrame] loadHTMLString:@"<html><body><a href='second.html'>next</a></body></html>" baseURL:[NSURL fileURLWithPath:path]];
    finish(web, watcher);

    [web close];
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
    [pool release];
    return 0;
}
