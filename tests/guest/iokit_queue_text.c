// sdk: 10.6
// framework: IOKit
// framework: CoreFoundation
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFSerialize.h>
#include <IOKit/IOCFURLAccess.h>
#include <IOKit/IOCFUnserialize.h>
#include <IOKit/IODataQueueClient.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOReturn.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void there_and_back(CFTypeRef o)
{
    CFDataRef d = IOCFSerialize(o, 0);
    if (!d) {
        printf("no text\n");
        return;
    }
    printf("%d [%.*s]", (int)CFDataGetLength(d), (int)CFDataGetLength(d), CFDataGetBytePtr(d));
    CFStringRef error = NULL;
    char *text = calloc(1, CFDataGetLength(d) + 1);
    memcpy(text, CFDataGetBytePtr(d), CFDataGetLength(d));
    CFTypeRef back = IOCFUnserialize(text, NULL, 0, &error);
    printf(" back %d\n", back && CFEqual(back, o));
}

static void read_it(const char *text)
{
    CFStringRef error = NULL;
    char message[200] = "";
    CFTypeRef o = IOCFUnserialize(text, NULL, 0, &error);
    printf("%d", o ? (int)(CFGetTypeID(o) == CFDictionaryGetTypeID() ? CFDictionaryGetCount(o) : -1) : -2);
    if (error) CFStringGetCString(error, message, sizeof(message), kCFStringEncodingUTF8);
    printf(" [%s]\n", message);
}

int main(void)
{
    int small = -5;
    long long large = 0x123456789all;
    double real = 1.5;
    CFTypeRef keys[] = {CFSTR("a")}, odd = CFNumberCreate(NULL, kCFNumberDoubleType, &real);
    CFTypeRef values[] = {CFNumberCreate(NULL, kCFNumberIntType, &small), CFSTR("x<y>&\"'"), kCFBooleanTrue,
                          CFDataCreate(NULL, (const UInt8 *)"hello", 5), CFNumberCreate(NULL, kCFNumberSInt64Type, &large)};
    there_and_back(CFArrayCreate(NULL, values, 5, &kCFTypeArrayCallBacks));
    there_and_back(CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    there_and_back(CFSetCreate(NULL, values, 1, &kCFTypeSetCallBacks));
    there_and_back(CFSTR("caf\u00e9"));
    there_and_back(odd);
    CFTypeRef twice[] = {values[1], values[1]};
    there_and_back(CFArrayCreate(NULL, twice, 2, &kCFTypeArrayCallBacks));
    read_it("<dict><key>a</key></dict>");
    read_it("<dict><key>a</key><integer size=\"32\">0x10</integer><key>b</key><data format=\"hex\">0102</data><!-- c --><key>c</key><true/></dict>");
    read_it("");

    size_t room = 64;
    IODataQueueMemory *q = calloc(1, DATA_QUEUE_MEMORY_HEADER_SIZE + room + sizeof(mach_msg_header_t));
    char out[64] = "";
    uint32_t size = 0;
    q->queueSize = (uint32_t)room;
    printf("empty: %d %d %x\n", IODataQueueDataAvailable(q), IODataQueuePeek(q) != NULL, IODataQueueDequeue(q, out, &size));
    int added = 0;
    while (added < 20 && IODataQueueEnqueue(q, "twelve bytes", 12) == kIOReturnSuccess) ++added;
    printf("%d entries, then %x, head %d tail %d\n", added, IODataQueueEnqueue(q, "twelve bytes", 12), (int)q->head, (int)q->tail);
    IODataQueueEntry *e = IODataQueuePeek(q);
    printf("peek %d %d %.6s\n", e == q->queue, (int)e->size, e->data);
    size = 5;
    printf("too small %x wants %d\n", IODataQueueDequeue(q, out, &size), (int)size);
    size = sizeof(out);
    IOReturn r = IODataQueueDequeue(q, out, &size);
    printf("dequeue %x %d %s head %d\n", r, (int)size, out, (int)q->head);
    printf("round the end %x", IODataQueueEnqueue(q, "ab", 2));
    printf(" tail %d\n", (int)q->tail);
    int left = 0;
    while (IODataQueueDequeue(q, NULL, NULL) == kIOReturnSuccess && left < 20) ++left;
    printf("%d left, available %d\n", left, IODataQueueDataAvailable(q));

    mach_port_t port = IODataQueueAllocateNotificationPort();
    printf("port %d set %x\n", port != MACH_PORT_NULL, IODataQueueSetNotificationPort(q, port));
    r = IODataQueueEnqueue(q, "told", 4);
    printf("enqueue %x", r);
    size = sizeof(out);
    r = IODataQueueDequeue(q, out, &size);
    printf(" %x %.4s\n", r, out);

    char path[] = "/tmp/iokit_queue_text.XXXXXX";
    int fd = mkstemp(path);
    write(fd, "contents", 8);
    close(fd);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), 0);
    CFURLRef none = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/tmp/no/such/file", 17, 0);
    CFDataRef data = NULL;
    CFDictionaryRef properties = NULL;
    SInt32 error = 1;
    Boolean done = IOURLCreateDataAndPropertiesFromResource(NULL, url, &data, &properties, NULL, &error);
    printf("read %d %d data %d properties %d\n", done, (int)error, data ? (int)CFDataGetLength(data) : -1, properties && CFDictionaryGetCount(properties) > 3);
    data = NULL;
    done = IOURLCreateDataAndPropertiesFromResource(NULL, none, &data, NULL, NULL, &error);
    printf("nothing to read %d %d data %d\n", done, (int)error, data != NULL);
    CFNumberRef length = IOURLCreatePropertyFromResource(NULL, url, kIOURLFileLength, &error);
    int bytes = 0;
    if (length) CFNumberGetValue(length, kCFNumberIntType, &bytes);
    printf("length %d %d %d", length != NULL, bytes, (int)error);
    CFBooleanRef exists = IOURLCreatePropertyFromResource(NULL, none, kIOURLFileExists, &error);
    printf(" exists %d %d\n", exists ? CFBooleanGetValue(exists) : -1, (int)error);
    unlink(path);
    return 0;
}
