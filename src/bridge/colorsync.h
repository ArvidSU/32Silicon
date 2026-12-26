#ifndef S32_COLORSYNC_H
#define S32_COLORSYNC_H

#include "bridge.h"

#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>

#define CS4(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

enum {
    cs_noErr = 0, cs_paramErr = -50, cs_memFullErr = -108, cs_fnfErr = -43, cs_dupFNErr = -48, cs_eofErr = -39, cs_unimpErr = -4,
    cmProfileError_ = -170, cmCantFindCMM_ = -175, cmMethodError_ = -171, cmProfileNotFound_ = -176, cmElementTagNotFound_ = -4200,
    cmIndexRangeErr_ = -4201, cmInvalidProfileLocation_ = -4205, cmInvalidSearch_ = -4206,
    cmInvalidColorSpace_ = -4209, cmInvalidSrcMap_ = -4210, cmInvalidDstMap_ = -4211, cmRangeOverFlow_ = -4214,
    cmNamedColorNotFound_ = -4216, cmCantGamutCheckError_ = -4217, cmspInvalidImageFile_ = -4220,
    cmDeviceAlreadyRegistered_ = -4228, cmDeviceNotRegistered_ = -4229, cmDeviceProfilesNotFound_ = -4230,
};

struct cs_profile;

struct cs_profile *cs_profile_of(uint32_t guest);
CFDataRef cs_profile_copy_data(struct cs_profile *p);
uint32_t cs_profile_space(struct cs_profile *p);
uint32_t cs_profile_intent(struct cs_profile *p);
int16_t cs_system_profile(uint32_t *guest);
void cs_profile_close(uint32_t guest);
int16_t cs_open_bytes(const uint8_t *bytes, uint32_t size, uint32_t *guest);
int16_t cs_store_at_location(uint32_t loc, CFDataRef data, uint32_t *guest);
void cs_write_header_native(uint32_t out, const uint8_t be[128]);
uint32_t cs_version(void);

void bridge_colorsync_register(void);
void bridge_colorsync_match_register(void);

#endif
