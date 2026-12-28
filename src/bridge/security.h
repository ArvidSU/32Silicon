#ifndef S32_SECURITY_H
#define S32_SECURITY_H

#include "bridge.h"

#include <stddef.h>
#include <stdint.h>

enum sec_kind {
    SEC_AUTH_SET = 1,
    SEC_KC_CONTENT,
    SEC_KC_ATTRS,
    SEC_KC_INFO,
};

void sec_track(uint32_t guest, uint32_t kind, uint64_t extra);
int sec_untrack(uint32_t guest, uint32_t kind, uint64_t *extra);
uint32_t sec_dup(const void *bytes, size_t size);
void *sec_symbol(const char *name);

struct __SecTrust;
int32_t sec_trust_code(struct __SecTrust *trust);

void sec_auth_register(void);
void sec_keychain_register(void);
void sec_ssl_register(void);
void sec_cssm_register(void);
void sec_objects_register(void);
void sec_data_register(void);
void sec_asn1_register(void);
void sec_messages_register(void);
void sec_code_register(void);

#endif
