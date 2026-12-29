#ifndef S32_IOKIT_H
#define S32_IOKIT_H

#include "bridge.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDLib.h>

struct iokit_target {
    uint32_t function;
    uint32_t context;
    struct iokit_target *next;
};

struct iokit_target *iokit_target(uint32_t function, uint32_t context);
int iokit_refuses_devices(void);
uint32_t iokit_display_service(uint32_t display);
uint32_t iokit_alias(uint64_t host, uint64_t size, uint32_t want, int fixed, int prot, uint32_t *start, uint32_t *span);
void iokit_alias_release(uint32_t start, uint32_t span);
void iokit_connect_closed(uint32_t connect);
CFDataRef iokit_serialize(CFTypeRef value);
int s32_hid_command_tab(uint32_t value); /* whether a value of IOHIDManager is a Tab pressed while Command is down */

int s32_hid_fed_kind(IOHIDDeviceRef device);
int s32_hid_made_for(IOHIDDeviceRef device, uint32_t page);
void s32_hid_follow(int on);
int32_t s32_hid_state(uint32_t page, uint32_t usage, uint64_t *time);
void s32_iohid_feed(uint32_t page, uint32_t usage, int32_t value);

void bridge_iohid_register(void);
void bridge_iohid_plugin_register(void);
void bridge_forcefeedback_register(void);
void bridge_iokit_more_register(void);
void bridge_iokit_extra_register(void);
void bridge_iokit_mig_register(void);
void bridge_iohidsystem_register(void);
void bridge_iosurface_register(void);

#endif
