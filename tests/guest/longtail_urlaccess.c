// sdk: 10.6
// The URL Access Manager (SecurityHI URLAccess.h) over the host, Phase 1 of
// docs/specs/long-tail.md. Expected results come from the URL Access Manager Reference
// (2004 PDF and the 2008 reference): file:// URLs download "the data fork ... but the
// resource fork is not"; an existing destination file without kURLReplaceExistingFlag
// is kURLDestinationExistsError, and into a folder "a number is appended to the name
// before any extension" (file.txt becomes file1.txt); URLGetPropertySize "passes back -1"
// with kURLPropertyNotYetKnownError; only kURLUserName, kURLPassword and the four HTTP
// request properties can be set (kURLUnsettablePropertyError); the user agent defaults to
// "URL Access 1.0 (Macintosh; PPC)"; kURLNoAutoRedirectFlag completes "without
// attempting to redirect"; URLAbort moves through kURLAbortInitiatedEvent to
// kURLCompletedEvent; URLGetFileInfo of "jane.txt" is 'TEXT' and 'ttxt'; uploads need an
// FTP URL; and from the URLAccess.h constants and result codes. Where the reference is
// silent the specification's decisions rule (the version 2.0.3, the event order, errors
// for HTTP statuses, userCanceledErr after an abort, schemes refused at URLNewReference).
// The HTTP lines use a server this program runs on 127.0.0.1; the test runner sets
// S32_NO_NETWORK=1, and the specification's amendment keeps loopback open under it while
// refusing every other address (the last line). Nothing leaves the machine.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static char base[900];
static int port;
static volatile int stall_release;

static void make_path(char *out, const char *name) { snprintf(out, 1024, "%s/%s", base, name); }

static void write_file(const char *name, const char *text)
{
    char path[1024];
    make_path(path, name);
    FILE *f = fopen(path, "wb");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static long file_size(const char *name)
{
    char path[1024];
    make_path(path, name);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}

static OSErr spec_for(const char *name, FSSpec *spec)
{
    char path[1024];
    make_path(path, name);
    char *slash = strrchr(path, '/');
    *slash = 0;
    FSRef dir;
    OSErr err = FSPathMakeRef((const UInt8 *)path, &dir, NULL);
    if (err) return err;
    FSCatalogInfo info;
    err = FSGetCatalogInfo(&dir, kFSCatInfoNodeID | kFSCatInfoVolume, &info, NULL, NULL, NULL);
    if (err) return err;
    Str255 leaf;
    c2pstrcpy(leaf, slash + 1);
    err = FSMakeFSSpec(info.volume, (SInt32)info.nodeID, leaf, spec);
    return err == fnfErr ? noErr : err;
}

static OSErr dir_spec(const char *name, FSSpec *spec)
{
    char path[1024];
    make_path(path, name);
    FSRef dir;
    OSErr err = FSPathMakeRef((const UInt8 *)path, &dir, NULL);
    if (err) return err;
    return FSGetCatalogInfo(&dir, kFSCatInfoNone, NULL, NULL, spec, NULL);
}

static void file_url(char *out, const char *name)
{
    char path[1024];
    make_path(path, name);
    strcpy(out, "file://");
    char *o = out + strlen(out);
    for (const char *p = path; *p && o < out + 1190; ++p) {
        if (*p == ' ' || *p == '%' || *p == '#' || *p == '?') o += sprintf(o, "%%%02X", (unsigned char)*p);
        else *o++ = *p;
    }
    *o = 0;
}

static const char *fourcc(OSType t, char *out)
{
    for (int k = 0; k < 4; ++k) {
        char ch = (char)(t >> (24 - 8 * k));
        out[k] = ch >= 32 && ch < 127 ? ch : '?';
    }
    out[4] = 0;
    return out;
}

static void http_url(char *out, const char *path) { snprintf(out, 200, "http://127.0.0.1:%d%s", port, path); }

static void reply(int fd, const char *status, const char *type, const char *body, size_t length, const char *extra)
{
    char head[512];
    int n = snprintf(head, sizeof(head), "HTTP/1.0 %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\n%sConnection: close\r\n\r\n",
                     status, type, (unsigned long)length, extra ? extra : "");
    send(fd, head, (size_t)n, 0);
    if (length) send(fd, body, length, 0);
}

static const char *header_value(const char *request, const char *name, char *out, size_t size)
{
    out[0] = 0;
    const char *p = request;
    size_t n = strlen(name);
    while ((p = strchr(p, '\n'))) {
        ++p;
        if (!strncasecmp(p, name, n) && p[n] == ':') {
            p += n + 1;
            while (*p == ' ') ++p;
            size_t k = 0;
            while (p[k] && p[k] != '\r' && p[k] != '\n' && k + 1 < size) {
                out[k] = p[k];
                ++k;
            }
            out[k] = 0;
            break;
        }
    }
    return out;
}

static void *server(void *arg)
{
    int listener = (int)(long)arg;
    for (;;) {
        int fd = accept(listener, NULL, NULL);
        if (fd < 0) return NULL;
        char request[4096];
        size_t got = 0;
        while (got + 1 < sizeof(request)) {
            ssize_t r = recv(fd, request + got, sizeof(request) - 1 - got, 0);
            if (r <= 0) break;
            got += (size_t)r;
            request[got] = 0;
            char *end = strstr(request, "\r\n\r\n");
            if (end) {
                char length[32];
                header_value(request, "Content-Length", length, sizeof(length));
                if (got >= (size_t)(end + 4 - request) + (size_t)atoi(length)) break;
            }
        }
        request[got] = 0;
        char method[16] = "", path[256] = "";
        sscanf(request, "%15s %255s", method, path);
        if (!strcmp(path, "/hello.txt")) {
            reply(fd, "200 OK", "text/plain", "hello, http\n", 12, NULL);
        } else if (!strcmp(path, "/echo")) {
            char agent[256], body[1024];
            header_value(request, "User-Agent", agent, sizeof(agent));
            const char *payload = strstr(request, "\r\n\r\n");
            int n = snprintf(body, sizeof(body), "%s %s|%s\n", method, agent, payload ? payload + 4 : "");
            reply(fd, "200 OK", "text/plain", body, (size_t)n, NULL);
        } else if (!strcmp(path, "/redirect")) {
            char location[128];
            snprintf(location, sizeof(location), "Location: http://127.0.0.1:%d/hello.txt\r\n", port);
            reply(fd, "302 Found", "text/plain", "moved\n", 6, location);
        } else if (!strcmp(path, "/stall")) {
            const char *head = "HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 1000\r\n\r\n0123456789";
            send(fd, head, strlen(head), 0);
            char sink[64];
            while (!stall_release && recv(fd, sink, sizeof(sink), 0) > 0) {
            }
        } else {
            reply(fd, "404 Not Found", "text/plain", "missing\n", 8, NULL);
        }
        close(fd);
    }
}

static int start_server(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_len = sizeof(address);
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t length = sizeof(address);
    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) || listen(fd, 8) ||
        getsockname(fd, (struct sockaddr *)&address, &length)) {
        close(fd);
        return -1;
    }
    port = ntohs(address.sin_port);
    pthread_t thread;
    pthread_create(&thread, NULL, server, (void *)(long)fd);
    pthread_detach(thread);
    return 0;
}

static char events[256];
static int callback_version = -1;
static URLReference callback_ref;

static void note(URLEvent event)
{
    char item[16];
    snprintf(item, sizeof(item), "%u ", (unsigned)event);
    size_t n = strlen(events), k = strlen(item);
    if (n >= k && !strcmp(events + n - k, item)) return;
    if (n + k < sizeof(events)) strcat(events, item);
}

static OSStatus notify(void *context, URLEvent event, URLCallbackInfo *info)
{
    note(event);
    if (info) {
        callback_version = (int)info->version;
        callback_ref = info->urlRef;
    }
    return noErr;
}

static const URLEventMask mask = kURLInitiatedEventMask | kURLResourceFoundEventMask | kURLDownloadingMask |
                                 kURLDataAvailableEventMask | kURLTransactionCompleteEventMask | kURLCompletedEventMask |
                                 kURLErrorOccurredEventMask | kURLAbortInitiatedMask;

static long drain(URLReference ref, char *out, size_t size, URLState stop_at)
{
    long total = 0;
    for (int k = 0; k < 400; ++k) {
        URLIdle();
        URLState state = 0;
        if (URLGetCurrentState(ref, &state) != noErr) return -1;
        void *buffer = NULL;
        Size length = 0;
        if (URLGetBuffer(ref, &buffer, &length) == noErr && buffer && length > 0) {
            if (out && (size_t)(total + length) < size) memcpy(out + total, buffer, (size_t)length);
            total += length;
            URLReleaseBuffer(ref, buffer);
            continue;
        }
        if (state == stop_at || state == kURLCompletedState) break;
        usleep(10000);
    }
    if (out && (size_t)total < size) out[total] = 0;
    return total;
}

static void print_pstring(const char *label, URLReference ref, const char *property)
{
    unsigned char value[256];
    memset(value, 0, sizeof(value));
    OSStatus err = URLGetProperty(ref, property, value, sizeof(value));
    printf("%s %d \"%.*s\"\n", label, (int)err, err == noErr ? value[0] : 0, (const char *)value + 1);
}

static void download_handle(const char *label, const char *url, URLOpenFlags flags, char *body, size_t size)
{
    Handle h = NewHandle(0);
    OSStatus err = URLSimpleDownload(url, NULL, h, flags, NULL, NULL);
    long n = GetHandleSize(h);
    if (body) {
        size_t k = n > 0 && (size_t)n < size ? (size_t)n : 0;
        if (k) memcpy(body, *h, k);
        body[k] = 0;
    }
    printf("%s %d size %ld\n", label, (int)err, err == noErr ? n : -1);
    DisposeHandle(h);
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    snprintf(base, sizeof(base), "%surlaccess", tmp ? tmp : "/tmp/");
    char command[1100];
    snprintf(command, sizeof(command), "rm -rf '%s'; mkdir -p '%s/out'", base, base);
    system(command);
    write_file("source.txt", "hello, url access\n");
    write_file("out/taken.txt", "x");

    UInt32 version = 0;
    OSStatus err = URLGetURLAccessVersion(&version);
    printf("version %d 0x%08x\n", (int)err, (unsigned)version);
    printf("available %d\n", (int)URLAccessAvailable());

    char url[1200];
    file_url(url, "source.txt");
    URLReference ref = NULL;
    err = URLNewReference(url, &ref);
    printf("new reference %d set %d\n", (int)err, ref != NULL);
    URLReference bad = (URLReference)1;
    printf("bad url %d\n", (int)URLNewReference("no scheme here", &bad));
    printf("gopher %d ftp %d\n", (int)URLNewReference("gopher://example.invalid/", &bad),
           (int)URLNewReference("ftp://example.invalid/file", &bad));
    printf("null reference %d\n", (int)URLDisposeReference(NULL));

    char text[1300];
    memset(text, 0, sizeof(text));
    err = URLGetProperty(ref, kURLURL, text, sizeof(text));
    printf("url property %d same %d\n", (int)err, !strcmp(text, url));
    Size size = 0;
    err = URLGetPropertySize(ref, kURLURL, &size);
    printf("url property size %d %d\n", (int)err, (int)(size == (Size)strlen(url) + 1));
    printf("small buffer %d\n", (int)URLGetProperty(ref, kURLURL, text, 4));
    size = 0;
    err = URLGetPropertySize(ref, kURLResourceSize, &size);
    printf("size not known yet %d %ld\n", (int)err, (long)size);
    printf("unknown property %d\n", (int)URLGetPropertySize(ref, "S32NoSuchProperty", &size));
    printf("set user name %d\n", (int)URLSetProperty(ref, kURLUserName, "\004user", 5));
    Size fake = 3;
    printf("set resource size %d\n", (int)URLSetProperty(ref, kURLResourceSize, &fake, sizeof(fake)));
    URLState state = 99;
    err = URLGetCurrentState(ref, &state);
    printf("state before %d %u\n", (int)err, (unsigned)state);

    Handle h = NewHandle(0);
    err = URLDownload(ref, NULL, h, 0, NULL, NULL);
    printf("download to handle %d size %ld same %d\n", (int)err, (long)GetHandleSize(h),
           GetHandleSize(h) == 18 && !memcmp(*h, "hello, url access\n", 18));
    state = 99;
    URLGetCurrentState(ref, &state);
    printf("state after %u\n", (unsigned)state);
    size = 0;
    err = URLGetProperty(ref, kURLResourceSize, &size, sizeof(size));
    printf("resource size %d %ld\n", (int)err, (long)size);
    print_pstring("resource name", ref, kURLResourceName);
    print_pstring("mime type", ref, kURLMIMEType);
    printf("download again %d\n", (int)URLDownload(ref, NULL, h, 0, NULL, NULL));
    DisposeHandle(h);
    printf("dispose %d\n", (int)URLDisposeReference(ref));

    FSSpec spec;
    dir_spec("out", &spec);
    printf("into folder %d size %ld\n", (int)URLSimpleDownload(url, &spec, NULL, 0, NULL, NULL), file_size("out/source.txt"));
    dir_spec("out", &spec);
    printf("into folder again %d numbered %ld\n", (int)URLSimpleDownload(url, &spec, NULL, 0, NULL, NULL),
           file_size("out/source1.txt"));
    dir_spec("out", &spec);
    printf("into folder replacing %d no source2 %d\n",
           (int)URLSimpleDownload(url, &spec, NULL, kURLReplaceExistingFlag, NULL, NULL), file_size("out/source2.txt") < 0);
    spec_for("out/taken.txt", &spec);
    printf("existing file %d kept %ld\n", (int)URLSimpleDownload(url, &spec, NULL, 0, NULL, NULL), file_size("out/taken.txt"));
    spec_for("out/taken.txt", &spec);
    printf("existing file replaced %d size %ld\n",
           (int)URLSimpleDownload(url, &spec, NULL, kURLReplaceExistingFlag, NULL, NULL), file_size("out/taken.txt"));
    spec_for("out/renamed.txt", &spec);
    printf("new file %d size %ld\n", (int)URLSimpleDownload(url, &spec, NULL, 0, NULL, NULL), file_size("out/renamed.txt"));
    file_url(url, "absent.txt");
    spec_for("out/absent.txt", &spec);
    printf("missing source %d nothing made %d\n", (int)URLSimpleDownload(url, &spec, NULL, 0, NULL, NULL),
           file_size("out/absent.txt") < 0);

    file_url(url, "source.txt");
    ref = NULL;
    URLNewReference(url, &ref);
    void *buffer = NULL;
    Size length = 0;
    printf("buffer before open %d\n", (int)URLGetBuffer(ref, &buffer, &length));
    events[0] = 0;
    err = URLOpen(ref, NULL, 0, NewURLNotifyUPP(notify), mask, (void *)0x1234);
    char body[2048];
    long total = drain(ref, body, sizeof(body), kURLCompletedState);
    state = 99;
    URLGetCurrentState(ref, &state);
    printf("open %d read %ld same %d state %u\n", (int)err, total, !strcmp(body, "hello, url access\n"), (unsigned)state);
    printf("events %s\n", events);
    printf("callback info version %d ref %d\n", callback_version, ref && callback_ref == ref);
    printf("release a stranger %d\n", (int)URLReleaseBuffer(ref, body));
    printf("open twice %d\n", (int)URLOpen(ref, NULL, 0, NULL, 0, NULL));
    URLDisposeReference(ref);

    ref = NULL;
    URLNewReference(url, &ref);
    spec_for("out/opened.txt", &spec);
    events[0] = 0;
    err = URLOpen(ref, &spec, 0, NewURLNotifyUPP(notify), mask, NULL);
    drain(ref, NULL, 0, kURLCompletedState);
    printf("open to file %d size %ld events %s\n", (int)err, file_size("out/opened.txt"), events);
    printf("buffer of a file transfer %d\n", (int)URLGetBuffer(ref, &buffer, &length));
    URLDisposeReference(ref);

    file_url(url, "absent.txt");
    ref = NULL;
    URLNewReference(url, &ref);
    events[0] = 0;
    URLOpen(ref, NULL, 0, NewURLNotifyUPP(notify), mask, NULL);
    drain(ref, NULL, 0, kURLCompletedState);
    OSStatus failure = 0;
    err = URLGetError(ref, &failure);
    printf("failed open %d error %d events %s\n", (int)err, (int)failure, events);
    URLDisposeReference(ref);

    OSType type = 0, creator = 0;
    err = URLGetFileInfo((StringPtr) "\010jane.txt", &type, &creator);
    char t4[5], c4[5];
    printf("file info %d '%s' '%s'\n", (int)err, fourcc(type, t4), fourcc(creator, c4));
    file_url(url, "source.txt");
    spec_for("source.txt", &spec);
    printf("upload %d\n", (int)URLSimpleUpload(url, &spec, 0, NULL, NULL));
    ref = NULL;
    URLNewReference(url, &ref);
    printf("open for upload %d\n", (int)URLOpen(ref, &spec, kURLUploadFlag, NULL, 0, NULL));
    printf("upload by reference %d\n", (int)URLUpload(ref, &spec, 0, NULL, NULL));
    URLDisposeReference(ref);
    printf("idle %d\n", (int)URLIdle());

    if (start_server()) {
        printf("server failed\n");
        return 0;
    }
    char hurl[200];
    http_url(hurl, "/hello.txt");
    ref = NULL;
    URLNewReference(hurl, &ref);
    h = NewHandle(0);
    err = URLDownload(ref, NULL, h, 0, NULL, NULL);
    printf("http %d size %ld same %d\n", (int)err, (long)GetHandleSize(h),
           GetHandleSize(h) == 12 && !memcmp(*h, "hello, http\n", 12));
    DisposeHandle(h);
    size = 0;
    URLGetProperty(ref, kURLResourceSize, &size, sizeof(size));
    printf("http resource size %ld\n", (long)size);
    print_pstring("http mime type", ref, kURLMIMEType);
    print_pstring("http host", ref, kURLHost);
    char header[2048];
    memset(header, 0, sizeof(header));
    err = URLGetProperty(ref, kURLHTTPRespHeader, header, sizeof(header) - 1);
    printf("response header %d status line %d length field %d\n", (int)err, !strncmp(header, "HTTP/1.", 7),
           strstr(header, "Content-Length: 12\r\n") != NULL);
    URLDisposeReference(ref);

    http_url(hurl, "/missing");
    download_handle("http not found", hurl, 0, NULL, 0);
    http_url(hurl, "/echo");
    download_handle("echo", hurl, 0, body, sizeof(body));
    printf("echo body %s", body);
    ref = NULL;
    URLNewReference(hurl, &ref);
    URLSetProperty(ref, kURLHTTPRequestMethod, "POST", 5);
    URLSetProperty(ref, kURLHTTPRequestBody, "x=1", 3);
    URLSetProperty(ref, kURLHTTPUserAgent, "S32Test/1.0", 12);
    h = NewHandle(0);
    err = URLDownload(ref, NULL, h, 0, NULL, NULL);
    long n = GetHandleSize(h);
    printf("post %d body %.*s", (int)err, n > 0 && n < 200 ? (int)n : 0, n > 0 ? *h : "");
    if (n <= 0) printf("\n");
    DisposeHandle(h);
    URLDisposeReference(ref);

    http_url(hurl, "/redirect");
    ref = NULL;
    URLNewReference(hurl, &ref);
    h = NewHandle(0);
    err = URLDownload(ref, NULL, h, 0, NULL, NULL);
    memset(text, 0, sizeof(text));
    URLGetProperty(ref, kURLHTTPRedirectedURL, text, sizeof(text));
    http_url(url, "/hello.txt");
    printf("redirect %d size %ld final url %d\n", (int)err, (long)GetHandleSize(h), !strcmp(text, url));
    DisposeHandle(h);
    URLDisposeReference(ref);
    http_url(hurl, "/redirect");
    download_handle("no auto redirect", hurl, kURLNoAutoRedirectFlag, body, sizeof(body));

    http_url(hurl, "/stall");
    ref = NULL;
    URLNewReference(hurl, &ref);
    events[0] = 0;
    URLOpen(ref, NULL, 0, NewURLNotifyUPP(notify), mask, NULL);
    total = drain(ref, body, sizeof(body), kURLDownloadingState);
    for (int k = 0; k < 300 && total < 10; ++k) {
        usleep(10000);
        long more = drain(ref, body + total, sizeof(body) - (size_t)total, kURLDownloadingState);
        if (more < 0) break;
        total += more;
    }
    err = URLAbort(ref);
    drain(ref, NULL, 0, kURLCompletedState);
    stall_release = 1;
    state = 99;
    URLGetCurrentState(ref, &state);
    failure = 0;
    URLGetError(ref, &failure);
    printf("abort %d read %ld state %u error %d events %s\n", (int)err, total, (unsigned)state, (int)failure, events);
    URLDisposeReference(ref);

    if (getenv("S32_NO_NETWORK")) download_handle("outside loopback", "http://192.0.2.1/x", 0, NULL, 0);
    else printf("outside loopback needs S32_NO_NETWORK\n");
    return 0;
}
