#include <CoreFoundation/CoreFoundation.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static const char *text(CFTypeRef value)
{
    static char ring[8][600];
    static int turn;
    char *out = ring[turn++ & 7];
    if (!value) return "(null)";
    CFStringRef s = CFGetTypeID(value) == CFStringGetTypeID() ? CFRetain(value) : CFCopyDescription(value);
    if (!CFStringGetCString(s, out, 600, kCFStringEncodingUTF8)) strcpy(out, "(too long)");
    CFRelease(s);
    return out;
}

static char events[400];
static int bytes_read, bytes_written, retains, releases;
static void *keep(void *info) { ++retains; return info; }
static void drop(void *info) { (void)info; ++releases; }

static void note(const char *who, int event)
{
    char part[20];
    snprintf(part, sizeof(part), "%s%d ", who, event);
    size_t n = strlen(events), m = strlen(part);
    if (n < m || strcmp(events + n - m, part)) strlcat(events, part, sizeof(events));
}

static void on_read(CFReadStreamRef stream, CFStreamEventType event, void *info)
{
    note("r", (int)event);
    if (event == kCFStreamEventHasBytesAvailable) {
        UInt8 buffer[512];
        CFIndex n = CFReadStreamRead(stream, buffer, sizeof(buffer));
        if (n > 0) bytes_read += (int)n;
    }
    if (event == kCFStreamEventEndEncountered || event == kCFStreamEventErrorOccurred) *(int *)info = 1;
}

static void on_write(CFWriteStreamRef stream, CFStreamEventType event, void *info)
{
    (void)info;
    note("w", (int)event);
    if (event == kCFStreamEventCanAcceptBytes && bytes_written < 1000) {
        UInt8 buffer[250];
        memset(buffer, 'x', sizeof(buffer));
        CFIndex n = CFWriteStreamWrite(stream, buffer, sizeof(buffer));
        if (n > 0) bytes_written += (int)n;
        if (bytes_written >= 1000) CFWriteStreamClose(stream);
    }
}

static int fired[3];
static CFRunLoopTimerRef timers[3];
static void on_timer(CFRunLoopTimerRef timer, void *info)
{
    int k = (int)(long)info;
    if (++fired[k] == 3 && k == 0) CFRunLoopTimerInvalidate(timer);
}

static void serve(int socket_number)
{
    int client = accept(socket_number, NULL, NULL);
    char buffer[2000];
    ssize_t total = 0, n;
    while (total < 1000 && (n = read(client, buffer, sizeof(buffer))) > 0) total += n;
    write(client, buffer, 700);
    close(client);
}
static void *server(void *socket_number) { serve((int)(long)socket_number); return NULL; }

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    char path[] = "/tmp/s32sched.XXXXXX";
    int fd = mkstemp(path);
    char block[1500];
    memset(block, 'q', sizeof(block));
    write(fd, block, sizeof(block));
    close(fd);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CFReadStreamRef in = CFReadStreamCreateWithFile(NULL, url);
    int done = 0;
    CFStreamClientContext context = {0, &done, keep, drop, NULL};
    CFOptionFlags every = kCFStreamEventOpenCompleted | kCFStreamEventHasBytesAvailable | kCFStreamEventCanAcceptBytes | kCFStreamEventErrorOccurred | kCFStreamEventEndEncountered;
    printf("client %d retains %d", CFReadStreamSetClient(in, every, on_read, &context), retains);
    CFReadStreamScheduleWithRunLoop(in, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf(" open %d", CFReadStreamOpen(in));
    printf(" status %d\n", (int)CFReadStreamGetStatus(in) == 2 || CFReadStreamGetStatus(in) == 1);
    for (int k = 0; k < 40 && !done; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    printf("file read %d events %sstatus %d\n", bytes_read, events, (int)CFReadStreamGetStatus(in));
    CFReadStreamUnscheduleFromRunLoop(in, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf("remove client %d releases %d", CFReadStreamSetClient(in, 0, NULL, NULL), releases);
    CFReadStreamClose(in);
    printf(" closed %d error %d\n", (int)CFReadStreamGetStatus(in), CFReadStreamCopyError(in) != NULL);

    CFWriteStreamRef append = CFWriteStreamCreateWithFile(NULL, url);
    printf("append %d", CFWriteStreamSetProperty(append, kCFStreamPropertyAppendToFile, kCFBooleanTrue));
    CFWriteStreamOpen(append);
    CFWriteStreamWrite(append, (const UInt8 *)"tail", 4);
    CFTypeRef offset = CFWriteStreamCopyProperty(append, kCFStreamPropertyFileCurrentOffset);
    long long where = -1;
    if (offset) CFNumberGetValue(offset, kCFNumberLongLongType, &where);
    CFWriteStreamClose(append);
    printf(" offset %lld", where);
    in = CFReadStreamCreateWithFile(NULL, url);
    CFReadStreamOpen(in);
    long long seek = 1498;
    printf(" seek %d", CFReadStreamSetProperty(in, kCFStreamPropertyFileCurrentOffset, CFNumberCreate(NULL, kCFNumberLongLongType, &seek)));
    UInt8 rest[20];
    CFIndex n = CFReadStreamRead(in, rest, sizeof(rest));
    printf(" rest %ld %.*s\n", n, (int)n, rest);
    CFReadStreamClose(in);
    unlink(path);

    in = CFReadStreamCreateWithFile(NULL, url);
    done = 0;
    events[0] = 0;
    CFReadStreamSetClient(in, every, on_read, &context);
    CFReadStreamScheduleWithRunLoop(in, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf("missing open %d", CFReadStreamOpen(in));
    for (int k = 0; k < 10 && !done; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, true);
    CFErrorRef error = CFReadStreamCopyError(in);
    CFStreamError old = CFReadStreamGetError(in);
    printf(" events %sstatus %d error %s %ld old %ld %d\n", events, (int)CFReadStreamGetStatus(in), error ? text(CFErrorGetDomain(error)) : "none",
           error ? CFErrorGetCode(error) : 0, old.domain, (int)old.error);
    if (error) printf("reason %s\n", text(CFErrorCopyFailureReason(error)));

    int listener = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_len = sizeof(address);
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(listener, (struct sockaddr *)&address, sizeof(address));
    listen(listener, 1);
    socklen_t length = sizeof(address);
    getsockname(listener, (struct sockaddr *)&address, &length);
    pthread_t thread;
    pthread_create(&thread, NULL, server, (void *)(long)listener);
    CFWriteStreamRef out = NULL;
    in = NULL;
    CFStreamCreatePairWithSocketToHost(NULL, CFSTR("127.0.0.1"), ntohs(address.sin_port), &in, &out);
    printf("pair %d %d", in != NULL, out != NULL);
    printf(" close with stream %d %d\n", CFReadStreamSetProperty(in, kCFStreamPropertyShouldCloseNativeSocket, kCFBooleanTrue),
           CFWriteStreamSetProperty(out, kCFStreamPropertyShouldCloseNativeSocket, kCFBooleanTrue));
    done = bytes_read = 0;
    events[0] = 0;
    CFReadStreamSetClient(in, every, on_read, &context);
    CFWriteStreamSetClient(out, every, on_write, &context);
    CFReadStreamScheduleWithRunLoop(in, CFRunLoopGetCurrent(), kCFRunLoopCommonModes);
    CFWriteStreamScheduleWithRunLoop(out, CFRunLoopGetCurrent(), kCFRunLoopCommonModes);
    CFReadStreamOpen(in);
    CFWriteStreamOpen(out);
    for (int k = 0; k < 100 && !done; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    printf("socket wrote %d read %d opened %d %d ended %d\n", bytes_written, bytes_read, strstr(events, "r1 ") != NULL, strstr(events, "w1 ") != NULL,
           strstr(events, "r16 ") != NULL);
    CFWriteStreamUnscheduleFromRunLoop(out, CFRunLoopGetCurrent(), kCFRunLoopCommonModes);
    printf("write error %d status %d\n", CFWriteStreamCopyError(out) != NULL, (int)CFWriteStreamGetStatus(out));
    CFReadStreamClose(in);
    pthread_join(thread, NULL);

    for (long k = 0; k < 3; ++k) {
        CFRunLoopTimerContext c = {0, (void *)k, NULL, NULL, NULL};
        timers[k] = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + (k == 1 ? 1000 : 0.01), k == 2 ? 0 : 0.01, 0, 0, on_timer, &c);
        CFRunLoopAddTimer(CFRunLoopGetCurrent(), timers[k], kCFRunLoopDefaultMode);
    }
    CFAbsoluteTime next = CFRunLoopGetNextTimerFireDate(CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf("next soon %d repeats %d %d\n", next - CFAbsoluteTimeGetCurrent() < 1, CFRunLoopTimerDoesRepeat(timers[0]), CFRunLoopTimerDoesRepeat(timers[2]));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.15, false);
    printf("fired %d %d %d valid %d %d %d\n", fired[0], fired[1], fired[2], CFRunLoopTimerIsValid(timers[0]), CFRunLoopTimerIsValid(timers[1]),
           CFRunLoopTimerIsValid(timers[2]));
    next = CFRunLoopGetNextTimerFireDate(CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf("next later %d", next - CFAbsoluteTimeGetCurrent() > 900);
    CFRunLoopTimerSetNextFireDate(timers[1], CFAbsoluteTimeGetCurrent());
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf(" moved %d", fired[1] >= 1);
    printf(" contained %d", CFRunLoopContainsTimer(CFRunLoopGetCurrent(), timers[1], kCFRunLoopDefaultMode));
    CFRunLoopRemoveTimer(CFRunLoopGetCurrent(), timers[1], kCFRunLoopDefaultMode);
    int before = fired[1];
    printf(" removed %d", !CFRunLoopContainsTimer(CFRunLoopGetCurrent(), timers[1], kCFRunLoopDefaultMode));
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.03, false);
    printf(" quiet %d valid %d", fired[1] == before, CFRunLoopTimerIsValid(timers[1]));
    next = CFRunLoopGetNextTimerFireDate(CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf(" next %g\n", next);
    return 0;
}
