#include "security.h"
#include "cf.h"

#include <Security/CMSEncoder.h>
#include <Security/SecureDownload.h>
#include <Security/Security.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void give(struct gcall *c, unsigned out, OSStatus s, CFTypeRef value)
{
    if (s == errSecSuccess && A(c, out)) gw32(A(c, out), value ? s32_cf_to_guest(value) : 0);
    else if (value) CFRelease(value);
    R32(c, (uint32_t)s);
}

static const CSSM_OID *oid_in(uint32_t g, CSSM_OID *oid)
{
    if (!g) return NULL;
    *oid = (CSSM_OID){gr32(g), gp(gr32(g + 4))};
    return oid;
}

BRIDGE(b_CMSEncode)
{
    CSSM_OID type;
    CFDataRef out = NULL;
    OSStatus s = A(c, 7) ? CMSEncode(CFA(c, 0), CFA(c, 1), oid_in(A(c, 2), &type), (Boolean)A(c, 3), A(c, 4), gp(A(c, 5)), A(c, 6), &out)
                         : errSecParam;
    give(c, 7, s, out);
}

BRIDGE(b_CMSEncoderSetEncapsulatedContentType)
{
    CSSM_OID type;
    CMSEncoderRef encoder = (CMSEncoderRef)(uintptr_t)CFA(c, 0);
    R32(c, (uint32_t)(encoder && A(c, 1) ? CMSEncoderSetEncapsulatedContentType(encoder, oid_in(A(c, 1), &type)) : errSecParam));
}

BRIDGE(b_CMSEncoderUpdateContent)
{
    CMSEncoderRef encoder = (CMSEncoderRef)(uintptr_t)CFA(c, 0);
    R32(c, (uint32_t)(encoder && A(c, 1) ? CMSEncoderUpdateContent(encoder, gp(A(c, 1)), A(c, 2)) : errSecParam));
}

/* macOS no longer reads download tickets, so none is valid and no download exists. */
BRIDGE(b_SecureDownloadCreateWithTicket)
{
    R32(c, (uint32_t)(CFA(c, 0) && A(c, 5) ? errSecureDownloadInvalidTicket : errSecParam));
}

BRIDGE(b_no_download) { R32(c, (uint32_t)errSecParam); }

BRIDGE(b_SecureDownloadCopyTicketLocation)
{
    CFURLRef url = CFA(c, 0);
    CFStringRef rest = url ? CFURLCopyResourceSpecifier(url) : NULL;
    CFURLRef location = rest ? CFURLCreateWithString(NULL, rest, NULL) : NULL;
    if (rest) CFRelease(rest);
    give(c, 1, !url || !A(c, 1) ? errSecParam : location ? errSecSuccess : errSecInternalComponent, location);
}

static const struct bridge_def defs[] = {
    BFN("_CMSEncode", b_CMSEncode),
    BFN("_CMSEncoderSetEncapsulatedContentType", b_CMSEncoderSetEncapsulatedContentType),
    BFN("_CMSEncoderUpdateContent", b_CMSEncoderUpdateContent),
    BFN("_SecureDownloadCreateWithTicket", b_SecureDownloadCreateWithTicket),
    BFN("_SecureDownloadCopyURLs", b_no_download),
    BFN("_SecureDownloadCopyName", b_no_download),
    BFN("_SecureDownloadCopyCreationDate", b_no_download),
    BFN("_SecureDownloadGetDownloadSize", b_no_download),
    BFN("_SecureDownloadUpdateWithData", b_no_download),
    BFN("_SecureDownloadFinished", b_no_download),
    BFN("_SecureDownloadRelease", b_no_download),
    BFN("_SecureDownloadCopyTicketLocation", b_SecureDownloadCopyTicketLocation),
};

void sec_messages_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
