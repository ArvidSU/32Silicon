// sdk: 10.6
// link: $SDK/usr/lib/libcurl.4.dylib
// Transfers with the system's libcurl from a file and from a web server that the program runs itself.
#include <curl/curl.h>
#include <curl/mprintf.h>
#include <netinet/in.h>
#include <signal.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

static int listener, port;

static void answer(int s, const char *request, const char *body)
{
    char text[4096], reply[4096];
    const char *agent = strstr(request, "X-Test: ");
    snprintf(text, sizeof(text), "%.*s|%.*s|%s", (int)strcspn(request, "\r"), request, agent ? (int)strcspn(agent, "\r") : 0,
             agent ? agent : "", body);
    int moved = !strncmp(request, "GET /moved", 10), missing = !strncmp(request, "GET /missing", 12);
    int n = snprintf(reply, sizeof(reply), "HTTP/1.1 %s\r\nContent-Type: text/test\r\n%sContent-Length: %d\r\nConnection: close\r\n\r\n%s",
                     moved ? "302 Found" : missing ? "404 Not Found" : "200 OK", moved ? "Location: /new\r\n" : "", (int)strlen(text), text);
    write(s, reply, (size_t)n);
}

static void *serve(void *context)
{
    for (;;) {
        char request[8192];
        size_t have = 0;
        int s = accept(listener, NULL, NULL);
        if (s < 0) return NULL;
        for (;;) {
            ssize_t got = read(s, request + have, sizeof(request) - 1 - have);
            if (got <= 0) break;
            have += (size_t)got;
            request[have] = 0;
            char *end = strstr(request, "\r\n\r\n"), *length = strcasestr(request, "Content-Length: ");
            if (!end) continue;
            if (strcasestr(request, "Expect: 100")) {
                write(s, "HTTP/1.1 100 Continue\r\n\r\n", 25);
                strcasestr(request, "Expect: 100")[0] = '-';
            }
            size_t body = length ? (size_t)atoi(length + 16) : 0;
            if (have < (size_t)(end + 4 - request) + body) continue;
            char part[2048] = "";
            for (char *p = end + 4; *p && strlen(part) < sizeof(part) - 2; ++p)
                if (*p != '\r') strncat(part, *p == '\n' ? "/" : (char[]){*p, 0}, 1);
            char *mark = strstr(request, "boundary=");
            if (mark) {
                char *form = strstr(part, "form-data");
                answer(s, request, form ? strtok(form, "-/") ? "a form" : "" : "no form");
                printf("form has name %d file %d type %d\n", strstr(end, "name=\"who\"") != NULL && strstr(end, "someone") != NULL,
                       strstr(end, "filename=\"b.txt\"") != NULL && strstr(end, "buffer") != NULL, strstr(end, "text/odd") != NULL);
            } else answer(s, request, part);
            break;
        }
        close(s);
    }
}

struct sink {
    char data[4096];
    size_t size;
    int calls;
};

/* A 32-bit result leaves edx to the function, so what is in it means nothing. */
static size_t __attribute__((noinline)) counted(size_t n)
{
    __asm__ volatile("movl $3, %%edx" : : : "edx");
    return n;
}

static size_t collect(void *bytes, size_t size, size_t count, void *context)
{
    struct sink *s = context;
    if (s->size + size * count < sizeof(s->data)) memcpy(s->data + s->size, bytes, size * count);
    s->size += size * count;
    ++s->calls;
    return counted(size * count);
}

static size_t refuse(void *bytes, size_t size, size_t count, void *context) { return 0; }

static size_t supply(void *bytes, size_t size, size_t count, void *context)
{
    const char **text = context;
    size_t n = strlen(*text);
    if (n > size * count) n = size * count;
    memcpy(bytes, *text, n);
    *text += n;
    return n;
}

static size_t headers(void *bytes, size_t size, size_t count, void *context)
{
    if (!strncasecmp(bytes, "Content-Type", 12)) *(int *)context += 1;
    return counted(size * count);
}

static int progress(void *context, double total, double now, double up_total, double up)
{
    double *last = context;
    if (now > *last) *last = now;
    return 0;
}

static const char *local(const char *path)
{
    static char url[256];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d%s", port, path);
    return url;
}

static void show(const char *label, CURL *curl, CURLcode err, struct sink *s)
{
    long status = -1, redirects = -1;
    char *type = NULL;
    double size = -1;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_getinfo(curl, CURLINFO_REDIRECT_COUNT, &redirects);
    curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &type);
    curl_easy_getinfo(curl, CURLINFO_SIZE_DOWNLOAD, &size);
    printf("%s: %d status %ld redirects %ld type %s size %s: %.*s\n", label, (int)err, status, redirects, type ? type : "none",
           size == (double)s->size ? "right" : "wrong", (int)s->size, s->data);
    memset(s, 0, sizeof(*s));
}

static void from_file(void)
{
    char path[64], url[96], error[CURL_ERROR_SIZE] = "";
    snprintf(path, sizeof(path), "/tmp/curl_transfers.%d", (int)getpid());
    snprintf(url, sizeof(url), "file://%s", path);
    FILE *f = fopen(path, "w");
    fputs("text in a file", f);
    fclose(f);
    CURL *curl = curl_easy_init();
    struct sink s = {"", 0, 0};
    double last = 0;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &s);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_PROGRESSFUNCTION, progress);
    curl_easy_setopt(curl, CURLOPT_PROGRESSDATA, &last);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error);
    CURLcode err = curl_easy_perform(curl);
    printf("file: %d %.*s, progress %d\n", (int)err, (int)s.size, s.data, last == 14);
    curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)8);
    s.size = 0;
    err = curl_easy_perform(curl);
    printf("from byte 8: %d %.*s\n", (int)err, (int)s.size, s.data);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, refuse);
    err = curl_easy_perform(curl);
    printf("refused: %d message %d %s\n", (int)err, error[0] != 0, curl_easy_strerror(err) ? "named" : "no name");
    char *back = "x";
    curl_easy_setopt(curl, CURLOPT_PRIVATE, path);
    curl_easy_getinfo(curl, CURLINFO_PRIVATE, &back);
    printf("private %d\n", back == path);
    curl_easy_reset(curl);
    FILE *copy = tmpfile();
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, copy);
    err = curl_easy_perform(curl);
    char text[32] = "";
    rewind(copy);
    fgets(text, sizeof(text), copy);
    fclose(copy);
    printf("into a file: %d %s\n", (int)err, text);
    unlink(path);
    err = curl_easy_perform(curl);
    printf("gone: %d\n", err == CURLE_FILE_COULDNT_READ_FILE);
    curl_easy_cleanup(curl);
}

static void from_server(void)
{
    struct sink s = {"", 0, 0};
    int types = 0;
    CURL *curl = curl_easy_init();
    struct curl_slist *list = curl_slist_append(NULL, "X-Test: one");
    list = curl_slist_append(list, "X-Other: two");
    printf("list %s, %s, end %d\n", list->data, list->next->data, list->next->next == NULL);
    curl_easy_setopt(curl, CURLOPT_URL, local("/plain"));
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, list);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &s);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, headers);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &types);
    show("get", curl, curl_easy_perform(curl), &s);
    printf("content type seen %d\n", types);
    curl_easy_setopt(curl, CURLOPT_URL, local("/moved"));
    show("not followed", curl, curl_easy_perform(curl), &s);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    show("followed", curl, curl_easy_perform(curl), &s);
    curl_easy_setopt(curl, CURLOPT_URL, local("/missing"));
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    show("missing", curl, curl_easy_perform(curl), &s);
    curl_easy_setopt(curl, CURLOPT_URL, local("/post"));
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, "a=1&b=2");
    show("post", curl, curl_easy_perform(curl), &s);
    const char *text = "body from a callback";
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, NULL);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)strlen(text));
    curl_easy_setopt(curl, CURLOPT_READFUNCTION, supply);
    curl_easy_setopt(curl, CURLOPT_READDATA, &text);
    show("supplied", curl, curl_easy_perform(curl), &s);
    struct curl_httppost *first = NULL, *last = NULL;
    struct curl_forms parts[] = {{CURLFORM_BUFFER, "b.txt"}, {CURLFORM_BUFFERPTR, "buffer"}, {CURLFORM_BUFFERLENGTH, (char *)6}, {CURLFORM_END, NULL}};
    printf("form %d", (int)curl_formadd(&first, &last, CURLFORM_COPYNAME, "who", CURLFORM_COPYCONTENTS, "someone", CURLFORM_CONTENTTYPE, "text/odd", CURLFORM_END));
    printf(" %d", (int)curl_formadd(&first, &last, CURLFORM_COPYNAME, "file", CURLFORM_ARRAY, parts, CURLFORM_END));
    printf(" incomplete %d\n", (int)curl_formadd(&first, &last, CURLFORM_COPYNAME, "x", CURLFORM_COPYNAME, "y", CURLFORM_END) != 0);
    curl_easy_setopt(curl, CURLOPT_HTTPPOST, first);
    show("form", curl, curl_easy_perform(curl), &s);
    curl_formfree(first);
    curl_easy_cleanup(curl);
    curl_slist_free_all(list);
}

static void several(void)
{
    CURLM *multi = curl_multi_init();
    CURL *easy[3];
    struct sink sinks[3];
    memset(sinks, 0, sizeof(sinks));
    for (int k = 0; k < 3; ++k) {
        char path[16];
        snprintf(path, sizeof(path), "/part%d", k);
        easy[k] = curl_easy_init();
        curl_easy_setopt(easy[k], CURLOPT_URL, local(path));
        curl_easy_setopt(easy[k], CURLOPT_WRITEFUNCTION, collect);
        curl_easy_setopt(easy[k], CURLOPT_WRITEDATA, &sinks[k]);
        curl_multi_add_handle(multi, easy[k]);
    }
    int running = 3;
    for (int turn = 0; running && turn < 1000; ++turn) {
        while (curl_multi_perform(multi, &running) == CURLM_CALL_MULTI_PERFORM) {}
        fd_set r, w, e;
        FD_ZERO(&r);
        FD_ZERO(&w);
        FD_ZERO(&e);
        int most = -1;
        curl_multi_fdset(multi, &r, &w, &e, &most);
        struct timeval wait = {0, 10000};
        select(most + 1, &r, &w, &e, &wait);
    }
    int done = 0, known = 0, good = 0, left;
    for (CURLMsg *m; (m = curl_multi_info_read(multi, &left));) {
        ++done;
        good += m->msg == CURLMSG_DONE && m->data.result == CURLE_OK;
        for (int k = 0; k < 3; ++k) known += m->easy_handle == easy[k];
    }
    printf("several: running %d done %d known %d good %d\n", running, done, known, good);
    for (int k = 0; k < 3; ++k) {
        printf("  %.*s\n", (int)sinks[k].size, sinks[k].data);
        curl_multi_remove_handle(multi, easy[k]);
        curl_easy_cleanup(easy[k]);
    }
    printf("closed %d, bad handle %d\n", (int)curl_multi_cleanup(multi), (int)curl_multi_perform(NULL, &running));
}

static void texts(void)
{
    int length = -1;
    char *a = curl_easy_escape(NULL, "a b&c/\xc3\xa9", 0), *b = curl_easy_unescape(NULL, "a%20b%26%00z", 0, &length);
    printf("escape %s, unescape %s length %d\n", a, b, length);
    curl_free(a);
    curl_free(b);
    printf("date %ld, no date %ld\n", (long)curl_getdate("Sun, 06 Nov 1994 08:49:37 GMT", NULL), (long)curl_getdate("nonsense", NULL));
    char small[8];
    int n = curl_msnprintf(small, sizeof(small), "%s %d", "abcdefgh", 5);
    char *made = curl_maprintf("%s-%03d", "text", 7);
    printf("bounded %d %s, made %s\n", n, small, made);
    curl_free(made);
    curl_version_info_data *v = curl_version_info(CURLVERSION_NOW);
    int http = 0;
    for (const char *const *p = v->protocols; *p; ++p) http += !strcmp(*p, "http") || !strcmp(*p, "https");
    printf("version %d http %d ssl %d\n", !strncmp(curl_version(), "libcurl/", 8) && v->version_num >= 0x071000, http, (v->features & CURL_VERSION_SSL) != 0);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    printf("start %d\n", (int)curl_global_init(CURL_GLOBAL_ALL));
    from_file();
    struct sockaddr_in at;
    socklen_t size = sizeof(at);
    memset(&at, 0, sizeof(at));
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (bind(listener, (struct sockaddr *)&at, sizeof(at)) || listen(listener, 8) || getsockname(listener, (struct sockaddr *)&at, &size)) return 1;
    port = ntohs(at.sin_port);
    pthread_t thread;
    pthread_create(&thread, NULL, serve, NULL);
    from_server();
    several();
    texts();
    curl_global_cleanup();
    return 0;
}
