#include "bridge.h"
#include "carbon_files.h"
#include "handles.h"
#include "longtail.h"
#include "../log.h"

#include <CoreServices/CoreServices.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum {
    URL_MAGIC = 0x55524c41,
    URL_DEAD = 0x55524c44,
    URL_CHUNK = 32768,
    E_INVALID_REF = -30770,
    E_DEST_EXISTS = -30772,
    E_INVALID_URL = -30773,
    E_UNSUPPORTED = -30774,
    E_SERVER_BUSY = -30775,
    E_AUTH = -30776,
    E_NOT_KNOWN = -30777,
    E_UNKNOWN_PROPERTY = -30778,
    E_TOO_SMALL = -30779,
    E_UNSETTABLE = -30780,
    E_INVALID_CALL = -30781,
    F_REPLACE = 1 << 0,
    F_UPLOAD = 1 << 5,
    F_LISTING = 1 << 8,
    F_NO_REDIRECT = 1 << 10,
    F_KEEP_ON_ERROR = 1 << 12,
    S_NULL = 0,
    S_INITIATING = 1,
    S_FOUND = 4,
    S_DOWNLOADING = 5,
    S_DATA = 0x15,
    S_TRANSACTION = 6,
    S_ERROR = 7,
    S_ABORTING = 8,
    S_COMPLETED = 9,
    EV_PERCENT = 30,
    EV_PERIODIC = 31,
    EV_PROPERTY = 32,
};

enum { SCHEME_FILE = 1, SCHEME_HTTP, SCHEME_HTTPS };
enum { MODE_NONE, MODE_BUFFERS, MODE_FILE, MODE_HANDLE };
enum { DEST_NONE, DEST_FOLDER, DEST_FILE, DEST_NEW };

enum {
    P_URL, P_SIZE, P_MODIFIED, P_MIME, P_TYPE, P_CREATOR, P_CHARSET, P_NAME, P_HOST, P_AUTH, P_USER, P_PASSWORD,
    P_STATUS, P_SECURE, P_CERTIFICATE, P_ITEMS, P_TIMEOUT, P_METHOD, P_REQUEST_HEADER, P_BODY, P_RESPONSE_HEADER,
    P_AGENT, P_REDIRECTED, P_CIPHER, P_COUNT
};

static const char *property_names[P_COUNT] = {
    "URLString", "URLResourceSize", "URLLastModifiedTime", "URLMIMEType", "URLFileType", "URLFileCreator",
    "URLCharacterSet", "URLResourceName", "URLHost", "URLAuthType", "URLUserName", "URLPassword", "URLStatusString",
    "URLIsSecure", "URLCertificate", "URLTotalItems", "URLConnectTimeout", "URLHTTPRequestMethod",
    "URLHTTPRequestHeader", "URLHTTPRequestBody", "URLHTTPRespHeader", "URLHTTPUserAgent", "URLHTTPRedirectedURL",
    "URLSSLCipherSuite",
};

static uint32_t property_guest[P_COUNT];

struct chunk {
    struct chunk *next;
    uint32_t size;
    uint8_t bytes[];
};

struct outstanding {
    struct outstanding *next;
    uint32_t guest;
};

struct queued {
    uint32_t event;
    uint32_t property;
    uint32_t size;
};

struct url_ref {
    uint32_t magic;
    uint32_t handle;
    struct url_ref *next;
    pthread_t opener;
    char *url;
    int scheme;
    int used;
    int mode;
    uint32_t flags;
    uint32_t state;
    int32_t error;
    uint32_t notify, mask, context, info;
    struct queued *queue;
    int nqueue, cqueue;
    int running;
    int t_found, t_done;
    int32_t t_error;
    uint64_t t_bytes;
    int abort;
    int fd;
    int posted_found, posted_downloading, percent;
    double last_periodic;
    struct chunk *head, *tail;
    uint64_t waiting;
    struct outstanding *out;
    uint8_t *collected;
    size_t ncollected, ccollected;
    int dest_kind;
    int32_t dest_error;
    char dest[PATH_MAX];
    char written[PATH_MAX];
    int written_dir;
    int dest_fd;
    int size_known;
    int64_t size;
    int modified_known;
    uint32_t modified;
    char *mime, *charset, *name, *response_header, *final_url;
    char *host;
    uint8_t user[256], password[256];
    char *method, *request_header, *agent;
    uint8_t *body;
    size_t nbody;
    int body_set;
    uint32_t items;
    int items_known;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct url_ref *refs;
static __thread int delivering;

static double now_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static struct url_ref *ref_of(uint32_t handle)
{
    if (!handle || !handle_is(handle)) return NULL;
    struct url_ref *r = handle_host(handle);
    return r && r->magic == URL_MAGIC && r->handle == handle ? r : NULL;
}

static uint32_t property_name(int p)
{
    if (!property_guest[p]) property_guest[p] = gstrdup(property_names[p]);
    return property_guest[p];
}

static int property_index(const char *name)
{
    if (!name) return -1;
    if (name[0] == ';') ++name;
    for (int k = 0; k < P_COUNT; ++k)
        if (!strcmp(name, property_names[k])) return k;
    return -1;
}

static void post(struct url_ref *r, uint32_t event, uint32_t property)
{
    if (!r->notify) return;
    if (r->nqueue == r->cqueue) {
        r->cqueue = r->cqueue ? r->cqueue * 2 : 16;
        r->queue = realloc(r->queue, (size_t)r->cqueue * sizeof(*r->queue));
    }
    r->queue[r->nqueue++] = (struct queued){event, property, (uint32_t)r->t_bytes};
}

static void set_state(struct url_ref *r, uint32_t state)
{
    r->state = state;
    post(r, state, 0);
}

static void free_buffers(struct url_ref *r)
{
    for (struct chunk *k = r->head, *next; k; k = next) {
        next = k->next;
        free(k);
    }
    r->head = r->tail = NULL;
    r->waiting = 0;
    for (struct outstanding *o = r->out, *next; o; o = next) {
        next = o->next;
        gfree(o->guest);
        free(o);
    }
    r->out = NULL;
}

static void update(struct url_ref *r)
{
    if (r->state == S_COMPLETED || r->state == S_NULL) return;
    if (!r->posted_found && r->t_found) {
        r->posted_found = 1;
        set_state(r, S_FOUND);
        if (r->size_known) post(r, EV_PROPERTY, property_name(P_SIZE));
        if (r->mime) post(r, EV_PROPERTY, property_name(P_MIME));
        if (r->name) post(r, EV_PROPERTY, property_name(P_NAME));
    }
    if (r->posted_found && !r->posted_downloading && (r->t_bytes || r->t_done)) {
        r->posted_downloading = 1;
        set_state(r, S_DOWNLOADING);
    }
    if (r->posted_downloading && r->size_known && r->size > 0) {
        int percent = (int)(r->t_bytes * 100 / (uint64_t)r->size);
        if (percent > 100) percent = 100;
        while (r->percent < percent) {
            ++r->percent;
            post(r, EV_PERCENT, 0);
        }
    }
    if (!r->t_done) {
        double t = now_seconds();
        if (t - r->last_periodic >= 0.25) {
            r->last_periodic = t;
            post(r, EV_PERIODIC, 0);
        }
    }
    if (r->mode == MODE_BUFFERS && r->posted_downloading && !(r->t_done && r->t_error)) {
        if (r->waiting && r->state == S_DOWNLOADING) set_state(r, S_DATA);
        else if (!r->waiting && r->state == S_DATA) r->state = S_DOWNLOADING;
    }
    if (!r->t_done) return;
    if (r->t_error) {
        r->error = r->t_error;
        set_state(r, S_ERROR);
        set_state(r, S_ABORTING);
        set_state(r, S_COMPLETED);
        return;
    }
    if (r->mode == MODE_BUFFERS) {
        if (r->waiting || r->out) return;
        set_state(r, S_TRANSACTION);
    }
    set_state(r, S_COMPLETED);
}

static void deliver(struct url_ref *r)
{
    if (delivering || !r->notify) return;
    delivering = 1;
    while (r->magic == URL_MAGIC && r->nqueue) {
        struct queued q = r->queue[0];
        memmove(r->queue, r->queue + 1, (size_t)--r->nqueue * sizeof(*r->queue));
        if (q.event < 1 || q.event > 32 || !(r->mask & (1u << (q.event - 1)))) continue;
        uint32_t info = r->info, proc = r->notify, context = r->context;
        gw32(info, 0);
        gw32(info + 4, r->handle);
        gw32(info + 8, q.property);
        gw32(info + 12, q.size);
        gw32(info + 16, 0);
        pthread_mutex_unlock(&lock);
        const uint32_t args[3] = {context, q.event, info};
        cpu_call(proc, args, 3);
        pthread_mutex_lock(&lock);
    }
    delivering = 0;
}

static void touch(struct url_ref *r)
{
    update(r);
    deliver(r);
    if (r->magic == URL_MAGIC) update(r);
}

static int is_dead(struct url_ref *r) { return r->magic != URL_MAGIC; }


static char *cf_utf8(CFStringRef s)
{
    if (!s) return NULL;
    CFIndex n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), kCFStringEncodingUTF8) + 1;
    char *out = malloc((size_t)n);
    if (out && !CFStringGetCString(s, out, n, kCFStringEncodingUTF8)) out[0] = 0;
    return out;
}

static CFURLRef parse_url(const char *text)
{
    CFURLRef u = CFURLCreateWithBytes(NULL, (const UInt8 *)text, (CFIndex)strlen(text), kCFStringEncodingUTF8, NULL);
    if (!u) u = CFURLCreateWithBytes(NULL, (const UInt8 *)text, (CFIndex)strlen(text), kCFStringEncodingMacRoman, NULL);
    return u;
}

static int scheme_of(CFURLRef u)
{
    CFStringRef s = CFURLCopyScheme(u);
    if (!s) return -1;
    int kind = 0;
    if (CFStringCompare(s, CFSTR("file"), kCFCompareCaseInsensitive) == kCFCompareEqualTo) kind = SCHEME_FILE;
    else if (CFStringCompare(s, CFSTR("http"), kCFCompareCaseInsensitive) == kCFCompareEqualTo) kind = SCHEME_HTTP;
    else if (CFStringCompare(s, CFSTR("https"), kCFCompareCaseInsensitive) == kCFCompareEqualTo) kind = SCHEME_HTTPS;
    CFRelease(s);
    return kind;
}

char *s32_mime_for_name(const char *name)
{
    const char *dot = name ? strrchr(name, '.') : NULL;
    if (!dot || !dot[1]) return NULL;
    CFStringRef ext = CFStringCreateWithCString(NULL, dot + 1, kCFStringEncodingUTF8);
    if (!ext) return NULL;
    CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, ext, NULL);
    CFRelease(ext);
    char *out = NULL;
    if (uti) {
        CFStringRef mime = UTTypeCopyPreferredTagWithClass(uti, kUTTagClassMIMEType);
        if (mime) {
            out = cf_utf8(mime);
            CFRelease(mime);
        }
        CFRelease(uti);
    }
    return out;
}

static void file_info(const uint8_t *name, size_t length, uint32_t *type, uint32_t *creator)
{
    *type = 0x3f3f3f3f;
    *creator = 0x3f3f3f3f;
    const uint8_t *dot = NULL;
    for (size_t k = 0; k < length; ++k)
        if (name[k] == '.') dot = name + k;
    if (!dot || dot + 1 >= name + length) return;
    size_t n = (size_t)(name + length - dot - 1);
    if ((n == 3 && !strncasecmp((const char *)dot + 1, "txt", 3)) || (n == 4 && !strncasecmp((const char *)dot + 1, "text", 4))) {
        *type = 'TEXT';
        *creator = 'ttxt';
        return;
    }
    CFStringRef ext = CFStringCreateWithBytes(NULL, dot + 1, (CFIndex)n, kCFStringEncodingMacRoman, false);
    if (!ext) return;
    CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, ext, NULL);
    CFRelease(ext);
    if (!uti) return;
    CFStringRef tag = UTTypeCopyPreferredTagWithClass(uti, kUTTagClassOSType);
    if (tag) {
        uint32_t t = UTGetOSTypeFromString(tag);
        if (t) *type = t;
        CFRelease(tag);
    }
    CFRelease(uti);
}

uint32_t s32_type_for_name(const char *name)
{
    uint32_t type, creator;
    file_info((const uint8_t *)name, strlen(name), &type, &creator);
    return type == 0x3f3f3f3f ? 0 : type;
}

static void set_name_from_url(struct url_ref *r, CFURLRef u)
{
    free(r->name);
    r->name = NULL;
    CFStringRef last = u ? CFURLCopyLastPathComponent(u) : NULL;
    if (last && CFStringGetLength(last) && !CFEqual(last, CFSTR("/"))) r->name = cf_utf8(last);
    if (last) CFRelease(last);
    if (!r->name) r->name = strdup("untitled");
}

static int32_t open_destination(struct url_ref *r, int directory)
{
    char path[PATH_MAX];
    if (r->dest_kind == DEST_FOLDER) {
        char leaf[NAME_MAX + 1];
        strlcpy(leaf, r->name ? r->name : "untitled", sizeof(leaf));
        for (char *p = leaf; *p; ++p)
            if (*p == '/') *p = ':';
        s32_join(path, sizeof(path), r->dest, leaf);
        struct stat st;
        if (!(r->flags & F_REPLACE) && lstat(path, &st) == 0) {
            const char *dot = strrchr(leaf, '.');
            size_t stem = dot && dot != leaf ? (size_t)(dot - leaf) : strlen(leaf);
            for (int n = 1; n < 10000; ++n) {
                char numbered[NAME_MAX + 32];
                snprintf(numbered, sizeof(numbered), "%.*s%d%s", (int)stem, leaf, n, leaf + stem);
                s32_join(path, sizeof(path), r->dest, numbered);
                if (lstat(path, &st) != 0) break;
            }
        }
    } else {
        strlcpy(path, r->dest, sizeof(path));
        struct stat st;
        if (r->dest_kind == DEST_FILE && lstat(path, &st) == 0 && !(r->flags & F_REPLACE)) return E_DEST_EXISTS;
    }
    if (directory) {
        if (mkdir(path, 0755) != 0 && errno != EEXIST) return s32_errno_oserr(errno);
        strlcpy(r->written, path, sizeof(r->written));
        r->written_dir = 1;
        return noErr;
    }
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return s32_errno_oserr(errno);
    r->dest_fd = fd;
    strlcpy(r->written, path, sizeof(r->written));
    return noErr;
}

static int32_t found(struct url_ref *r, int directory)
{
    int32_t err = noErr;
    if (r->mode == MODE_FILE) err = open_destination(r, directory);
    if (err) return err;
    pthread_mutex_lock(&lock);
    r->t_found = 1;
    pthread_mutex_unlock(&lock);
    return noErr;
}

static int32_t sink(struct url_ref *r, const uint8_t *bytes, size_t n)
{
    if (!n) return noErr;
    if (r->mode == MODE_FILE) {
        for (size_t done = 0; done < n;) {
            ssize_t w = write(r->dest_fd, bytes + done, n - done);
            if (w < 0) {
                if (errno == EINTR) continue;
                return s32_errno_oserr(errno);
            }
            done += (size_t)w;
        }
    } else if (r->mode == MODE_HANDLE) {
        if (r->ncollected + n > r->ccollected) {
            size_t want = r->ccollected ? r->ccollected : 4096;
            while (want < r->ncollected + n) want *= 2;
            uint8_t *bigger = realloc(r->collected, want);
            if (!bigger) return memFullErr;
            r->collected = bigger;
            r->ccollected = want;
        }
        memcpy(r->collected + r->ncollected, bytes, n);
        r->ncollected += n;
    }
    pthread_mutex_lock(&lock);
    if (!is_dead(r) && !r->abort && r->mode == MODE_BUFFERS) {
        for (size_t done = 0; done < n;) {
            size_t part = n - done < URL_CHUNK ? n - done : URL_CHUNK;
            struct chunk *k = malloc(sizeof(*k) + part);
            if (!k) break;
            k->next = NULL;
            k->size = (uint32_t)part;
            memcpy(k->bytes, bytes + done, part);
            if (r->tail) r->tail->next = k;
            else r->head = k;
            r->tail = k;
            r->waiting += part;
            done += part;
        }
    }
    r->t_bytes += n;
    int stop = r->abort || is_dead(r);
    pthread_mutex_unlock(&lock);
    return stop ? userCanceledErr : noErr;
}

static int aborted(struct url_ref *r)
{
    pthread_mutex_lock(&lock);
    int stop = r->abort || is_dead(r);
    pthread_mutex_unlock(&lock);
    return stop;
}

static int name_order(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static int32_t copy_file(struct url_ref *r, const char *from, const char *to)
{
    int in = open(from, O_RDONLY);
    if (in < 0) return s32_errno_oserr(errno);
    int out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) {
        close(in);
        return s32_errno_oserr(errno);
    }
    uint8_t buffer[URL_CHUNK];
    int32_t err = noErr;
    for (;;) {
        ssize_t n = read(in, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) {
            err = ioErr;
            break;
        }
        if (n == 0) break;
        if (write(out, buffer, (size_t)n) != n) {
            err = s32_errno_oserr(errno);
            break;
        }
        pthread_mutex_lock(&lock);
        r->t_bytes += (uint64_t)n;
        pthread_mutex_unlock(&lock);
        if (aborted(r)) {
            err = userCanceledErr;
            break;
        }
    }
    close(in);
    close(out);
    return err;
}

static uint32_t count_files(const char *path)
{
    DIR *d = opendir(path);
    if (!d) return 0;
    uint32_t n = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char child[PATH_MAX];
        s32_join(child, sizeof(child), path, e->d_name);
        struct stat st;
        if (lstat(child, &st) != 0) continue;
        n += S_ISDIR(st.st_mode) ? count_files(child) : 1;
    }
    closedir(d);
    return n;
}

static int32_t copy_tree(struct url_ref *r, const char *from, const char *to)
{
    DIR *d = opendir(from);
    if (!d) return s32_errno_oserr(errno);
    int32_t err = noErr;
    struct dirent *e;
    while (!err && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char a[PATH_MAX], b[PATH_MAX];
        s32_join(a, sizeof(a), from, e->d_name);
        s32_join(b, sizeof(b), to, e->d_name);
        struct stat st;
        if (lstat(a, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (mkdir(b, 0755) != 0 && errno != EEXIST) err = s32_errno_oserr(errno);
            else err = copy_tree(r, a, b);
        } else if (S_ISREG(st.st_mode)) {
            err = copy_file(r, a, b);
        }
    }
    closedir(d);
    return err;
}

static int32_t file_transfer(struct url_ref *r, CFURLRef u)
{
    char path[PATH_MAX];
    if (!CFURLGetFileSystemRepresentation(u, true, (UInt8 *)path, sizeof(path))) return fnfErr;
    struct stat st;
    if (stat(path, &st) != 0) return s32_errno_oserr(errno);
    r->modified = s32_mac_seconds(st.st_mtime);
    r->modified_known = 1;
    if (S_ISDIR(st.st_mode)) {
        if (r->flags & F_LISTING) {
            DIR *d = opendir(path);
            if (!d) return s32_errno_oserr(errno);
            char **names = NULL;
            size_t n = 0, cap = 0, total = 0;
            struct dirent *e;
            while ((e = readdir(d))) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
                if (n == cap) {
                    cap = cap ? cap * 2 : 32;
                    names = realloc(names, cap * sizeof(*names));
                }
                names[n++] = strdup(e->d_name);
                total += strlen(e->d_name) + 1;
            }
            closedir(d);
            qsort(names, n, sizeof(*names), name_order);
            r->size = (int64_t)total;
            r->size_known = 1;
            r->items = 1;
            r->items_known = 1;
            r->mime = strdup("text/plain");
            int32_t err = found(r, 0);
            for (size_t k = 0; k < n; ++k) {
                if (!err) {
                    err = sink(r, (const uint8_t *)names[k], strlen(names[k]));
                    if (!err) err = sink(r, (const uint8_t *)"\n", 1);
                }
                free(names[k]);
            }
            free(names);
            return err;
        }
        if (r->mode != MODE_FILE) return paramErr;
        r->items = count_files(path);
        r->items_known = 1;
        int32_t err = found(r, 1);
        return err ? err : copy_tree(r, path, r->written);
    }
    int fd = open(path, O_RDONLY);
    if (fd < 0) return s32_errno_oserr(errno);
    r->size = st.st_size;
    r->size_known = 1;
    r->items = 1;
    r->items_known = 1;
    r->mime = s32_mime_for_name(r->name);
    int32_t err = found(r, 0);
    uint8_t buffer[URL_CHUNK];
    while (!err) {
        ssize_t n = read(fd, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) err = ioErr;
        if (n <= 0) break;
        err = sink(r, buffer, (size_t)n);
    }
    close(fd);
    return err;
}

struct conn {
    int fd;
    CFReadStreamRef rs;
    CFWriteStreamRef ws;
};

static void conn_close(struct url_ref *r, struct conn *k)
{
    pthread_mutex_lock(&lock);
    r->fd = -1;
    pthread_mutex_unlock(&lock);
    if (k->rs) {
        CFReadStreamClose(k->rs);
        CFRelease(k->rs);
    }
    if (k->ws) {
        CFWriteStreamClose(k->ws);
        CFRelease(k->ws);
    }
    if (k->fd >= 0) close(k->fd);
    k->fd = -1;
    k->rs = NULL;
    k->ws = NULL;
}

static int32_t conn_open(struct url_ref *r, const char *host, int port, int tls, struct conn *k)
{
    k->fd = -1;
    k->rs = NULL;
    k->ws = NULL;
    char service[16];
    snprintf(service, sizeof(service), "%d", port);
    struct addrinfo hints, *list = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, service, &hints, &list) != 0 || !list) return E_SERVER_BUSY;
    int32_t err = E_SERVER_BUSY;
    for (struct addrinfo *a = list; a && k->fd < 0; a = a->ai_next) {
        if (s32_network_disabled() && !s32_sockaddr_is_loopback(a->ai_addr, a->ai_addrlen)) continue;
        int fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0) continue;
        int on = 1;
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
        int ok = connect(fd, a->ai_addr, a->ai_addrlen) == 0;
        if (!ok && errno == EINPROGRESS) {
            for (int waited = 0; waited < 600 && !aborted(r); ++waited) {
                struct pollfd p = {fd, POLLOUT, 0};
                int n = poll(&p, 1, 100);
                if (n > 0) {
                    int e = 0;
                    socklen_t len = sizeof(e);
                    getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &len);
                    ok = e == 0;
                    break;
                }
            }
        }
        if (aborted(r)) {
            close(fd);
            err = userCanceledErr;
            break;
        }
        if (!ok) {
            close(fd);
            continue;
        }
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
        k->fd = fd;
    }
    freeaddrinfo(list);
    if (k->fd < 0) return err;
    pthread_mutex_lock(&lock);
    r->fd = k->fd;
    pthread_mutex_unlock(&lock);
    if (tls) {
        CFStreamCreatePairWithSocket(NULL, k->fd, &k->rs, &k->ws);
        if (!k->rs || !k->ws) {
            conn_close(r, k);
            return E_SERVER_BUSY;
        }
        CFReadStreamSetProperty(k->rs, kCFStreamPropertySocketSecurityLevel, kCFStreamSocketSecurityLevelNegotiatedSSL);
        CFStringRef peer = CFStringCreateWithCString(NULL, host, kCFStringEncodingUTF8);
        if (peer) {
            const void *keys[] = {kCFStreamSSLPeerName};
            const void *values[] = {peer};
            CFDictionaryRef settings = CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
                                                          &kCFTypeDictionaryValueCallBacks);
            CFReadStreamSetProperty(k->rs, kCFStreamPropertySSLSettings, settings);
            CFRelease(settings);
            CFRelease(peer);
        }
        if (!CFReadStreamOpen(k->rs) || !CFWriteStreamOpen(k->ws)) {
            conn_close(r, k);
            return E_SERVER_BUSY;
        }
    }
    return noErr;
}

static ssize_t conn_read(struct url_ref *r, struct conn *k, uint8_t *buffer, size_t size)
{
    if (k->rs) {
        CFIndex n = CFReadStreamRead(k->rs, buffer, (CFIndex)size);
        return aborted(r) ? -2 : (ssize_t)n;
    }
    for (;;) {
        if (aborted(r)) return -2;
        struct pollfd p = {k->fd, POLLIN, 0};
        int n = poll(&p, 1, 100);
        if (n < 0 && errno != EINTR) return -1;
        if (n <= 0) continue;
        ssize_t got = recv(k->fd, buffer, size, 0);
        if (got < 0 && errno == EINTR) continue;
        return got;
    }
}

static int conn_write(struct conn *k, const uint8_t *bytes, size_t n)
{
    for (size_t done = 0; done < n;) {
        ssize_t w = k->ws ? (ssize_t)CFWriteStreamWrite(k->ws, bytes + done, (CFIndex)(n - done))
                          : send(k->fd, bytes + done, n - done, 0);
        if (w < 0 && !k->ws && errno == EINTR) continue;
        if (w <= 0) return -1;
        done += (size_t)w;
    }
    return 0;
}

struct buffer {
    char *bytes;
    size_t n, cap;
};

static void put(struct buffer *b, const void *bytes, size_t n)
{
    if (b->n + n + 1 > b->cap) {
        size_t want = b->cap ? b->cap : 1024;
        while (want < b->n + n + 1) want *= 2;
        b->bytes = realloc(b->bytes, want);
        b->cap = want;
    }
    memcpy(b->bytes + b->n, bytes, n);
    b->n += n;
    b->bytes[b->n] = 0;
}

static void puts_(struct buffer *b, const char *s) { put(b, s, strlen(s)); }

static void base64(const uint8_t *in, size_t n, struct buffer *out)
{
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t k = 0; k < n; k += 3) {
        uint32_t v = (uint32_t)in[k] << 16 | (k + 1 < n ? (uint32_t)in[k + 1] << 8 : 0) | (k + 2 < n ? in[k + 2] : 0);
        char q[4] = {table[v >> 18 & 63], table[v >> 12 & 63], k + 1 < n ? table[v >> 6 & 63] : '=', k + 2 < n ? table[v & 63] : '='};
        put(out, q, 4);
    }
}

static const char *header_field(const char *headers, const char *name, size_t *length)
{
    size_t n = strlen(name);
    for (const char *p = strchr(headers, '\n'); p; p = strchr(p, '\n')) {
        ++p;
        if (!strncasecmp(p, name, n) && p[n] == ':') {
            p += n + 1;
            while (*p == ' ' || *p == '\t') ++p;
            const char *e = p;
            while (*e && *e != '\r' && *e != '\n') ++e;
            *length = (size_t)(e - p);
            return p;
        }
    }
    return NULL;
}

static char *field_copy(const char *headers, const char *name)
{
    size_t n = 0;
    const char *v = header_field(headers, name, &n);
    return v ? strndup(v, n) : NULL;
}

static int http_host_allowed(const char *host)
{
    return !s32_network_disabled() || s32_host_is_loopback(host);
}

static int proxy_for(const char *host, char *proxy, size_t size, int *port)
{
    if (s32_host_is_loopback(host)) return 0;
    CFDictionaryRef settings = CFNetworkCopySystemProxySettings();
    if (!settings) return 0;
    int enabled = 0, use = 0;
    CFNumberRef on = CFDictionaryGetValue(settings, kCFNetworkProxiesHTTPEnable);
    if (on && CFGetTypeID(on) == CFNumberGetTypeID()) CFNumberGetValue(on, kCFNumberIntType, &enabled);
    CFStringRef name = CFDictionaryGetValue(settings, kCFNetworkProxiesHTTPProxy);
    CFNumberRef number = CFDictionaryGetValue(settings, kCFNetworkProxiesHTTPPort);
    if (enabled && name && CFGetTypeID(name) == CFStringGetTypeID() && CFStringGetCString(name, proxy, (CFIndex)size, kCFStringEncodingUTF8)) {
        *port = 80;
        if (number && CFGetTypeID(number) == CFNumberGetTypeID()) CFNumberGetValue(number, kCFNumberIntType, port);
        use = proxy[0] != 0;
    }
    CFRelease(settings);
    return use;
}

static uint32_t http_date(const char *text)
{
    struct tm tm;
    memset(&tm, 0, sizeof(tm));
    if (!text || !strptime(text, "%a, %d %b %Y %H:%M:%S", &tm)) return 0;
    return s32_mac_seconds(timegm(&tm));
}

static int32_t read_body(struct url_ref *r, struct conn *k, struct buffer *pending, int chunked, int64_t length)
{
    uint8_t buffer[URL_CHUNK];
    if (!chunked) {
        int64_t left = length;
        if (pending->n) {
            size_t n = length >= 0 && (int64_t)pending->n > length ? (size_t)length : pending->n;
            int32_t err = sink(r, (const uint8_t *)pending->bytes, n);
            if (err) return err;
            if (left >= 0) left -= (int64_t)n;
        }
        while (left != 0) {
            size_t want = left > 0 && left < (int64_t)sizeof(buffer) ? (size_t)left : sizeof(buffer);
            ssize_t n = conn_read(r, k, buffer, want);
            if (n == -2) return userCanceledErr;
            if (n < 0) return E_SERVER_BUSY;
            if (n == 0) return left > 0 ? E_SERVER_BUSY : noErr;
            int32_t err = sink(r, buffer, (size_t)n);
            if (err) return err;
            if (left > 0) left -= n;
        }
        return noErr;
    }
    struct buffer in = *pending;
    pending->bytes = NULL;
    pending->n = pending->cap = 0;
    size_t at = 0;
    int32_t err = noErr;
    for (;;) {
        char *line = in.n > at ? memchr(in.bytes + at, '\n', in.n - at) : NULL;
        if (!line) {
            ssize_t n = conn_read(r, k, buffer, sizeof(buffer));
            if (n == -2) err = userCanceledErr;
            else if (n <= 0) err = E_SERVER_BUSY;
            if (err) break;
            put(&in, buffer, (size_t)n);
            continue;
        }
        unsigned long size = strtoul(in.bytes + at, NULL, 16);
        at = (size_t)(line - in.bytes) + 1;
        if (!size) break;
        while (in.n - at < size + 2) {
            ssize_t n = conn_read(r, k, buffer, sizeof(buffer));
            if (n == -2) err = userCanceledErr;
            else if (n <= 0) err = E_SERVER_BUSY;
            if (err) break;
            put(&in, buffer, (size_t)n);
        }
        if (err) break;
        err = sink(r, (const uint8_t *)in.bytes + at, size);
        if (err) break;
        at += size;
        if (in.bytes[at] == '\r') ++at;
        if (in.bytes[at] == '\n') ++at;
        memmove(in.bytes, in.bytes + at, in.n - at);
        in.n -= at;
        at = 0;
    }
    free(in.bytes);
    return err;
}

static int32_t http_transfer(struct url_ref *r, CFURLRef first)
{
    CFURLRef u = CFRetain(first);
    char *method = strdup(r->method ? r->method : "GET");
    int send_body = r->body_set;
    int authenticated = 0;
    int32_t err = noErr;
    for (int round = 0; round < 12; ++round) {
        CFStringRef host_string = CFURLCopyHostName(u);
        char *host = cf_utf8(host_string);
        if (host_string) CFRelease(host_string);
        int tls = scheme_of(u) == SCHEME_HTTPS;
        if (scheme_of(u) != SCHEME_HTTP && !tls) {
            free(host);
            err = E_UNSUPPORTED;
            break;
        }
        if (!host || !host[0] || !http_host_allowed(host)) {
            free(host);
            err = E_SERVER_BUSY;
            break;
        }
        int port = (int)CFURLGetPortNumber(u);
        if (port <= 0) port = tls ? 443 : 80;
        char *absolute = cf_utf8(CFURLGetString(u));
        const char *target = "/";
        const char *p = absolute ? strstr(absolute, "://") : NULL;
        if (p) {
            p = strpbrk(p + 3, "/?");
            if (p) target = p;
        }
        char *path = strdup(target);
        char *hash = strchr(path, '#');
        if (hash) *hash = 0;
        char proxy[256];
        int proxy_port = 0, via_proxy = !tls && proxy_for(host, proxy, sizeof(proxy), &proxy_port);
        struct conn k;
        err = via_proxy ? conn_open(r, proxy, proxy_port, 0, &k) : conn_open(r, host, port, tls, &k);
        if (err) {
            free(host);
            free(absolute);
            free(path);
            break;
        }
        struct buffer q = {0};
        puts_(&q, method);
        puts_(&q, " ");
        if (via_proxy) {
            size_t n = strcspn(absolute, "#");
            put(&q, absolute, n);
        } else {
            puts_(&q, path[0] == '?' ? "/" : "");
            puts_(&q, path);
        }
        puts_(&q, " HTTP/1.1\r\nHost: ");
        puts_(&q, host);
        if (port != (tls ? 443 : 80)) {
            char text[16];
            snprintf(text, sizeof(text), ":%d", port);
            puts_(&q, text);
        }
        puts_(&q, "\r\nUser-Agent: ");
        puts_(&q, r->agent ? r->agent : "URL Access 1.0 (Macintosh; PPC)");
        puts_(&q, "\r\n");
        if (r->request_header) {
            for (const char *line = r->request_header; *line;) {
                size_t n = strcspn(line, "\r\n");
                if (n) {
                    put(&q, line, n);
                    puts_(&q, "\r\n");
                }
                line += n;
                while (*line == '\r' || *line == '\n') ++line;
            }
        }
        if (send_body) {
            char text[48];
            snprintf(text, sizeof(text), "Content-Length: %lu\r\n", (unsigned long)r->nbody);
            puts_(&q, text);
        }
        if (authenticated) {
            struct buffer pair = {0};
            put(&pair, r->user + 1, r->user[0]);
            puts_(&pair, ":");
            put(&pair, r->password + 1, r->password[0]);
            puts_(&q, authenticated == 407 ? "Proxy-Authorization: Basic " : "Authorization: Basic ");
            base64((const uint8_t *)pair.bytes, pair.n, &q);
            puts_(&q, "\r\n");
            free(pair.bytes);
        }
        puts_(&q, "Connection: close\r\n\r\n");
        if (send_body && r->nbody) put(&q, r->body, r->nbody);
        int wrote = conn_write(&k, (const uint8_t *)q.bytes, q.n);
        free(q.bytes);
        struct buffer in = {0};
        size_t head = 0;
        if (!wrote) {
            uint8_t buffer[4096];
            while (!head && in.n < 65536) {
                ssize_t n = conn_read(r, &k, buffer, sizeof(buffer));
                if (n <= 0) {
                    err = n == -2 ? userCanceledErr : E_SERVER_BUSY;
                    break;
                }
                put(&in, buffer, (size_t)n);
                char *end = strstr(in.bytes, "\r\n\r\n");
                char *alt = strstr(in.bytes, "\n\n");
                if (end) head = (size_t)(end - in.bytes) + 4;
                else if (alt) head = (size_t)(alt - in.bytes) + 2;
            }
            if (!head && !err) err = E_SERVER_BUSY;
        } else {
            err = aborted(r) ? userCanceledErr : E_SERVER_BUSY;
        }
        free(path);
        if (err) {
            free(in.bytes);
            free(host);
            free(absolute);
            conn_close(r, &k);
            break;
        }
        char *headers = strndup(in.bytes, head);
        int status = 0;
        sscanf(headers, "HTTP/%*d.%*d %d", &status);
        char *location = field_copy(headers, "Location");
        if (status >= 300 && status < 400 && status != 304 && location && !(r->flags & F_NO_REDIRECT)) {
            CFURLRef next = CFURLCreateWithBytes(NULL, (const UInt8 *)location, (CFIndex)strlen(location), kCFStringEncodingUTF8, u);
            CFURLRef absolute_next = next ? CFURLCopyAbsoluteURL(next) : NULL;
            if (next) CFRelease(next);
            free(location);
            free(headers);
            free(in.bytes);
            free(host);
            free(absolute);
            conn_close(r, &k);
            if (!absolute_next) {
                err = E_SERVER_BUSY;
                break;
            }
            CFRelease(u);
            u = absolute_next;
            if (status == 303 || ((status == 301 || status == 302) && strcmp(method, "GET") && strcmp(method, "HEAD"))) {
                free(method);
                method = strdup("GET");
                send_body = 0;
            }
            continue;
        }
        free(location);
        if ((status == 401 || status == 407) && !authenticated && r->user[0] && r->password[0]) {
            authenticated = status;
            free(headers);
            free(in.bytes);
            free(host);
            free(absolute);
            conn_close(r, &k);
            continue;
        }
        if (status == 401 || status == 407) err = E_AUTH;
        else if (status == 404 || status == 410) err = fnfErr;
        else if (status >= 400 || status < 100) err = E_SERVER_BUSY;
        if (!err) {
            struct buffer text = {0};
            for (const char *line = headers; *line;) {
                size_t n = strcspn(line, "\r\n");
                if (!n) break;
                put(&text, line, n);
                puts_(&text, "\r\n");
                line += n;
                if (*line == '\r') ++line;
                if (*line == '\n') ++line;
            }
            puts_(&text, "\r\n");
            r->response_header = text.bytes;
            r->final_url = strdup(absolute ? absolute : "");
            set_name_from_url(r, u);
            char *type = field_copy(headers, "Content-Type");
            if (type) {
                char *semicolon = strchr(type, ';');
                const char *charset = strcasestr(type, "charset=");
                if (charset) {
                    charset += 8;
                    size_t n = strcspn(charset, "; \"");
                    if (*charset == '"') {
                        ++charset;
                        n = strcspn(charset, "\"");
                    }
                    r->charset = strndup(charset, n);
                }
                if (semicolon) *semicolon = 0;
                size_t n = strlen(type);
                while (n && (type[n - 1] == ' ' || type[n - 1] == '\t')) type[--n] = 0;
                r->mime = type;
            }
            char *encoding = field_copy(headers, "Transfer-Encoding");
            int chunked = encoding && strcasestr(encoding, "chunked");
            free(encoding);
            char *length = field_copy(headers, "Content-Length");
            int64_t size = -1;
            if (length && !chunked) {
                size = strtoll(length, NULL, 10);
                r->size = size;
                r->size_known = 1;
            }
            free(length);
            char *modified = field_copy(headers, "Last-Modified");
            uint32_t when = http_date(modified);
            free(modified);
            if (when) {
                r->modified = when;
                r->modified_known = 1;
            }
            r->items = 1;
            r->items_known = 1;
            int bodyless = !strcmp(method, "HEAD") || status == 204 || status == 304 || status < 200;
            struct buffer pending = {0};
            if (in.n > head) put(&pending, in.bytes + head, in.n - head);
            err = found(r, 0);
            if (!err && !bodyless) err = read_body(r, &k, &pending, chunked, size);
            free(pending.bytes);
        }
        free(headers);
        free(in.bytes);
        free(host);
        free(absolute);
        conn_close(r, &k);
        break;
    }
    if (u) CFRelease(u);
    free(method);
    return err;
}

static void finish(struct url_ref *r, int32_t err)
{
    if (r->dest_fd >= 0) {
        close(r->dest_fd);
        r->dest_fd = -1;
    }
    if (err && r->written[0] && !(r->flags & F_KEEP_ON_ERROR)) {
        if (r->written_dir) rmdir(r->written);
        else unlink(r->written);
    }
    pthread_mutex_lock(&lock);
    r->t_done = 1;
    r->t_error = err;
    r->running = 0;
    pthread_mutex_unlock(&lock);
}

static void run_transfer(struct url_ref *r)
{
    int32_t err = r->dest_error;
    CFURLRef u = err ? NULL : parse_url(r->url);
    if (!err && !u) err = E_INVALID_URL;
    if (!err) {
        set_name_from_url(r, u);
        err = r->scheme == SCHEME_FILE ? file_transfer(r, u) : http_transfer(r, u);
    }
    if (u) CFRelease(u);
    if (!err && aborted(r)) err = userCanceledErr;
    finish(r, err);
}

static void *transfer_thread(void *arg)
{
    run_transfer(arg);
    return NULL;
}

static int32_t prepare_destination(struct url_ref *r, uint32_t spec)
{
    char path[PATH_MAX];
    int16_t e = s32_spec_path(spec, path, sizeof(path));
    struct stat st;
    if (e == noErr && stat(path, &st) == 0) {
        r->dest_kind = S_ISDIR(st.st_mode) ? DEST_FOLDER : DEST_FILE;
    } else if (e == noErr || e == fnfErr) {
        char parent[PATH_MAX];
        s32_parent_path(path, parent, sizeof(parent));
        if (stat(parent, &st) != 0 || !S_ISDIR(st.st_mode)) return dirNFErr;
        r->dest_kind = DEST_NEW;
    } else {
        return e;
    }
    strlcpy(r->dest, path, sizeof(r->dest));
    return noErr;
}

static void begin(struct url_ref *r, int mode, uint32_t flags)
{
    r->used = 1;
    r->mode = mode;
    r->flags = flags;
    r->opener = pthread_self();
    r->running = 1;
    r->last_periodic = now_seconds();
    set_state(r, S_INITIATING);
}

static int32_t new_reference(const char *text, uint32_t *out)
{
    if (!text) return E_INVALID_URL;
    CFURLRef u = parse_url(text);
    if (!u) return E_INVALID_URL;
    int scheme = scheme_of(u);
    CFStringRef host = CFURLCopyHostName(u);
    CFRelease(u);
    if (scheme < 0) {
        if (host) CFRelease(host);
        return E_INVALID_URL;
    }
    if (!scheme) {
        if (host) CFRelease(host);
        return E_UNSUPPORTED;
    }
    struct url_ref *r = calloc(1, sizeof(*r));
    r->magic = URL_MAGIC;
    r->url = strdup(text);
    r->scheme = scheme;
    r->fd = -1;
    r->dest_fd = -1;
    r->host = scheme == SCHEME_FILE ? strdup("") : host ? cf_utf8(host) : strdup("");
    if (host) CFRelease(host);
    r->handle = handle_for_opaque(r);
    pthread_mutex_lock(&lock);
    r->next = refs;
    refs = r;
    pthread_mutex_unlock(&lock);
    *out = r->handle;
    return noErr;
}

static void stop_transfer(struct url_ref *r)
{
    r->abort = 1;
    if (r->fd >= 0) shutdown(r->fd, SHUT_RDWR);
}

static void dispose(struct url_ref *r)
{
    stop_transfer(r);
    free_buffers(r);
    r->magic = URL_DEAD;
    for (struct url_ref **p = &refs; *p; p = &(*p)->next) {
        if (*p == r) {
            *p = r->next;
            break;
        }
    }
    free(r->queue);
    r->queue = NULL;
    r->nqueue = r->cqueue = 0;
    if (r->info) gfree(r->info);
    r->info = 0;
    if (!r->running) {
        free(r->collected);
        char **strings[] = {&r->url, &r->name, &r->mime, &r->charset, &r->response_header, &r->final_url, &r->host,
                            &r->method, &r->request_header, &r->agent, (char **)&r->body};
        for (size_t k = 0; k < sizeof(strings) / sizeof(strings[0]); ++k) {
            free(*strings[k]);
            *strings[k] = NULL;
        }
        r->collected = NULL;
    }
}

static int32_t download(struct url_ref *r, uint32_t spec, uint32_t handle, uint32_t flags)
{
    if (r->used) return E_INVALID_CALL;
    if (!spec == !handle) return paramErr;
    if (flags & F_UPLOAD) return E_UNSUPPORTED;
    begin(r, spec ? MODE_FILE : MODE_HANDLE, flags);
    if (spec) r->dest_error = prepare_destination(r, spec);
    pthread_mutex_unlock(&lock);
    run_transfer(r);
    pthread_mutex_lock(&lock);
    update(r);
    r->nqueue = 0;
    int32_t err = r->error;
    if (!err && handle && r->ncollected) {
        uint32_t old = s32_handle_size(handle);
        err = s32_handle_resize(handle, old + (uint32_t)r->ncollected);
        if (!err) memcpy((uint8_t *)g2h(gr32(handle)) + old, r->collected, r->ncollected);
    }
    free(r->collected);
    r->collected = NULL;
    r->ncollected = r->ccollected = 0;
    return err;
}

#define REF(i)                                                                                                         \
    pthread_mutex_lock(&lock);                                                                                         \
    struct url_ref *r = ref_of(A(c, i));                                                                               \
    if (!r) {                                                                                                          \
        pthread_mutex_unlock(&lock);                                                                                   \
        R32(c, (uint32_t)E_INVALID_REF);                                                                               \
        return;                                                                                                        \
    }

#define DONE(value)                                                                                                    \
    do {                                                                                                               \
        int32_t done_value = (value);                                                                                  \
        pthread_mutex_unlock(&lock);                                                                                   \
        R32(c, (uint32_t)done_value);                                                                                  \
        return;                                                                                                        \
    } while (0)

BRIDGE(b_URLGetURLAccessVersion)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw32(A(c, 0), 0x02038000);
    R32(c, noErr);
}

BRIDGE(b_URLNewReference)
{
    uint32_t h = 0;
    int32_t err = A(c, 1) ? new_reference(AS(c, 0), &h) : paramErr;
    if (!err) gw32(A(c, 1), h);
    R32(c, (uint32_t)err);
}

BRIDGE(b_URLDisposeReference)
{
    REF(0);
    dispose(r);
    DONE(noErr);
}

BRIDGE(b_URLDownload)
{
    REF(0);
    DONE(download(r, A(c, 1), A(c, 2), A(c, 3)));
}

BRIDGE(b_URLSimpleDownload)
{
    uint32_t h = 0;
    int32_t err = new_reference(AS(c, 0), &h);
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    pthread_mutex_lock(&lock);
    struct url_ref *r = ref_of(h);
    err = download(r, A(c, 1), A(c, 2), A(c, 3));
    dispose(r);
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_URLSimpleUpload)
{
    uint32_t h = 0;
    int32_t err = new_reference(AS(c, 0), &h);
    if (!err) {
        pthread_mutex_lock(&lock);
        dispose(ref_of(h));
        pthread_mutex_unlock(&lock);
        err = E_UNSUPPORTED;
    }
    R32(c, (uint32_t)err);
}

BRIDGE(b_URLUpload)
{
    REF(0);
    DONE(r->used ? E_INVALID_CALL : E_UNSUPPORTED);
}

BRIDGE(b_URLOpen)
{
    REF(0);
    uint32_t spec = A(c, 1), flags = A(c, 2);
    if (r->used) DONE(E_INVALID_CALL);
    if (flags & F_UPLOAD) DONE(E_UNSUPPORTED);
    r->notify = A(c, 3);
    r->mask = A(c, 4);
    r->context = A(c, 5);
    if (r->notify && !r->info) r->info = gcalloc(1, 20);
    begin(r, spec ? MODE_FILE : MODE_BUFFERS, flags);
    if (spec) r->dest_error = prepare_destination(r, spec);
    pthread_t thread;
    if (pthread_create(&thread, NULL, transfer_thread, r) == 0) {
        pthread_detach(thread);
    } else {
        r->t_done = 1;
        r->t_error = memFullErr;
        r->running = 0;
    }
    deliver(r);
    DONE(noErr);
}

BRIDGE(b_URLAbort)
{
    REF(0);
    if (!r->used) DONE(E_INVALID_CALL);
    if (r->state == S_COMPLETED) {
        touch(r);
        DONE(noErr);
    }
    stop_transfer(r);
    free_buffers(r);
    r->error = userCanceledErr;
    set_state(r, S_ABORTING);
    set_state(r, S_COMPLETED);
    deliver(r);
    DONE(noErr);
}

BRIDGE(b_URLGetDataAvailable)
{
    REF(0);
    if (r->mode != MODE_BUFFERS) DONE(E_INVALID_CALL);
    touch(r);
    if (A(c, 1)) gw32(A(c, 1), (uint32_t)r->waiting);
    DONE(noErr);
}

BRIDGE(b_URLGetBuffer)
{
    REF(0);
    if (r->mode != MODE_BUFFERS) DONE(E_INVALID_CALL);
    if (!A(c, 1) || !A(c, 2)) DONE(paramErr);
    update(r);
    struct chunk *k = r->head;
    uint32_t block = 0, size = 0;
    if (k) {
        block = gmalloc(k->size);
        if (!block) DONE(memFullErr);
        memcpy(g2h(block), k->bytes, k->size);
        size = k->size;
        r->head = k->next;
        if (!r->head) r->tail = NULL;
        r->waiting -= k->size;
        free(k);
        struct outstanding *o = malloc(sizeof(*o));
        o->guest = block;
        o->next = r->out;
        r->out = o;
    }
    gw32(A(c, 1), block);
    gw32(A(c, 2), size);
    touch(r);
    DONE(noErr);
}

BRIDGE(b_URLReleaseBuffer)
{
    REF(0);
    if (r->mode != MODE_BUFFERS) DONE(E_INVALID_CALL);
    for (struct outstanding **p = &r->out; *p; p = &(*p)->next) {
        if ((*p)->guest == A(c, 1)) {
            struct outstanding *o = *p;
            *p = o->next;
            gfree(o->guest);
            free(o);
            touch(r);
            DONE(noErr);
        }
    }
    DONE(E_INVALID_CALL);
}

static const char *status_text(uint32_t state, int32_t error)
{
    if (state == S_COMPLETED) return error == userCanceledErr ? "Aborted" : error ? "Error" : "Completed";
    if (state == S_ERROR) return "Error";
    if (state == S_ABORTING) return "Aborted";
    if (state == S_DOWNLOADING || state == S_DATA || state == S_TRANSACTION || state == S_FOUND) return "Downloading";
    return "Initiating";
}

static int32_t property_value(struct url_ref *r, int p, uint8_t *out, uint32_t *size)
{
    const char *cstring = NULL, *pstring = NULL;
    const uint8_t *pstr = NULL;
    uint32_t number = 0;
    int kind = 0;
    switch (p) {
    case P_URL: cstring = r->url; break;
    case P_SIZE:
        if (!r->size_known || !r->t_found) return E_NOT_KNOWN;
        number = (uint32_t)(int32_t)(r->size > INT32_MAX ? INT32_MAX : r->size);
        kind = 4;
        break;
    case P_MODIFIED:
        if (!r->modified_known || !r->t_found) return E_NOT_KNOWN;
        number = r->modified;
        kind = 4;
        break;
    case P_MIME:
        if (!r->mime || !r->t_found) return E_NOT_KNOWN;
        pstring = r->mime;
        break;
    case P_TYPE:
    case P_CREATOR: {
        if (!r->name || !r->t_found) return E_NOT_KNOWN;
        uint32_t type, creator;
        file_info((const uint8_t *)r->name, strlen(r->name), &type, &creator);
        number = p == P_TYPE ? type : creator;
        kind = 4;
        break;
    }
    case P_CHARSET:
        if (!r->charset || !r->t_found) return E_NOT_KNOWN;
        pstring = r->charset;
        break;
    case P_NAME:
        if (!r->name || !r->t_found) return E_NOT_KNOWN;
        pstring = r->name;
        break;
    case P_HOST: pstring = r->host ? r->host : ""; break;
    case P_AUTH:
        number = 1;
        kind = 4;
        break;
    case P_USER: pstr = r->user; break;
    case P_PASSWORD: pstr = r->password; break;
    case P_STATUS: pstring = status_text(r->state, r->error); break;
    case P_SECURE:
        number = r->scheme == SCHEME_HTTPS;
        kind = 1;
        break;
    case P_ITEMS:
        if (!r->items_known || !r->t_found) return E_NOT_KNOWN;
        number = r->items;
        kind = 4;
        break;
    case P_METHOD: cstring = r->method ? r->method : "GET"; break;
    case P_REQUEST_HEADER:
        if (!r->request_header) return E_NOT_KNOWN;
        cstring = r->request_header;
        break;
    case P_BODY:
        if (!r->body_set) return E_NOT_KNOWN;
        if (out) memcpy(out, r->body, r->nbody);
        *size = (uint32_t)r->nbody;
        return noErr;
    case P_RESPONSE_HEADER:
        if (!r->response_header || !r->t_found) return E_NOT_KNOWN;
        cstring = r->response_header;
        break;
    case P_AGENT: cstring = r->agent ? r->agent : "URL Access 1.0 (Macintosh; PPC)"; break;
    case P_REDIRECTED:
        if (!r->final_url || !r->t_found) return E_NOT_KNOWN;
        cstring = r->final_url;
        break;
    default: return E_NOT_KNOWN;
    }
    if (cstring) {
        *size = (uint32_t)strlen(cstring) + 1;
        if (out) memcpy(out, cstring, *size);
    } else if (pstr) {
        *size = (uint32_t)pstr[0] + 1;
        if (out) memcpy(out, pstr, *size);
    } else if (pstring) {
        CFStringRef s = CFStringCreateWithCString(NULL, pstring, kCFStringEncodingUTF8);
        uint8_t bytes[256];
        CFIndex used = 0;
        if (s) {
            CFStringGetBytes(s, CFRangeMake(0, CFStringGetLength(s)), kCFStringEncodingMacRoman, '?', false, bytes + 1, 255, &used);
            CFRelease(s);
        }
        bytes[0] = (uint8_t)used;
        *size = (uint32_t)used + 1;
        if (out) memcpy(out, bytes, *size);
    } else {
        *size = (uint32_t)kind;
        if (out) {
            if (kind == 1) out[0] = (uint8_t)number;
            else memcpy(out, &number, 4);
        }
    }
    return noErr;
}

BRIDGE(b_URLGetPropertySize)
{
    REF(0);
    int p = property_index(AS(c, 1));
    if (p < 0) DONE(E_UNKNOWN_PROPERTY);
    touch(r);
    uint32_t size = 0;
    int32_t err = property_value(r, p, NULL, &size);
    if (A(c, 2)) gw32(A(c, 2), err ? 0xffffffffu : size);
    DONE(err);
}

BRIDGE(b_URLGetProperty)
{
    REF(0);
    int p = property_index(AS(c, 1));
    if (p < 0) DONE(E_UNKNOWN_PROPERTY);
    touch(r);
    uint32_t size = 0;
    int32_t err = property_value(r, p, NULL, &size);
    if (err) DONE(err);
    if ((int32_t)A(c, 3) < 0 || size > A(c, 3)) DONE(E_TOO_SMALL);
    if (!A(c, 2) && size) DONE(paramErr);
    uint8_t *bytes = malloc(size ? size : 1);
    property_value(r, p, bytes, &size);
    if (size) memcpy(AP(c, 2), bytes, size);
    free(bytes);
    DONE(noErr);
}

BRIDGE(b_URLSetProperty)
{
    REF(0);
    int p = property_index(AS(c, 1));
    if (p < 0) DONE(E_UNKNOWN_PROPERTY);
    if (p != P_USER && p != P_PASSWORD && p != P_METHOD && p != P_REQUEST_HEADER && p != P_BODY && p != P_AGENT)
        DONE(E_UNSETTABLE);
    if (r->used) DONE(E_INVALID_CALL);
    uint32_t size = A(c, 3);
    if ((int32_t)size < 0 || (size && !A(c, 2))) DONE(paramErr);
    const uint8_t *bytes = AP(c, 2);
    if (p == P_USER || p == P_PASSWORD) {
        uint8_t *slot = p == P_USER ? r->user : r->password;
        uint32_t n = size ? bytes[0] : 0;
        if (n + 1 > size) n = size ? size - 1 : 0;
        slot[0] = (uint8_t)n;
        if (n) memcpy(slot + 1, bytes + 1, n);
    } else if (p == P_BODY) {
        free(r->body);
        r->body = malloc(size ? size : 1);
        if (size) memcpy(r->body, bytes, size);
        r->nbody = size;
        r->body_set = 1;
    } else {
        char **slot = p == P_METHOD ? &r->method : p == P_AGENT ? &r->agent : &r->request_header;
        free(*slot);
        *slot = size ? strndup((const char *)bytes, size) : strdup("");
    }
    DONE(noErr);
}

BRIDGE(b_URLGetCurrentState)
{
    REF(0);
    touch(r);
    if (A(c, 1)) gw32(A(c, 1), r->state);
    DONE(A(c, 1) ? noErr : paramErr);
}

BRIDGE(b_URLGetError)
{
    REF(0);
    touch(r);
    if (A(c, 1)) gw32(A(c, 1), (uint32_t)r->error);
    DONE(A(c, 1) ? noErr : paramErr);
}

BRIDGE(b_URLIdle)
{
    pthread_t self = pthread_self();
    pthread_mutex_lock(&lock);
    uint32_t mine[256];
    int n = 0;
    for (struct url_ref *r = refs; r && n < 256; r = r->next)
        if (r->used && pthread_equal(r->opener, self)) mine[n++] = r->handle;
    for (int k = 0; k < n; ++k) {
        struct url_ref *r = ref_of(mine[k]);
        if (r) touch(r);
    }
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_URLGetFileInfo)
{
    uint8_t name[256];
    s32_pascal_from_guest(A(c, 0), name);
    uint32_t type, creator;
    file_info(name + 1, name[0], &type, &creator);
    if (A(c, 1)) gw32(A(c, 1), type);
    if (A(c, 2)) gw32(A(c, 2), creator);
    R32(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_URLGetURLAccessVersion", b_URLGetURLAccessVersion),
    BFN("_URLNewReference", b_URLNewReference),
    BFN("_URLDisposeReference", b_URLDisposeReference),
    BFN("_URLDownload", b_URLDownload),
    BFN("_URLSimpleDownload", b_URLSimpleDownload),
    BFN("_URLSimpleUpload", b_URLSimpleUpload),
    BFN("_URLUpload", b_URLUpload),
    BFN("_URLOpen", b_URLOpen),
    BFN("_URLAbort", b_URLAbort),
    BFN("_URLGetDataAvailable", b_URLGetDataAvailable),
    BFN("_URLGetBuffer", b_URLGetBuffer),
    BFN("_URLReleaseBuffer", b_URLReleaseBuffer),
    BFN("_URLGetProperty", b_URLGetProperty),
    BFN("_URLGetPropertySize", b_URLGetPropertySize),
    BFN("_URLSetProperty", b_URLSetProperty),
    BFN("_URLGetCurrentState", b_URLGetCurrentState),
    BFN("_URLGetError", b_URLGetError),
    BFN("_URLIdle", b_URLIdle),
    BFN("_URLGetFileInfo", b_URLGetFileInfo),
    BFN("_NewURLNotifyUPP", bridge_upp_new),
    BFN("_NewURLSystemEventUPP", bridge_upp_new),
    BFN("_DisposeURLNotifyUPP", bridge_upp_dispose),
    BFN("_DisposeURLSystemEventUPP", bridge_upp_dispose),
    BFN("_InvokeURLNotifyUPP", bridge_upp_invoke3),
    BFN("_InvokeURLSystemEventUPP", bridge_upp_invoke2),
};

void url_access_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
