#include "cf.h"
#include "carbon_files.h"
#include "longtail.h"
#include "../log.h"

#include <CoreServices/CoreServices.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

enum {
    HR_NOT_INSTALLED = -5360,
    NSL_INITIALIZATION_FAILED = -4200,
    NSL_NOT_INITIALIZED = -4199,
    NSL_BAD_REFERENCE = -4195,
    NSL_BUFFER_TOO_SMALL = -4187,
    NSL_UI_LIBRARY = -4174,
    NSL_BAD_URL = -4172,
    NSL_DUPLICATE_SEARCH = 100,
    FNS_INVALID_REFERENCE = -29580,
    FNS_INVALID_PROFILE = -29582,
    LA_ENVIRONMENT_NOT_FOUND = -6986,
    ICA_DEVICE_NOT_FOUND = -9901,
    ICA_INVALID_OBJECT = -9905,
    ICA_DEVICE_LIST = 0x53333244,
    CSSM_NOT_IMPLEMENTED = (int32_t)0x80010007,
    BAD_COMPONENT_INSTANCE = (int32_t)0x80008001,
};

static void return_nsl(struct gcall *c, int32_t err)
{
    c->eax = (uint32_t)err;
    c->edx = 0;
}

BRIDGE(b_hr_missing) { R32(c, (uint32_t)HR_NOT_INSTALLED); }
BRIDGE(b_zero) { R32(c, 0); }
BRIDGE(b_nothing) {}
BRIDGE(b_no_error) { R32(c, noErr); }
BRIDGE(b_param_error) { R32(c, (uint32_t)paramErr); }
BRIDGE(b_unimp) { R32(c, (uint32_t)unimpErr); }
BRIDGE(b_nsl_failed) { R32(c, (uint32_t)NSL_INITIALIZATION_FAILED); }
BRIDGE(b_nsl_not_initialized) { R32(c, (uint32_t)NSL_NOT_INITIALIZED); }
BRIDGE(b_nsl_error_not_initialized) { return_nsl(c, NSL_NOT_INITIALIZED); }
BRIDGE(b_nsl_error_none) { return_nsl(c, noErr); }
BRIDGE(b_nsl_ui) { R32(c, (uint32_t)NSL_UI_LIBRARY); }
BRIDGE(b_fns_reference) { R32(c, (uint32_t)FNS_INVALID_REFERENCE); }
BRIDGE(b_fns_profile) { R32(c, (uint32_t)FNS_INVALID_PROFILE); }
BRIDGE(b_la_missing) { R32(c, (uint32_t)(A(c, 0) ? LA_ENVIRONMENT_NOT_FOUND : paramErr)); }
BRIDGE(b_cssm) { R32(c, (uint32_t)CSSM_NOT_IMPLEMENTED); }
BRIDGE(b_bad_component) { R32(c, (uint32_t)BAD_COMPONENT_INSTANCE); }

static CFURLRef full_url(CFStringRef root, CFStringRef link)
{
    if (!root || CFGetTypeID(root) != CFStringGetTypeID()) return NULL;
    CFURLRef base = CFURLCreateWithString(NULL, root, NULL);
    if (!base) return NULL;
    CFURLRef relative = link && CFGetTypeID(link) == CFStringGetTypeID() ? CFURLCreateWithString(NULL, link, base) : CFRetain(base);
    CFURLRef absolute = relative ? CFURLCopyAbsoluteURL(relative) : NULL;
    if (relative) CFRelease(relative);
    CFRelease(base);
    return absolute;
}

static CFURLRef full_url_c(uint32_t root, uint32_t link)
{
    CFStringRef r = root ? CFStringCreateWithCString(NULL, gp(root), kCFStringEncodingUTF8) : NULL;
    CFStringRef l = link ? CFStringCreateWithCString(NULL, gp(link), kCFStringEncodingUTF8) : NULL;
    CFURLRef u = full_url(r, l);
    if (r) CFRelease(r);
    if (l) CFRelease(l);
    return u;
}

static int32_t store_url_string(CFURLRef url, uint32_t handle)
{
    char text[4096];
    if (!CFStringGetCString(CFURLGetString(url), text, sizeof(text), kCFStringEncodingUTF8)) return paramErr;
    uint32_t n = (uint32_t)strlen(text) + 1;
    int32_t err = s32_handle_resize(handle, n);
    if (!err) memcpy(g2h(gr32(handle)), text, n);
    return err;
}

static int file_path(CFURLRef url, char *out, size_t size)
{
    CFStringRef scheme = CFURLCopyScheme(url);
    int file = scheme && CFStringCompare(scheme, CFSTR("file"), kCFCompareCaseInsensitive) == kCFCompareEqualTo;
    if (scheme) CFRelease(scheme);
    return file && CFURLGetFileSystemRepresentation(url, true, (UInt8 *)out, (CFIndex)size);
}

BRIDGE(b_HRUtilCreateFullCFURL)
{
    CFURLRef url = A(c, 2) ? full_url(CFA(c, 0), CFA(c, 1)) : NULL;
    if (url) gw32(A(c, 2), cf_give(url));
    R32(c, url ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_HRUtilCreateFullURL)
{
    if (!A(c, 2)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFURLRef url = full_url_c(A(c, 0), A(c, 1));
    int32_t err = url ? store_url_string(url, A(c, 2)) : paramErr;
    if (url) CFRelease(url);
    R32(c, (uint32_t)err);
}

BRIDGE(b_HRUtilGetFSRefFromURL)
{
    CFURLRef url = A(c, 2) ? full_url(CFA(c, 0), CFA(c, 1)) : NULL;
    char path[PATH_MAX];
    int32_t err = url && file_path(url, path, sizeof(path)) ? noErr : paramErr;
    if (url) CFRelease(url);
    struct stat st;
    if (!err && stat(path, &st) != 0) err = fnfErr;
    if (!err) s32_fsref_store(A(c, 2), path);
    R32(c, (uint32_t)err);
}

BRIDGE(b_HRUtilGetFSSpecFromURL)
{
    CFURLRef url = A(c, 2) ? full_url_c(A(c, 0), A(c, 1)) : NULL;
    char path[PATH_MAX];
    int32_t err = url && file_path(url, path, sizeof(path)) ? noErr : paramErr;
    if (url) CFRelease(url);
    struct stat st;
    if (!err && stat(path, &st) != 0) {
        char parent[PATH_MAX];
        s32_parent_path(path, parent, sizeof(parent));
        err = stat(parent, &st) == 0 && S_ISDIR(st.st_mode) ? fnfErr : dirNFErr;
    }
    if (!err || err == fnfErr) s32_spec_store(A(c, 2), path);
    R32(c, (uint32_t)err);
}

static CFURLRef url_for_path(const char *path)
{
    struct stat st;
    int dir = stat(path, &st) == 0 && S_ISDIR(st.st_mode);
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), dir);
}

BRIDGE(b_HRUtilGetURLFromFSRef)
{
    const char *path = A(c, 0) ? s32_fsref_path(A(c, 0)) : NULL;
    struct stat st;
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!path || stat(path, &st) != 0) {
        R32(c, (uint32_t)fnfErr);
        return;
    }
    gw32(A(c, 1), cf_give(url_for_path(path)));
    R32(c, noErr);
}

BRIDGE(b_HRUtilGetURLFromFSSpec)
{
    char path[PATH_MAX];
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int16_t e = s32_spec_path(A(c, 0), path, sizeof(path));
    if (e) {
        R32(c, (uint32_t)e);
        return;
    }
    CFURLRef url = url_for_path(path);
    int32_t err = url ? store_url_string(url, A(c, 1)) : paramErr;
    if (url) CFRelease(url);
    R32(c, (uint32_t)err);
}

static int nsl_encoded(uint8_t ch)
{
    if ((ch >= 0x01 && ch <= 0x1f) || ch >= 0x7f) return 1;
    return strchr("<>\"#{}|\\^~[];/?:@=%& ", ch) != NULL && ch;
}

BRIDGE(b_NSLHexEncodeText)
{
    const uint8_t *in = AP(c, 0);
    uint32_t n = A(c, 1) & 0xffff, out = A(c, 2), length = A(c, 3), changed = A(c, 4);
    if ((n && !in) || !length) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t need = 0;
    for (uint32_t k = 0; k < n; ++k) need += nsl_encoded(in[k]) ? 3 : 1;
    if (need > gr16(length) || (need && !out)) {
        R32(c, (uint32_t)NSL_BUFFER_TOO_SMALL);
        return;
    }
    static const char digits[] = "0123456789abcdef";
    uint8_t *o = gp(out);
    int any = 0;
    for (uint32_t k = 0; k < n; ++k) {
        if (nsl_encoded(in[k])) {
            *o++ = '%';
            *o++ = (uint8_t)digits[in[k] >> 4];
            *o++ = (uint8_t)digits[in[k] & 15];
            any = 1;
        } else {
            *o++ = in[k];
        }
    }
    gw16(length, (uint16_t)need);
    if (changed) gw8(changed, (uint8_t)any);
    R32(c, noErr);
}

static int hex_digit(uint8_t ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

BRIDGE(b_NSLHexDecodeText)
{
    const uint8_t *in = AP(c, 0);
    uint32_t n = A(c, 1) & 0xffff, out = A(c, 2), length = A(c, 3), changed = A(c, 4);
    if ((n && !in) || !length) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t need = 0;
    for (uint32_t k = 0; k < n; ++k, ++need)
        if (in[k] == '%' && k + 2 < n && hex_digit(in[k + 1]) >= 0 && hex_digit(in[k + 2]) >= 0) k += 2;
    if (need > gr16(length) || (need && !out)) {
        R32(c, (uint32_t)NSL_BUFFER_TOO_SMALL);
        return;
    }
    uint8_t *o = gp(out);
    int any = 0;
    for (uint32_t k = 0; k < n; ++k) {
        if (in[k] == '%' && k + 2 < n && hex_digit(in[k + 1]) >= 0 && hex_digit(in[k + 2]) >= 0) {
            *o++ = (uint8_t)(hex_digit(in[k + 1]) << 4 | hex_digit(in[k + 2]));
            k += 2;
            any = 1;
        } else {
            *o++ = in[k];
        }
    }
    gw16(length, (uint16_t)(o - (uint8_t *)gp(out)));
    if (changed) gw8(changed, (uint8_t)any);
    R32(c, noErr);
}

BRIDGE(b_NSLGetServiceFromURL)
{
    const char *url = AS(c, 0);
    const char *colon = url ? strchr(url, ':') : NULL;
    if (!colon || !A(c, 1) || !A(c, 2)) {
        R32(c, (uint32_t)(url && A(c, 1) && A(c, 2) ? NSL_BAD_URL : paramErr));
        return;
    }
    gw32(A(c, 1), A(c, 0));
    gw16(A(c, 2), (uint16_t)(colon - url));
    R32(c, noErr);
}

static const struct {
    int32_t code;
    const char *name;
} nsl_names[] = {
    {-4200, "kNSLInitializationFailed"}, {-4199, "kNSLNotInitialized"}, {-4198, "kNSLInsufficientSysVer"},
    {-4197, "kNSLInsufficientOTVer"}, {-4196, "kNSLNoElementsInList"}, {-4195, "kNSLBadReferenceErr"},
    {-4194, "kNSLBadServiceTypeErr"}, {-4193, "kNSLBadDataTypeErr"}, {-4192, "kNSLBadNetConnection"},
    {-4191, "kNSLNoSupportForService"}, {-4190, "kNSLInvalidPluginSpec"}, {-4189, "kNSLRequestBufferAlreadyInList"},
    {-4188, "kNSLNoContextAvailable"}, {-4187, "kNSLBufferTooSmallForData"}, {-4186, "kNSLCannotContinueLookup"},
    {-4185, "kNSLBadClientInfoPtr"}, {-4184, "kNSLNullListPtr"}, {-4183, "kNSLBadProtocolTypeErr"},
    {-4182, "kNSLPluginLoadFailed"}, {-4181, "kNSLNoPluginsFound"}, {-4180, "kNSLSearchAlreadyInProgress"},
    {-4179, "kNSLNoPluginsForSearch"}, {-4178, "kNSLNullNeighborhoodPtr"}, {-4177, "kNSLSomePluginsFailedToLoad"},
    {-4176, "kNSLErrNullPtrError"}, {-4175, "kNSLNotImplementedYet"}, {-4174, "kNSLUILibraryNotAvailable"},
    {-4173, "kNSLNoCarbonLib"}, {-4172, "kNSLBadURLSyntax"}, {-4171, "kNSLSchedulerError"},
    {-4170, "kNSL68kContextNotSupported"}, {NSL_DUPLICATE_SEARCH, "kNSLDuplicateSearchInProgress"},
    {userCanceledErr, "kNSLUserCanceled"},
};

static int32_t error_strings(int32_t err, uint32_t context, uint32_t problem, uint32_t solution)
{
    const char *name = NULL;
    for (size_t k = 0; k < sizeof(nsl_names) / sizeof(nsl_names[0]); ++k)
        if (nsl_names[k].code == err) name = nsl_names[k].name;
    char number[32];
    if (!name) {
        if (!context) return NSL_BAD_REFERENCE;
        snprintf(number, sizeof(number), "%d", (int)err);
        name = number;
    }
    if (problem) strlcpy(gp(problem), name, 256);
    if (solution) gw8(solution, 0);
    return noErr;
}

BRIDGE(b_NSLErrorToString) { R32(c, (uint32_t)error_strings((int32_t)A(c, 0), A(c, 1), A(c, 2), A(c, 3))); }
BRIDGE(b_NSLGetErrorStringsFromResource) { R32(c, (uint32_t)error_strings((int32_t)A(c, 0), 0, A(c, 3), A(c, 4))); }
BRIDGE(b_NSLLibraryVersion) { R32(c, 0x00010000); }

BRIDGE(b_NSLStandardGetURL)
{
    if (A(c, 5)) gw32(A(c, 5), 0);
    R32(c, (uint32_t)NSL_UI_LIBRARY);
}

BRIDGE(b_NSLGetDefaultDialogOptions)
{
    uint32_t o = A(c, 0);
    if (!o) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw16(o, 0);
    gw32(o + 2, 0);
    for (uint32_t k = 0; k < 4; ++k) gw8(o + 6 + 256 * k, 0);
    R32(c, noErr);
}

BRIDGE(b_FNSMatchDefaultsGet) { R32(c, 0x800003ffu); }

BRIDGE(b_FNSSysInfoGet)
{
    uint32_t info = A(c, 0);
    if (!info || gr32(info) != 1) return;
    for (uint32_t k = 4; k < 24; k += 4) gw32(info + k, 0);
    gw16(info + 24, 0);
}

BRIDGE(b_LALibraryVersion) { R32(c, 0x01528000); }

BRIDGE(b_LAGetEnvironmentList)
{
    if (A(c, 1)) gw32(A(c, 1), 0);
    R32(c, noErr);
}

static CFStringRef devices_key(void)
{
    static CFStringRef key;
    if (!key) {
        key = CFSTR("devices");
        cf_make_immortal(key);
    }
    return key;
}

static void init_devices_key(uint32_t address) { gw32(address, s32_cf_to_guest(devices_key())); }

static void ica_finish(struct gcall *c, int32_t err, int completion)
{
    uint32_t pb = A(c, 0);
    if (pb) gw16(pb, (uint16_t)err);
    if (completion && A(c, 1) && pb) {
        uint32_t proc = A(c, 1);
        CFRunLoopPerformBlock(CFRunLoopGetCurrent(), kCFRunLoopCommonModes, ^{
          const uint32_t args[1] = {pb};
          cpu_call(proc, args, 1);
        });
        CFRunLoopWakeUp(CFRunLoopGetCurrent());
        R32(c, noErr);
        return;
    }
    R32(c, (uint32_t)(int32_t)(int16_t)err);
}

BRIDGE(b_ica_invalid_object) { ica_finish(c, ICA_INVALID_OBJECT, 1); }
BRIDGE(b_ica_invalid_object_now) { ica_finish(c, ICA_INVALID_OBJECT, 0); }
BRIDGE(b_ica_not_found) { ica_finish(c, ICA_DEVICE_NOT_FOUND, 1); }
BRIDGE(b_ICARegisterForEventNotification) { ica_finish(c, A(c, 0) && gr32(A(c, 0) + 14) ? noErr : paramErr, 1); }
BRIDGE(b_ICALoadDeviceModule) { ica_finish(c, A(c, 0) && gr32(A(c, 0) + 6) ? ICA_DEVICE_NOT_FOUND : paramErr, 1); }

BRIDGE(b_ICAGetDeviceList)
{
    if (A(c, 0)) gw32(A(c, 0) + 6, ICA_DEVICE_LIST);
    ica_finish(c, A(c, 0) ? noErr : paramErr, 1);
}

BRIDGE(b_ICACopyObjectPropertyDictionary)
{
    uint32_t pb = A(c, 0);
    if (!pb || gr32(pb + 6) != ICA_DEVICE_LIST) {
        ica_finish(c, pb ? ICA_INVALID_OBJECT : paramErr, 1);
        return;
    }
    uint32_t out = gr32(pb + 10);
    if (out) {
        CFArrayRef none = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
        const void *keys[] = {devices_key()};
        const void *values[] = {none};
        CFDictionaryRef d = CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFRelease(none);
        gw32(out, cf_give(d));
    }
    ica_finish(c, out ? noErr : paramErr, 1);
}

BRIDGE(b_InvokeOSASendUPP)
{
    uint64_t r = A(c, 8) ? cpu_call(A(c, 8), c->args, 8) : 0;
    R32(c, (uint32_t)r);
}

BRIDGE(b_SCSIAction)
{
    R32(c, (uint32_t)unimpErr);
}

#define HR_MISSING(X)                                                                                                  \
    X(HRGetHTMLRenderingLibVersion) X(HRNewReference) X(HRNewReferenceInWindow) X(HRDisposeReference) X(HRSetGrafPtr)    \
    X(HRSetWindowRef) X(HRSetEmbeddingControl) X(HRActivate) X(HRDeactivate) X(HRDraw) X(HRDrawInPort)                 \
    X(HRSetRenderingRect) X(HRGetRenderedImageSize) X(HRGetRenderedImageSize32) X(HRScrollToLocation)                 \
    X(HRScrollToImageLocation32) X(HRForceQuickdraw) X(HRSetScrollbarState) X(HRSetDrawBorder) X(HRSetGrowboxCutout)  \
    X(HRGoToFile) X(HRGoToURL) X(HRGoToAnchor) X(HRGoToPtr) X(HRGoToFSRef) X(HRGoToCFURL) X(HRGoToAnchorCFString)     \
    X(HRGoToData) X(HRGetRootURL) X(HRGetBaseURL) X(HRGetHTMLURL) X(HRGetTitle) X(HRGetHTMLFile)                      \
    X(HRGetRootURLAsCFString) X(HRGetBaseURLAsCFString) X(HRGetHTMLURLAsCFURL) X(HRGetTitleAsCFString)                \
    X(HRGetHTMLFileAsFSRef)

#define HR_UPPS(X) X(NewCFURL) X(NewURL) X(URLToFSRef) X(URLToFSSpec) X(WasCFURLVisited) X(WasURLVisited)

#define NSL_ERRORS(X)                                                                                                  \
    X(NSLPrepareRequest) X(NSLStartNeighborhoodLookup) X(NSLStartServicesLookup) X(NSLCancelRequest)                  \
    X(NSLDeleteRequest) X(NSLAddServiceToServicesList) X(NSLStandardRegisterURL) X(NSLStandardDeregisterURL)

#define NSL_STATUS(X)                                                                                                  \
    X(NSLMakeServicesRequestPB) X(NSLParseServicesRequestPB) X(NSLParseServiceRegistrationPB) X(NSLNewThread)          \
    X(NSLDisposeThread)

#define NSL_ZERO(X)                                                                                                    \
    X(NSLMakeNewServicesList) X(NSLMakeNewNeighborhood) X(NSLCopyNeighborhood) X(NSLGetNeighborhoodLength)            \
    X(NSLGetNextUrl) X(NSLGetNextNeighborhood) X(NSLServiceIsInServiceList) X(NSLFreeNeighborhood)                   \
    X(NSLFreeTypedDataPtr) X(NSLFreeURL)

#define FNS_CREATE(X)                                                                                                  \
    X(FNSReferenceCreate) X(FNSReferenceCreateFromFamily) X(FNSReferenceUnflatten) X(FNSProfileCreate)                \
    X(FNSProfileCreateWithFSRef) X(FNSProfileOpen) X(FNSProfileOpenWithFSRef)

#define FNS_REFERENCE(X)                                                                                               \
    X(FNSReferenceDispose) X(FNSReferenceGetVersion) X(FNSReferenceMatch) X(FNSReferenceMatchFamilies)                \
    X(FNSReferenceMatchFonts) X(FNSReferenceFlatten) X(FNSReferenceFlattenedSize) X(FNSReferenceGetFamilyInfo)        \
    X(FNSReferenceCountNames) X(FNSReferenceGetIndName) X(FNSReferenceFindName)

#define FNS_PROFILE(X)                                                                                                 \
    X(FNSProfileClose) X(FNSProfileGetVersion) X(FNSProfileCompact) X(FNSProfileClear) X(FNSProfileAddReference)      \
    X(FNSProfileRemoveReference) X(FNSProfileRemoveIndReference) X(FNSProfileCountReferences)                         \
    X(FNSProfileGetIndReference) X(FNSProfileMatchReference)

#define LA_MISSING(X)                                                                                                  \
    X(LAGetEnvironmentRef) X(LAGetEnvironmentName) X(LACreateCustomEnvironment) X(LADeleteCustomEnvironment)          \
    X(LAOpenAnalysisContext) X(LAOpenDictionary) X(LACloseDictionary) X(LAListAvailableDictionaries) X(LAAddNewWord)

#define LA_PARAM(X)                                                                                                    \
    X(LACloseAnalysisContext) X(LAGetMorphemes) X(LAShiftMorphemes) X(LAResetAnalysis) X(LAMorphemeAnalysis)          \
    X(LAContinuousMorphemeAnalysis) X(LATextToMorphemes)

#define ICA_OBJECT(X)                                                                                                  \
    X(ICAOpenSession) X(ICAScannerOpenSession) X(ICACopyObjectData) X(ICAObjectSendMessage) X(ICAUploadFile)          \
    X(ICAUnloadDeviceModule) X(ICDNewObject) X(ICDDisposeObject) X(ICACopyObjectThumbnail) X(ICADownloadFile)

#define ICA_SESSION(X)                                                                                                 \
    X(ICACloseSession) X(ICAScannerCloseSession) X(ICAScannerInitialize) X(ICAScannerGetParameters)                    \
    X(ICAScannerSetParameters) X(ICAScannerStatus) X(ICAScannerStart)

#define CSSM_CALLS(X)                                                                                                  \
    X(CSSM_KR_CreateRecoveryEnablementContext) X(CSSM_KR_CreateRecoveryRegistrationContext)                           \
    X(CSSM_KR_CreateRecoveryRequestContext) X(CSSM_KR_GenerateRecoveryFields) X(CSSM_KR_GetPolicyInfo)                 \
    X(CSSM_KR_GetRecoveredObject) X(CSSM_KR_PassThrough) X(CSSM_KR_ProcessRecoveryFields) X(CSSM_KR_QueryPolicyInfo)   \
    X(CSSM_KR_RecoveryRequest) X(CSSM_KR_RecoveryRequestAbort) X(CSSM_KR_RecoveryRetrieve) X(CSSM_KR_RegistrationRequest) \
    X(CSSM_KR_RegistrationRetrieve) X(CSSM_KR_SetEnterpriseRecoveryPolicy) X(CSSM_SPI_ModuleAttach)                    \
    X(CSSM_SPI_ModuleDetach) X(CSSM_SPI_ModuleLoad) X(CSSM_SPI_ModuleUnload) X(ModuleManagerAuthenticate)

#define AS_CALLS(X) X(ASGetHandler) X(ASSetHandler) X(ASGetProperty) X(ASSetProperty) X(ASGetAppTerminology) X(OSAGetAppTerminology)

#define ENTRY(name, fn) BFN("_" #name, fn),
#define HR_ENTRY(name) ENTRY(name, b_hr_missing)
#define HR_UPP_ENTRY(name)                                                                                             \
    ENTRY(NewHR##name##UPP, bridge_upp_new) ENTRY(DisposeHR##name##UPP, bridge_upp_dispose)                            \
    ENTRY(HRRegister##name##UPP, b_nothing) ENTRY(HRUnregister##name##UPP, b_nothing)
#define NSL_ERROR_ENTRY(name) ENTRY(name, b_nsl_error_not_initialized)
#define NSL_STATUS_ENTRY(name) ENTRY(name, b_nsl_not_initialized)
#define NSL_ZERO_ENTRY(name) ENTRY(name, b_zero)
#define FNS_CREATE_ENTRY(name) ENTRY(name, b_unimp)
#define FNS_REFERENCE_ENTRY(name) ENTRY(name, b_fns_reference)
#define FNS_PROFILE_ENTRY(name) ENTRY(name, b_fns_profile)
#define LA_MISSING_ENTRY(name) ENTRY(name, b_la_missing)
#define LA_PARAM_ENTRY(name) ENTRY(name, b_param_error)
#define ICA_OBJECT_ENTRY(name) ENTRY(name, b_ica_invalid_object)
#define ICA_SESSION_ENTRY(name) ENTRY(name, b_ica_invalid_object)
#define CSSM_ENTRY(name) ENTRY(name, b_cssm)
#define AS_ENTRY(name) ENTRY(name, b_bad_component)

static const struct bridge_def defs[] = {
    HR_MISSING(HR_ENTRY)
    HR_UPPS(HR_UPP_ENTRY)
    BFN("_InvokeHRNewCFURLUPP", bridge_upp_invoke4),
    BFN("_InvokeHRNewURLUPP", bridge_upp_invoke4),
    BFN("_InvokeHRURLToFSRefUPP", bridge_upp_invoke5),
    BFN("_InvokeHRURLToFSSpecUPP", bridge_upp_invoke5),
    BFN("_InvokeHRWasCFURLVisitedUPP", bridge_upp_invoke2),
    BFN("_InvokeHRWasURLVisitedUPP", bridge_upp_invoke2),
    BFN("_HRFreeMemory", b_zero),
    BFN("_HRIsHREvent", b_zero),
    BFN("_HRScreenConfigurationChanged", b_nothing),
    BFN("_HRUtilCreateFullCFURL", b_HRUtilCreateFullCFURL),
    BFN("_HRUtilCreateFullURL", b_HRUtilCreateFullURL),
    BFN("_HRUtilGetFSRefFromURL", b_HRUtilGetFSRefFromURL),
    BFN("_HRUtilGetFSSpecFromURL", b_HRUtilGetFSSpecFromURL),
    BFN("_HRUtilGetURLFromFSRef", b_HRUtilGetURLFromFSRef),
    BFN("_HRUtilGetURLFromFSSpec", b_HRUtilGetURLFromFSSpec),
    BFN("_NSLOpenNavigationAPI", b_nsl_failed),
    BFN("_NSLCloseNavigationAPI", b_nothing),
    NSL_ERRORS(NSL_ERROR_ENTRY)
    NSL_STATUS(NSL_STATUS_ENTRY)
    NSL_ZERO(NSL_ZERO_ENTRY)
    BFN("_NSLGetNameFromNeighborhood", b_nothing),
    BFN("_NSLDisposeServicesList", b_nothing),
    BFN("_NSLContinueLookup", b_nsl_error_none),
    BFN("_NSLStandardGetURL", b_NSLStandardGetURL),
    BFN("_NSLSaveURLAliasToFolder", b_nsl_ui),
    BFN("_NSLHexEncodeText", b_NSLHexEncodeText),
    BFN("_NSLHexDecodeText", b_NSLHexDecodeText),
    BFN("_NSLGetServiceFromURL", b_NSLGetServiceFromURL),
    BFN("_NSLErrorToString", b_NSLErrorToString),
    BFN("_NSLGetErrorStringsFromResource", b_NSLGetErrorStringsFromResource),
    BFN("_NSLLibraryVersion", b_NSLLibraryVersion),
    BFN("_NSLGetDefaultDialogOptions", b_NSLGetDefaultDialogOptions),
    BFN("_NewNSLClientNotifyUPP", bridge_upp_new),
    BFN("_NewNSLMgrNotifyUPP", bridge_upp_new),
    BFN("_NewNSLEventUPP", bridge_upp_new),
    BFN("_NewNSLURLFilterUPP", bridge_upp_new),
    BFN("_DisposeNSLClientNotifyUPP", bridge_upp_dispose),
    BFN("_DisposeNSLMgrNotifyUPP", bridge_upp_dispose),
    BFN("_DisposeNSLEventUPP", bridge_upp_dispose),
    BFN("_DisposeNSLURLFilterUPP", bridge_upp_dispose),
    BFN("_InvokeNSLClientNotifyUPP", bridge_upp_invoke1),
    BFN("_InvokeNSLMgrNotifyUPP", bridge_upp_invoke1),
    BFN("_InvokeNSLEventUPP", bridge_upp_invoke2),
    BFN("_InvokeNSLURLFilterUPP", bridge_upp_invoke2),
    BFN("_FNSEnabled", b_zero),
    BFN("_FNSSysInfoGet", b_FNSSysInfoGet),
    BFN("_FNSMatchDefaultsGet", b_FNSMatchDefaultsGet),
    FNS_CREATE(FNS_CREATE_ENTRY)
    FNS_REFERENCE(FNS_REFERENCE_ENTRY)
    FNS_PROFILE(FNS_PROFILE_ENTRY)
    BFN("_LALibraryVersion", b_LALibraryVersion),
    BFN("_LAGetEnvironmentList", b_LAGetEnvironmentList),
    LA_MISSING(LA_MISSING_ENTRY)
    LA_PARAM(LA_PARAM_ENTRY)
    BDATA("_kICADevicesArrayKey", 4, init_devices_key),
    BFN("_ICAGetDeviceList", b_ICAGetDeviceList),
    BFN("_ICACopyObjectPropertyDictionary", b_ICACopyObjectPropertyDictionary),
    ICA_OBJECT(ICA_OBJECT_ENTRY)
    BFN("_ICASendNotification", b_ica_invalid_object_now),
    BFN("_ICASendNotificationAndWaitForReply", b_ica_invalid_object_now),
    ICA_SESSION(ICA_SESSION_ENTRY)
    BFN("_ICAImportImage", b_ica_not_found),
    BFN("_ICALoadDeviceModule", b_ICALoadDeviceModule),
    BFN("_ICARegisterForEventNotification", b_ICARegisterForEventNotification),
    BFN("_ICAShowDeviceBrowser", b_no_error),
    CSSM_CALLS(CSSM_ENTRY)
    AS_CALLS(AS_ENTRY)
    BFN("_NewOSAActiveUPP", bridge_upp_new),
    BFN("_NewOSACreateAppleEventUPP", bridge_upp_new),
    BFN("_NewOSASendUPP", bridge_upp_new),
    BFN("_DisposeOSAActiveUPP", bridge_upp_dispose),
    BFN("_DisposeOSACreateAppleEventUPP", bridge_upp_dispose),
    BFN("_DisposeOSASendUPP", bridge_upp_dispose),
    BFN("_InvokeOSAActiveUPP", bridge_upp_invoke1),
    BFN("_InvokeOSACreateAppleEventUPP", bridge_upp_invoke7),
    BFN("_InvokeOSASendUPP", b_InvokeOSASendUPP),
    BFN("_SCSIAction", b_SCSIAction),
    BFN("_NewSCSICallbackUPP", bridge_upp_new),
    BFN("_DisposeSCSICallbackUPP", bridge_upp_dispose),
    BFN("_InvokeSCSICallbackUPP", bridge_upp_invoke1),
    BFN("_InkTextInsertAlternatesInMenu", b_zero),
};

void obsolete_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
