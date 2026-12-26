// sdk: 10.6
// AEMach.h and the remote process resolver of AppleEvents.h on messages and URLs that need
// no other process: a message that is not an Apple event, and a resolver that is never
// scheduled. Expected output is the host's Apple Event Manager running this program
// natively (clang -arch arm64). See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    mach_msg_header_t m;
    memset(&m, 0, sizeof(m));
    m.msgh_size = sizeof(m);
    m.msgh_id = 1234;
    AppleEvent e = {typeNull, NULL}, r = {typeNull, NULL};
    printf("decode %d %d %d\n", (int)AEDecodeMessage(&m, &e, &r), e.descriptorType == typeNull,
           r.descriptorType == typeNull);
    printf("process %d\n", (int)AEProcessMessage(&m));
    CFURLRef u = CFURLCreateWithString(NULL, CFSTR("eppc://127.0.0.1/"), NULL);
    AERemoteProcessResolverRef res = AECreateRemoteProcessResolver(NULL, u);
    printf("resolver %d\n", res != NULL);
    CFStreamError se = {9, 9};
    CFArrayRef a = AERemoteProcessResolverGetProcesses(res, &se);
    printf("processes %d domain %ld error %d\n", a != NULL, (long)se.domain, (int)se.error);
    AEDisposeRemoteProcessResolver(res);
    CFRelease(u);
    return 0;
}
