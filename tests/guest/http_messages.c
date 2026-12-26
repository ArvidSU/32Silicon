// sdk: 10.6
// HTTP messages, authentication and transfers to a server on this machine.
#include <CoreServices/CoreServices.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static const char *text(CFTypeRef s)
{
    static char out[8][512];
    static int turn;
    char *p = out[turn++ & 7];
    if (!s)
        return "(null)";
    if (CFGetTypeID(s) == CFDataGetTypeID()) {
        CFIndex n = CFDataGetLength(s);
        CFDataGetBytes(s, CFRangeMake(0, n > 511 ? 511 : n), (UInt8 *)p);
        p[n > 511 ? 511 : n] = 0;
        return p;
    }
    if (CFGetTypeID(s) == CFURLGetTypeID())
        s = CFURLGetString(s);
    if (CFGetTypeID(s) != CFStringGetTypeID())
        return "(other)";
    CFStringGetCString(s, p, 512, kCFStringEncodingUTF8);
    return p;
}

static void show_headers(CFHTTPMessageRef m)
{
    CFDictionaryRef all = CFHTTPMessageCopyAllHeaderFields(m);
    if (!all) {
        printf(" headers none\n");
        return;
    }
    CFIndex n = CFDictionaryGetCount(all);
    const void *keys[32];
    CFDictionaryGetKeysAndValues(all, keys, NULL);
    CFMutableArrayRef sorted = CFArrayCreateMutable(NULL, 0, NULL);
    for (CFIndex k = 0; k < n; ++k)
        CFArrayAppendValue(sorted, keys[k]);
    CFArraySortValues(sorted, CFRangeMake(0, n), (CFComparatorFunction)CFStringCompare, NULL);
    printf(" headers %ld", n);
    for (CFIndex k = 0; k < n; ++k)
        printf(" [%s=%s]", text(CFArrayGetValueAtIndex(sorted, k)),
               text(CFDictionaryGetValue(all, CFArrayGetValueAtIndex(sorted, k))));
    printf("\n");
}

static void lines(const char *label, CFDataRef d)
{
    printf("%s:", label);
    if (!d)
        printf(" (null)");
    const UInt8 *p = d ? CFDataGetBytePtr(d) : NULL;
    for (CFIndex k = 0; d && k < CFDataGetLength(d); ++k) {
        if (p[k] == '\r')
            printf("\\r");
        else if (p[k] == '\n')
            printf("\\n");
        else
            putchar(p[k]);
    }
    printf("\n");
}

static void messages(void)
{
    CFURLRef url = CFURLCreateWithString(NULL, CFSTR("http://example.com:8080/a%20b/c?x=1#part"), NULL);
    CFHTTPMessageRef m = CFHTTPMessageCreateRequest(NULL, CFSTR("POST"), url, kCFHTTPVersion1_1);
    printf("request %d version %s method %s url %s status %ld line %s\n", CFHTTPMessageIsRequest(m),
           text(CFHTTPMessageCopyVersion(m)), text(CFHTTPMessageCopyRequestMethod(m)),
           text(CFHTTPMessageCopyRequestURL(m)), CFHTTPMessageGetResponseStatusCode(m),
           text(CFHTTPMessageCopyResponseStatusLine(m)));
    printf("complete %d", CFHTTPMessageIsHeaderComplete(m));
    show_headers(m);
    CFHTTPMessageSetHeaderFieldValue(m, CFSTR("X-Test"), CFSTR("one"));
    CFHTTPMessageSetHeaderFieldValue(m, CFSTR("x-test"), CFSTR("two"));
    CFHTTPMessageSetHeaderFieldValue(m, CFSTR("Accept"), CFSTR("*/*"));
    CFHTTPMessageSetHeaderFieldValue(m, CFSTR("Gone"), CFSTR("here"));
    CFHTTPMessageSetHeaderFieldValue(m, CFSTR("Gone"), NULL);
    printf("X-TEST is %s missing %s", text(CFHTTPMessageCopyHeaderFieldValue(m, CFSTR("X-TEST"))),
           text(CFHTTPMessageCopyHeaderFieldValue(m, CFSTR("None"))));
    show_headers(m);
    printf("body before %s", text(CFHTTPMessageCopyBody(m)));
    CFHTTPMessageSetBody(m, CFDataCreate(NULL, (const UInt8 *)"a=1&b=2", 7));
    printf(" after %s", text(CFHTTPMessageCopyBody(m)));
    show_headers(m);
    lines("serialized", CFHTTPMessageCopySerializedMessage(m));
    CFHTTPMessageRef copy = CFHTTPMessageCreateCopy(NULL, m);
    CFHTTPMessageSetHeaderFieldValue(copy, CFSTR("Accept"), CFSTR("none"));
    printf("copy %s original %s\n", text(CFHTTPMessageCopyHeaderFieldValue(copy, CFSTR("Accept"))),
           text(CFHTTPMessageCopyHeaderFieldValue(m, CFSTR("Accept"))));

    CFHTTPMessageRef r = CFHTTPMessageCreateResponse(NULL, 404, NULL, kCFHTTPVersion1_0);
    printf("response %d %ld %s %s\n", CFHTTPMessageIsRequest(r), CFHTTPMessageGetResponseStatusCode(r),
           text(CFHTTPMessageCopyResponseStatusLine(r)), text(CFHTTPMessageCopyVersion(r)));
    printf("  method %s url %s\n", text(CFHTTPMessageCopyRequestMethod(r)), text(CFHTTPMessageCopyRequestURL(r)));
    r = CFHTTPMessageCreateResponse(NULL, 299, CFSTR("Fine"), kCFHTTPVersion1_1);
    CFHTTPMessageSetHeaderFieldValue(r, CFSTR("Content-Length"), CFSTR("2"));
    CFHTTPMessageSetBody(r, CFDataCreate(NULL, (const UInt8 *)"ok", 2));
    lines("serialized", CFHTTPMessageCopySerializedMessage(r));
}

static void parsing(void)
{
    static const char *const parts[] = {"HTTP/1.1 301 Moved",
                                        " Permanently\r\nLocation: http://a/b\r\nSet-Cookie: a=1\r\nSet-Coo",
                                        "kie: b=2\r\nX-Folded: one\r\n two\r\n", "X-Empty:\r\n\r\nbo", "dy"};
    CFHTTPMessageRef m = CFHTTPMessageCreateEmpty(NULL, false);
    printf("empty: request %d complete %d status %ld version %s\n", CFHTTPMessageIsRequest(m),
           CFHTTPMessageIsHeaderComplete(m), CFHTTPMessageGetResponseStatusCode(m), text(CFHTTPMessageCopyVersion(m)));
    for (int k = 0; k < 5; ++k) {
        printf("append %d", CFHTTPMessageAppendBytes(m, (const UInt8 *)parts[k], strlen(parts[k])));
        printf(" complete %d\n", CFHTTPMessageIsHeaderComplete(m));
    }
    printf("status %ld line %s version %s body %s", CFHTTPMessageGetResponseStatusCode(m),
           text(CFHTTPMessageCopyResponseStatusLine(m)), text(CFHTTPMessageCopyVersion(m)),
           text(CFHTTPMessageCopyBody(m)));
    show_headers(m);
    m = CFHTTPMessageCreateEmpty(NULL, true);
    const char *request = "GET /path?q HTTP/1.0\r\nHost: h.example\r\nAuthorization: Basic dTpw\r\n\r\n";
    printf("request append %d complete %d", CFHTTPMessageAppendBytes(m, (const UInt8 *)request, strlen(request)),
           CFHTTPMessageIsHeaderComplete(m));
    printf(" method %s url %s version %s", text(CFHTTPMessageCopyRequestMethod(m)),
           text(CFHTTPMessageCopyRequestURL(m)), text(CFHTTPMessageCopyVersion(m)));
    show_headers(m);
    m = CFHTTPMessageCreateEmpty(NULL, false);
    printf("garbage append %d", CFHTTPMessageAppendBytes(m, (const UInt8 *)"this is not http\r\n\r\n", 20));
    printf(" complete %d status %ld\n", CFHTTPMessageIsHeaderComplete(m), CFHTTPMessageGetResponseStatusCode(m));
}

static void authentication(void)
{
    CFURLRef url = CFURLCreateWithString(NULL, CFSTR("http://example.com/private/x.html"), NULL);
    CFHTTPMessageRef request = CFHTTPMessageCreateRequest(NULL, CFSTR("GET"), url, kCFHTTPVersion1_1);
    printf("basic %d", CFHTTPMessageAddAuthentication(request, NULL, CFSTR("user"), CFSTR("pass"),
                                                      kCFHTTPAuthenticationSchemeBasic, false));
    show_headers(request);
    static const char *const challenges[] = {"Basic realm=\"The Realm\"",
                                             "Digest realm=\"dig\", nonce=\"abc\", qop=\"auth\"", "NTLM",
                                             "Unknown realm=\"u\"", NULL};
    for (int k = 0; k < 5; ++k) {
        CFHTTPMessageRef response = CFHTTPMessageCreateResponse(NULL, k == 4 ? 200 : 401, NULL, kCFHTTPVersion1_1);
        if (challenges[k])
            CFHTTPMessageSetHeaderFieldValue(response, CFSTR("WWW-Authenticate"),
                                             CFStringCreateWithCString(NULL, challenges[k], kCFStringEncodingUTF8));
        CFHTTPAuthenticationRef a = CFHTTPAuthenticationCreateFromResponse(NULL, response);
        printf("%s: %d", challenges[k] ? challenges[k] : "none", a != NULL);
        if (!a) {
            printf("\n");
            continue;
        }
        CFStreamError error = {9, 9};
        printf(" valid %d", CFHTTPAuthenticationIsValid(a, &error));
        printf(" error %ld %ld", (long)error.domain, (long)error.error);
        printf(" method %s realm %s user %d domain %d ordered %d", text(CFHTTPAuthenticationCopyMethod(a)),
               text(CFHTTPAuthenticationCopyRealm(a)), CFHTTPAuthenticationRequiresUserNameAndPassword(a),
               CFHTTPAuthenticationRequiresAccountDomain(a), CFHTTPAuthenticationRequiresOrderedRequests(a));
        CFArrayRef domains = CFHTTPAuthenticationCopyDomains(a);
        printf(" domains %ld", domains ? CFArrayGetCount(domains) : -1);
        printf(" applies %d\n", CFHTTPAuthenticationAppliesToRequest(a, request));
        if (k == 0) {
            CFHTTPMessageRef again = CFHTTPMessageCreateRequest(NULL, CFSTR("GET"), url, kCFHTTPVersion1_1);
            printf("  apply %d", CFHTTPMessageApplyCredentials(again, a, CFSTR("me"), CFSTR("secret"), &error));
            printf(" %ld %ld", (long)error.domain, (long)error.error);
            show_headers(again);
        }
    }
}

static int server_fd, requests;
static char received[4][2048];

static void *serve(void *unused)
{
    static const char *const replies[] = {
        "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX-Reply: yes\r\n\r\nhello",
        "HTTP/1.1 201 Created\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n"};
    for (int k = 0; k < 2; ++k) {
        int fd = accept(server_fd, NULL, NULL);
        if (fd < 0)
            break;
        size_t n = 0;
        for (;;) {
            ssize_t got = read(fd, received[k] + n, sizeof(received[k]) - 1 - n);
            if (got <= 0)
                break;
            n += got;
            received[k][n] = 0;
            char *end = strstr(received[k], "\r\n\r\n");
            if (end && (k == 0 || strstr(end + 4, "streamed body")))
                break;
        }
        ++requests;
        write(fd, replies[k], strlen(replies[k]));
        close(fd);
    }
    return NULL;
}

static void fetch(CFReadStreamRef s)
{
    char body[256];
    size_t n = 0;
    printf(" open %d", CFReadStreamOpen(s));
    for (int k = 0; k < 500; ++k) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, false);
        if (CFReadStreamHasBytesAvailable(s)) {
            CFIndex got = CFReadStreamRead(s, (UInt8 *)body + n, sizeof(body) - 1 - n);
            if (got <= 0)
                break;
            n += got;
        } else if (CFReadStreamGetStatus(s) >= kCFStreamStatusAtEnd) {
            break;
        } else {
            usleep(5000);
        }
    }
    body[n] = 0;
    CFHTTPMessageRef m = (CFHTTPMessageRef)CFReadStreamCopyProperty(s, kCFStreamPropertyHTTPResponseHeader);
    printf(" status %ld body %s stream %ld complete %d", m ? CFHTTPMessageGetResponseStatusCode(m) : -1, body,
           CFReadStreamGetStatus(s), m && CFHTTPMessageIsHeaderComplete(m));
    CFNumberRef written = CFReadStreamCopyProperty(s, kCFStreamPropertyHTTPRequestBytesWrittenCount);
    long long count = -1;
    if (written)
        CFNumberGetValue(written, kCFNumberSInt64Type, &count);
    printf(" bytes written %lld", count);
    CFURLRef last = CFReadStreamCopyProperty(s, kCFStreamPropertyHTTPFinalURL);
    printf(" final url %d\n", last != NULL);
    CFReadStreamClose(s);
}

static void transfers(void)
{
    struct sockaddr_in at;
    socklen_t size = sizeof(at);
    memset(&at, 0, sizeof(at));
    at.sin_len = size;
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    bind(server_fd, (struct sockaddr *)&at, size);
    listen(server_fd, 4);
    getsockname(server_fd, (struct sockaddr *)&at, &size);
    pthread_t thread;
    pthread_create(&thread, NULL, serve, NULL);
    CFURLRef url = CFURLCreateWithString(
        NULL, CFStringCreateWithFormat(NULL, NULL, CFSTR("http://127.0.0.1:%d/first"), ntohs(at.sin_port)), NULL);
    CFHTTPMessageRef request = CFHTTPMessageCreateRequest(NULL, CFSTR("GET"), url, kCFHTTPVersion1_1);
    CFReadStreamRef s = CFReadStreamCreateForHTTPRequest(NULL, request);
    printf("persistent %d",
           CFReadStreamSetProperty(s, kCFStreamPropertyHTTPAttemptPersistentConnection, kCFBooleanFalse));
    fetch(s);
    request = CFHTTPMessageCreateRequest(NULL, CFSTR("POST"), url, kCFHTTPVersion1_1);
    CFHTTPMessageSetHeaderFieldValue(request, CFSTR("Content-Length"), CFSTR("13"));
    CFReadStreamRef body =
        CFReadStreamCreateWithBytesNoCopy(NULL, (const UInt8 *)"streamed body", 13, kCFAllocatorNull);
    s = CFReadStreamCreateForStreamedHTTPRequest(NULL, request, body);
    printf("streamed %d", s != NULL);
    fetch(s);
    close(server_fd);
    printf("requests %d first %.10s has host %d second %.11s body %d\n", requests, received[0],
           strstr(received[0], "Host: 127.0.0.1") != NULL, received[1],
           strstr(received[1], "\r\n\r\nstreamed body") != NULL);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN);
    messages();
    parsing();
    authentication();
    transfers();
    return 0;
}
