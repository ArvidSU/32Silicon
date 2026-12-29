// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

/* Qt makes its icons this way: an empty handle becomes a family with the first element put into it. */

static Handle filled(Size size, int value)
{
    Handle h = NewHandle(size);
    memset(*h, value, size);
    return h;
}

static void put(const char *what, IconFamilyHandle family, OSType type, Handle data)
{
    OSErr err = SetIconFamilyData(family, type, data);
    printf("%s: %d, a family %d, of its handle's size %d\n", what, err, CFSwapInt32BigToHost((*family)->resourceType) == 'icns', (Size)CFSwapInt32BigToHost((*family)->resourceSize) == GetHandleSize((Handle)family));
}

static void held(const char *what, IconFamilyHandle family, OSType type)
{
    Handle data = NewHandle(0);
    OSErr err = GetIconFamilyData(family, type, data);
    printf("%s: %d, %d bytes, last %02x\n", what, err, (int)GetHandleSize(data), err ? 0 : ((unsigned char *)*data)[GetHandleSize(data) - 1]);
    DisposeHandle(data);
}

int main(void)
{
    Handle colours = filled(128 * 128 * 4, 0x40), mask = filled(128 * 128, 0xff);
    IconFamilyHandle family = (IconFamilyHandle)NewHandle(0);
    held("nothing yet", family, kThumbnail8BitMask);
    put("colours", family, kThumbnail32BitData, colours);
    put("mask", family, kThumbnail8BitMask, mask);
    held("mask again", family, kThumbnail8BitMask);

    IconRef icon = NULL;
    OSStatus err = RegisterIconRefFromIconFamily('S32t', 'one ', family, &icon);
    printf("registered: %d %d\n", (int)err, icon != NULL);
    UnregisterIconRef('S32t', 'one ');

    IconFamilyHandle zeros = (IconFamilyHandle)NewHandleClear(8);
    put("eight zeros", zeros, kThumbnail8BitMask, mask);
    zeros = (IconFamilyHandle)NewHandleClear(16);
    put("sixteen zeros", zeros, kThumbnail8BitMask, mask);
    put("other bytes", (IconFamilyHandle)filled(16, 0x61), kThumbnail8BitMask, mask);

    family = (IconFamilyHandle)NewHandle(0);
    SetIconFamilyData(family, 'zzzz', mask);
    printf("nothing put in: %d bytes\n", (int)GetHandleSize((Handle)family));
    return 0;
}
