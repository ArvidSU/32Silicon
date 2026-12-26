// sdk: 10.6
// Constants that are data of the libraries: their versions, and the two places of a shared file list.
#include <Carbon/Carbon.h>
#include <dlfcn.h>
#include <stdio.h>

int main(void)
{
    printf("toolbox at least 10.5's %d, before 10.8 %d, whole %d\n", kHIToolboxVersionNumber >= kHIToolboxVersionNumber10_5,
           kHIToolboxVersionNumber < 600, kHIToolboxVersionNumber == (int)kHIToolboxVersionNumber);
    printf("toolbox %.2f\n", kHIToolboxVersionNumber);
    printf("before the first %p, last %p\n", (void *)kLSSharedFileListItemBeforeFirst, (void *)kLSSharedFileListItemLast);
    return 0;
}
