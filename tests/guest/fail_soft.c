#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <Security/Security.h>
#include <stdio.h>

int main(void)
{
    SecuritySessionId session = 77;
    SessionAttributeBits bits = 77;
    OSStatus status = SessionGetInfo(callerSecuritySession, &session, &bits);
    printf("SessionGetInfo %d, outputs %s\n", (int)status, session == 77 && bits == 77 ? "untouched" : "set");
    SecCodeRef code = (SecCodeRef)1;
    printf("SecCodeCopySelf %d, code %s\n", (int)SecCodeCopySelf(kSecCSDefaultFlags, &code),
           code == (SecCodeRef)1 ? "untouched" : "set");
    printf("still running\n");
    return 0;
}
