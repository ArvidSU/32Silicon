// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOKitServer.h>
#include <IOKit/IOMessage.h>
#include <IOKit/OSMessageNotification.h>
#include <IOKit/pwr_mgt/IOPM.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __i386__
uint32_t s32_iokit_test_callout(int kind, void *function, void *context, uint32_t a, uint32_t b, uint32_t c);
#endif

static struct {
    int calls;
    void *refcon;
    IOReturn result;
    uint32_t words[4];
    uint32_t count;
} seen;

static void async_done(void *refcon, IOReturn result, void **args, UInt32 count)
{
    seen.calls++;
    seen.refcon = refcon;
    seen.result = result;
    seen.count = count;
    for (UInt32 k = 0; k < count && k < 4; ++k) seen.words[k] = (uint32_t)(uintptr_t)args[k];
}

static void interest(void *refcon, io_service_t service, natural_t type, void *argument)
{
    seen.calls++;
    seen.refcon = refcon;
    seen.words[0] = service;
    seen.words[1] = type;
    seen.words[2] = (uint32_t)(uintptr_t)argument;
}

static void mounted(DADiskRef disk, DADissenterRef dissenter, void *context)
{
    seen.calls++;
    seen.refcon = context;
    seen.words[0] = disk != NULL;
    seen.words[1] = dissenter ? (uint32_t)DADissenterGetStatus(dissenter) : 0;
}

int main(void)
{
    printf("master port default %u\n", (unsigned)kIOMasterPortDefault);
    io_service_t resources = IOServiceGetMatchingService(kIOMasterPortDefault, IOServiceMatching("IOResources"));
    printf("resources %d\n", resources != 0);

    io_connect_t conn = 99;
    printf("open null %08x conn %u\n", IOServiceOpen(MACH_PORT_NULL, mach_task_self(), 0, &conn), conn);
#ifdef __i386__
    printf("open headless %08x conn %u\n", IOServiceOpen(resources, mach_task_self(), 0, &conn), conn);
    printf("probe headless %08x\n", IOServiceRequestProbe(resources, 0));
#endif
    printf("probe null %08x\n", IOServiceRequestProbe(MACH_PORT_NULL, 0));

    uint64_t in[2] = {1, 2}, out[2] = {0, 0};
    uint32_t out_count = 2;
    size_t size = 8;
    char buffer[8];
    printf("scalar %08x\n", IOConnectCallScalarMethod(MACH_PORT_NULL, 0, in, 2, out, &out_count));
    printf("struct %08x size %u\n", IOConnectCallStructMethod(MACH_PORT_NULL, 0, buffer, 4, buffer, &size), (unsigned)size);
    size = 8;
    out_count = 2;
    printf("method %08x size %u count %u\n",
           IOConnectCallMethod(MACH_PORT_NULL, 0, in, 2, buffer, 4, out, &out_count, buffer, &size), (unsigned)size,
           out_count);
    uint64_t reference[kOSAsyncRef64Count];
    memset(reference, 0, sizeof(reference));
    reference[kIOAsyncCalloutFuncIndex] = (uint64_t)(uintptr_t)async_done;
    reference[kIOAsyncCalloutRefconIndex] = 0x1234;
    out_count = 2;
    printf("async scalar %08x\n",
           IOConnectCallAsyncScalarMethod(MACH_PORT_NULL, 0, MACH_PORT_NULL, reference, kOSAsyncRef64Count, in, 2, out, &out_count));
    size = 8;
    printf("async struct %08x\n", IOConnectCallAsyncStructMethod(MACH_PORT_NULL, 0, MACH_PORT_NULL, reference,
                                                                 kOSAsyncRef64Count, buffer, 4, buffer, &size));
    size = 8;
    out_count = 2;
    printf("async method %08x reference kept %d\n",
           IOConnectCallAsyncMethod(MACH_PORT_NULL, 0, MACH_PORT_NULL, reference, kOSAsyncRef64Count, in, 2, buffer, 4, out,
                                    &out_count, buffer, &size),
           reference[kIOAsyncCalloutFuncIndex] == (uint64_t)(uintptr_t)async_done);
    printf("addref %08x release %08x addclient %08x\n", IOConnectAddRef(MACH_PORT_NULL), IOConnectRelease(MACH_PORT_NULL),
           IOConnectAddClient(MACH_PORT_NULL, MACH_PORT_NULL));
    io_service_t service = 77;
    printf("getservice %08x service %u\n", IOConnectGetService(MACH_PORT_NULL, &service), service);
    printf("setprop %08x setprops %08x\n", IOConnectSetCFProperty(MACH_PORT_NULL, CFSTR("a"), CFSTR("b")),
           IOConnectSetCFProperties(MACH_PORT_NULL, CFSTR("b")));
    printf("notification port %08x\n", IOConnectSetNotificationPort(MACH_PORT_NULL, 0, MACH_PORT_NULL, 0x5678));
    mach_vm_address_t address64 = 0x1234;
    mach_vm_size_t size64 = 5;
    printf("map64 %08x address %llx size %llu\n",
           IOConnectMapMemory64(MACH_PORT_NULL, 0, mach_task_self(), &address64, &size64, kIOMapAnywhere),
           (unsigned long long)address64, (unsigned long long)size64);
    printf("unmap64 %08x\n", IOConnectUnmapMemory64(MACH_PORT_NULL, 0, mach_task_self(), 0x1000));
#ifdef __i386__
    vm_address_t address = 0x1234;
    vm_size_t length = 5;
    printf("map %08x address %lx size %lu\n", IOConnectMapMemory(MACH_PORT_NULL, 0, mach_task_self(), &address, &length, kIOMapAnywhere),
           (unsigned long)address, (unsigned long)length);
    printf("unmap %08x\n", IOConnectUnmapMemory(MACH_PORT_NULL, 0, mach_task_self(), 0x1000));
#endif
    printf("trap0 %08x trap1 %08x trap3 %08x trap6 %08x\n", IOConnectTrap0(MACH_PORT_NULL, 0), IOConnectTrap1(MACH_PORT_NULL, 0, 1),
           IOConnectTrap3(MACH_PORT_NULL, 0, 1, 2, 3), IOConnectTrap6(MACH_PORT_NULL, 0, 1, 2, 3, 4, 5, 6));

    unsigned long aggressiveness = 7;
    printf("aggressiveness %08x value %lu\n", IOPMGetAggressiveness(MACH_PORT_NULL, kPMMinutesToSleep, &aggressiveness),
           aggressiveness);
    char *catalogue = NULL;
    uint32_t catalogue_size = 0;
    printf("catalogue get %08x size %u\n",
           IOCatalogueGetData(kIOMasterPortDefault, kIOCatalogGetContents, &catalogue, &catalogue_size), catalogue_size);
#ifdef __i386__
    printf("find pm headless %u\n", IOPMFindPowerManagement(kIOMasterPortDefault));
    printf("not privileged %08x %08x %08x %08x\n", IOCatalogueSendData(kIOMasterPortDefault, kIOCatalogAddDrivers, "", 0),
           IOCatalogueTerminate(kIOMasterPortDefault, kIOCatalogServiceTerminate, "S32NoSuchClass"),
           IOCatalogueReset(kIOMasterPortDefault, kIOCatalogResetDefault),
           IOCatalogueModuleLoaded(kIOMasterPortDefault, "S32NoSuchModule"));
    CFDateRef now = CFDateCreate(NULL, CFAbsoluteTimeGetCurrent() + 3600);
    printf("power not privileged %08x %08x %08x %08x\n", IOPMSetAggressiveness(MACH_PORT_NULL, kPMMinutesToSleep, 5),
           IOPMSleepSystem(MACH_PORT_NULL), IOPMSchedulePowerEvent(now, CFSTR("s32"), CFSTR(kIOPMAutoWake)),
           IOPMCancelScheduledPowerEvent(now, CFSTR("s32"), CFSTR(kIOPMAutoWake)));
    CFRelease(now);
    printf("registry set %08x %08x\n", IORegistryEntrySetCFProperty(resources, CFSTR("S32Key"), CFSTR("v")),
           IORegistryEntrySetCFProperties(resources, CFSTR("v")));
    uint32_t number = 77;
    printf("compatibility %08x number %u\n", IOCompatibiltyNumber(MACH_PORT_NULL, &number), number);
#endif

    IONotificationPortRef port = IONotificationPortCreate(kIOMasterPortDefault);
    io_object_t note = MACH_PORT_NULL;
    printf("interest %08x note %d\n",
           IOServiceAddInterestNotification(port, resources, kIOGeneralInterest, interest, (void *)0x4321, &note), note != 0);
    if (note) IOObjectRelease(note);
    io_iterator_t iterator = MACH_PORT_NULL;
    kern_return_t r = IOServiceAddNotification(kIOMasterPortDefault, kIOFirstMatchNotification, IOServiceMatching("S32NoSuchClass"),
                                               IONotificationPortGetMachPort(port), 0x5678, &iterator);
    printf("add notification %08x iterator %d next %u\n", r, iterator != 0, iterator ? IOIteratorNext(iterator) : 99);
#ifdef __i386__
    printf("dispose %08x\n", IORegistryDisposeEnumerator(iterator));
#else
    if (iterator) IOObjectRelease(iterator);
    printf("dispose 00000000\n");
#endif
    struct {
        mach_msg_header_t header;
        char pad[64];
    } message;
    memset(&message, 0, sizeof(message));
    message.header.msgh_id = 12345;
    message.header.msgh_size = sizeof(message);
    IODispatchCalloutFromMessage(NULL, &message.header, port);
    printf("dispatch unknown ok\n");
    uint32_t type = 9;
    uintptr_t ref = 9;
    void *content = (void *)9;
    vm_size_t content_size = 9;
    printf("notification from message %08x type %u reference %lu content %p size %lu\n",
           OSGetNotificationFromMessage(&message.header, 0, &type, &ref, &content, &content_size), type, (unsigned long)ref,
           content, (unsigned long)content_size);
    IONotificationPortDestroy(port);

#ifdef __i386__
    uint64_t guest_reference[kOSAsyncRef64Count];
    memset(guest_reference, 0, sizeof(guest_reference));
    guest_reference[kIOAsyncCalloutFuncIndex] = (uint64_t)(uintptr_t)async_done;
    guest_reference[kIOAsyncCalloutRefconIndex] = 0xbeef;
    uint32_t rewritten = s32_iokit_test_callout(0, NULL, NULL, (uint32_t)(uintptr_t)guest_reference, kOSAsyncRef64Count, 0);
    printf("async rewritten %u calls %d refcon %p result %x count %u words %u %u %u\n", rewritten, seen.calls, seen.refcon,
           seen.result, seen.count, seen.words[0], seen.words[1], seen.words[2]);
    s32_iokit_test_callout(1, interest, (void *)0x4321, resources, kIOMessageServiceIsTerminated, 0x55);
    printf("interest calls %d refcon %p service %d type %08x argument %x\n", seen.calls, seen.refcon, seen.words[0] == resources,
           seen.words[1], seen.words[2]);
    DADissenterRef dissenter = DADissenterCreate(NULL, kDAReturnNotPermitted, CFSTR("s32"));
    s32_iokit_test_callout(2, mounted, (void *)0x6789, 0, (uint32_t)(uintptr_t)dissenter, 0);
    printf("mount calls %d context %p disk %u status %08x\n", seen.calls, seen.refcon, seen.words[0], seen.words[1]);
    CFRelease(dissenter);
#endif
    IOObjectRelease(resources);
    return 0;
}
