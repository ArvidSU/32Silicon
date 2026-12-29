#include "security_cssm.h"
#include "security_data.h"
#include "cf.h"
#include "../log.h"

enum { GUEST_OID = 24 };

static void init_oid(uint32_t a, const char *name)
{
    const CSSM_OID *oid = sec_symbol(name);
    if (!oid || oid->Length > GUEST_OID - 8) {
        s32_warn("security: no host value for %s", name);
        return;
    }
    gw32(a, (uint32_t)oid->Length);
    gw32(a + 4, a + 8);
    memcpy(g2h(a + 8), oid->Data, oid->Length);
}

static void init_guid(uint32_t a, const char *name)
{
    const CSSM_GUID *guid = sec_symbol(name);
    if (guid) memcpy(g2h(a), guid, sizeof(*guid));
}

static void init_string(uint32_t a, const char *name)
{
    const CFTypeRef *value = sec_symbol(name);
    if (!value || !*value) return;
    cf_make_immortal(*value);
    gw32(a, s32_cf_to_guest(*value));
}

#define INIT_OID(n) static void init_##n(uint32_t a) { init_oid(a, #n); }
#define INIT_GUID(n) static void init_##n(uint32_t a) { init_guid(a, #n); }
#define INIT_STRING(n) static void init_##n(uint32_t a) { init_string(a, #n); }
#define DEF_OID(n) BDATA("_" #n, GUEST_OID, init_##n),
#define DEF_GUID(n) BDATA("_" #n, sizeof(CSSM_GUID), init_##n),
#define DEF_STRING(n) BDATA("_" #n, 4, init_##n),
SEC_OIDS(INIT_OID)
SEC_GUIDS(INIT_GUID)
SEC_STRINGS(INIT_STRING)

static const struct bridge_def data_defs[] = {SEC_OIDS(DEF_OID) SEC_GUIDS(DEF_GUID) SEC_STRINGS(DEF_STRING)
                                             BDATA("_kSecRandomDefault", 4, NULL)};

void sec_data_register(void) { bridge_register(data_defs, sizeof(data_defs) / sizeof(data_defs[0])); }
