// sdk: 10.6
// The event system's settings: games read the mouse acceleration, turn it off, and put it back.
// Every value set here is the one already in force.
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hidsystem/IOHIDLib.h>
#include <IOKit/hidsystem/IOHIDParameter.h>
#include <IOKit/hidsystem/event_status_driver.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    NXEventHandle h = NXOpenEventStatus();
    printf("open %d\n", h != 0);
    double mouse = -7, again = -7, scroll = -7;
    printf("mouse %x", IOHIDGetAccelerationWithKey(h, CFSTR(kIOHIDMouseAccelerationType), &mouse));
    printf(" in range %d", mouse >= -1 && mouse <= 20);
    printf(" short form %x", IOHIDGetMouseAcceleration(h, &again));
    printf(" the same %d", again == mouse);
    printf(" scroll %x in range %d\n", IOHIDGetScrollAcceleration(h, &scroll), scroll >= -1 && scroll <= 20);
    double other = -7;
    printf("unknown key %x", IOHIDGetAccelerationWithKey(h, CFSTR("NoSuchKey"), &other));
    printf(" value %.1f\n", other);
    printf("set %x", IOHIDSetAccelerationWithKey(h, CFSTR(kIOHIDMouseAccelerationType), mouse));
    printf(" get %x", IOHIDGetAccelerationWithKey(h, CFSTR(kIOHIDMouseAccelerationType), &again));
    printf(" the same %d\n", again == mouse);
    printf("short set %x scroll set %x\n", IOHIDSetMouseAcceleration(h, mouse), IOHIDSetScrollAcceleration(h, scroll));

    SInt32 raw[4] = {0x55555555, 0x55555555, 0x55555555, 0x55555555};
    IOByteCount size = 99;
    printf("parameter %x", IOHIDGetParameter(h, CFSTR(kIOHIDMouseAccelerationType), sizeof(raw), raw, &size));
    printf(" size %u is the value in 16.16 %d high word %x\n", (unsigned)size, raw[0] == (SInt32)(mouse * 65536), (unsigned)raw[1]);
    raw[0] = raw[1] = 0x55555555;
    size = 99;
    printf("short buffer %x", IOHIDGetParameter(h, CFSTR(kIOHIDMouseAccelerationType), 2, raw, &size));
    printf(" size %u\n", (unsigned)size);
    size = 99;
    printf("unknown parameter %x", IOHIDGetParameter(h, CFSTR("NoSuchKey"), sizeof(raw), raw, &size));
    printf(" size %u\n", (unsigned)size);
    CFTypeRef object = NULL;
    printf("as an object %x", IOHIDCopyCFTypeParameter(h, CFSTR(kIOHIDMouseAccelerationType), &object));
    printf(" number %d\n", object && CFGetTypeID(object) == CFNumberGetTypeID());
    if (object) {
        printf("set the object %x\n", IOHIDSetCFTypeParameter(h, CFSTR(kIOHIDMouseAccelerationType), object));
        CFRelease(object);
    }
    int mode = -1;
    printf("button mode %x", IOHIDGetMouseButtonMode(h, &mode));
    printf(" in range %d\n", mode >= 0 && mode <= 3);
    bool lock = true;
    printf("caps lock %x", IOHIDGetModifierLockState(h, kIOHIDCapsLockState, &lock));
    printf(" on %d bad selector %x\n", lock, IOHIDGetModifierLockState(h, 77, &lock));

    double repeat = NXKeyRepeatInterval(h), threshold = NXKeyRepeatThreshold(h), click = NXClickTime(h);
    _NXSize_ area = {-1, -1};
    NXGetClickSpace(h, &area);
    printf("repeat %d threshold %d click %d space %.0f %.0f\n", repeat > 0 && repeat < 100, threshold > 0 && threshold < 100,
           click > 0 && click < 10, area.width, area.height);
    NXSetKeyRepeatInterval(h, repeat);
    NXSetKeyRepeatThreshold(h, threshold);
    NXSetClickTime(h, click);
    NXSetClickSpace(h, &area);
    printf("kept %d %d %d\n", NXKeyRepeatInterval(h) == repeat, NXKeyRepeatThreshold(h) == threshold, NXClickTime(h) == click);

    other = -7;
    printf("no handle: get %x", IOHIDGetAccelerationWithKey(0, CFSTR(kIOHIDMouseAccelerationType), &other));
    printf(" value %.1f set %x", other, IOHIDSetAccelerationWithKey(0, CFSTR(kIOHIDMouseAccelerationType), 1));
    size = 99;
    printf(" parameter %x", IOHIDGetParameter(0, CFSTR(kIOHIDMouseAccelerationType), sizeof(raw), raw, &size));
    printf(" lock %x repeat %.1f click %.1f\n", IOHIDGetModifierLockState(0, kIOHIDCapsLockState, &lock), NXKeyRepeatInterval(0), NXClickTime(0));
    NXCloseEventStatus(h);
    printf("closed: get %x\n", IOHIDGetAccelerationWithKey(h, CFSTR(kIOHIDMouseAccelerationType), &other));
    return 0;
}
