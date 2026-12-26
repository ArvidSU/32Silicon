// sdk: 10.6
// S32_GPU_VENDOR=none takes the display's IOKit service away.
#include <ApplicationServices/ApplicationServices.h>
#include <IOKit/IOKitLib.h>
#include <stdio.h>

int main(void)
{
    io_service_t display = CGDisplayIOServicePort(CGMainDisplayID());
    printf("display service: %d\n", display != 0);
    CFTypeRef memory = IORegistryEntryCreateCFProperty(display, CFSTR("IOFBMemorySize"), kCFAllocatorDefault, 0);
    printf("video memory found: %d\n", memory != NULL);
    return 0;
}
