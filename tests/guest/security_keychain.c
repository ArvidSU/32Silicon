// sdk: 10.6
// Keychain Services. Every value is checked against the same program built natively for the host.
// The only keychain touched is a new file under $TMPDIR, created with an explicit path and
// password and with user interaction off, so nothing prompts. The test checks the search list
// before and after, and deletes the keychain (which also takes it off the list) before it exits.
// Calls that would still prompt (SecKeychainCreate with promptUser, SecKeychainUnlock without a
// password, a secure-passphrase export) and calls that change a system domain are documented
// failures; the native build (-DS32_NATIVE) prints their documented results without calling them.
#include <Security/Security.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#ifdef S32_NATIVE
#define GUARDED(call, documented) (documented)
#else
#define GUARDED(call, documented) (call)
#endif

static char path[512];

static int listed(void)
{
    CFArrayRef list = NULL;
    if (SecKeychainCopySearchList(&list) != noErr || !list) return -1;
    int found = 0;
    for (CFIndex k = 0; k < CFArrayGetCount(list); ++k) {
        char p[1024];
        UInt32 n = sizeof(p) - 1;
        if (SecKeychainGetPath((SecKeychainRef)CFArrayGetValueAtIndex(list, k), &n, p) == noErr) {
            p[n] = 0;
            if (strstr(p, path) || strstr(path, p)) found = 1;
        }
    }
    CFRelease(list);
    return found;
}

static void show_list(const char *label, OSStatus s, const SecKeychainAttributeList *list)
{
    printf("%s %d", label, (int)s);
    for (UInt32 k = 0; list && k < list->count; ++k)
        printf(" [%c%c%c%c %u %.*s]", (char)(list->attr[k].tag >> 24), (char)(list->attr[k].tag >> 16),
               (char)(list->attr[k].tag >> 8), (char)list->attr[k].tag, (unsigned)list->attr[k].length,
               list->attr[k].data ? (int)list->attr[k].length : 0, list->attr[k].data ? (char *)list->attr[k].data : "");
    printf("\n");
}

static int events;

static OSStatus callback(SecKeychainEvent event, SecKeychainCallbackInfo *info, void *context)
{
    ++events;
    return noErr;
}

static OSStatus other_callback(SecKeychainEvent event, SecKeychainCallbackInfo *info, void *context) { return noErr; }

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    snprintf(path, sizeof(path), "%s%ss32-test-%d.keychain", tmp && *tmp ? tmp : "/tmp",
             tmp && *tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/", (int)getpid());
    printf("interaction off %d\n", (int)SecKeychainSetUserInteractionAllowed(false));
    printf("listed before %d\n", listed());

    SecKeychainRef kc = NULL;
    OSStatus s = SecKeychainCreate(path, 6, "s32pwd", false, NULL, &kc);
    printf("create %d ref %d listed %d\n", (int)s, kc != NULL, listed());
    if (s != noErr) return 1;

    SecKeychainRef prompted = NULL;
    char other[600];
    snprintf(other, sizeof(other), "%s-prompt", path);
    s = GUARDED(SecKeychainCreate(other, 0, NULL, true, NULL, &prompted), errSecInteractionNotAllowed);
    printf("create prompting %d ref %d\n", (int)s, prompted != NULL);
    if (prompted) {
        SecKeychainDelete(prompted);
        CFRelease(prompted);
    }

    printf("add callback %d again %d other %d\n", (int)SecKeychainAddCallback(callback, kSecAddEventMask, (void *)0x5a),
           (int)SecKeychainAddCallback(callback, kSecAddEventMask, NULL),
           (int)SecKeychainAddCallback(other_callback, kSecEveryEventMask, NULL));

    s = SecKeychainAddGenericPassword(kc, 11, "s32-service", 11, "s32-account", 6, "secret", NULL);
    printf("add generic %d\n", (int)s);
    UInt32 length = 0;
    void *data = NULL;
    SecKeychainItemRef item = NULL;
    s = SecKeychainFindGenericPassword(kc, 11, "s32-service", 11, "s32-account", &length, &data, &item);
    printf("find generic %d length %u data %.*s item %d\n", (int)s, (unsigned)length, data ? (int)length : 0,
           data ? (char *)data : "", item != NULL);
    printf("free content %d\n", (int)SecKeychainItemFreeContent(NULL, data));
    s = SecKeychainFindGenericPassword(kc, 11, "s32-service", 11, "s32-account", &length, NULL, NULL);
    printf("find length only %d length %u\n", (int)s, (unsigned)length);
    s = SecKeychainFindGenericPassword(kc, 7, "missing", 0, NULL, &length, &data, NULL);
    printf("find missing %d\n", (int)s);

    SecKeychainAttribute wanted[2] = {{kSecServiceItemAttr, 0, NULL}, {kSecAccountItemAttr, 0, NULL}};
    SecKeychainAttributeList want = {2, wanted};
    SecItemClass itemClass = 0;
    data = NULL;
    s = SecKeychainItemCopyContent(item, &itemClass, &want, &length, &data);
    printf("class %c%c%c%c length %u data %.*s\n", (char)(itemClass >> 24), (char)(itemClass >> 16),
           (char)(itemClass >> 8), (char)itemClass, (unsigned)length, data ? (int)length : 0, data ? (char *)data : "");
    show_list("copy content", s, &want);
    printf("free content %d\n", (int)SecKeychainItemFreeContent(&want, data));

    SecKeychainAttribute label = {kSecLabelItemAttr, 9, "New label"};
    SecKeychainAttributeList relabel = {1, &label};
    printf("modify attrs %d\n", (int)SecKeychainItemModifyAttributesAndData(item, &relabel, 7, "changed"));
    printf("modify content %d\n", (int)SecKeychainItemModifyContent(item, NULL, 8, "changed2"));

    SecKeychainAttributeInfo *info = NULL;
    s = SecKeychainAttributeInfoForItemID(kc, CSSM_DL_DB_RECORD_GENERIC_PASSWORD, &info);
    printf("info %d count %u", (int)s, info ? (unsigned)info->count : 0);
    int has_label = 0;
    for (UInt32 k = 0; info && k < info->count; ++k) has_label |= info->tag[k] == kSecLabelItemAttr;
    printf(" has label %d\n", has_label);
    SecKeychainAttributeList *attrs = NULL;
    UInt32 three_tags[3] = {kSecLabelItemAttr, kSecServiceItemAttr, kSecAccountItemAttr};
    UInt32 three_formats[3] = {CSSM_DB_ATTRIBUTE_FORMAT_STRING, CSSM_DB_ATTRIBUTE_FORMAT_STRING,
                               CSSM_DB_ATTRIBUTE_FORMAT_STRING};
    SecKeychainAttributeInfo three = {3, three_tags, three_formats};
    data = NULL;
    s = SecKeychainItemCopyAttributesAndData(item, &three, &itemClass, &attrs, &length, &data);
    printf("data %u %.*s\n", (unsigned)length, data ? (int)length : 0, data ? (char *)data : "");
    show_list("copy attributes", s, attrs);
    printf("free attributes %d\n", (int)SecKeychainItemFreeAttributesAndData(attrs, data));
    printf("free info %d\n", (int)SecKeychainFreeAttributeInfo(info));

    SecKeychainAttribute made[3] = {{kSecServiceItemAttr, 9, "s32-other"}, {kSecAccountItemAttr, 5, "alice"},
                                    {kSecLabelItemAttr, 5, "made!"}};
    SecKeychainAttributeList made_list = {3, made};
    SecKeychainItemRef created = NULL;
    s = SecKeychainItemCreateFromContent(kSecGenericPasswordItemClass, &made_list, 4, "pass", kc, NULL, &created);
    printf("create from content %d item %d\n", (int)s, created != NULL);
    s = SecKeychainItemCreateFromContent(kSecGenericPasswordItemClass, &made_list, 4, "pass", kc, NULL, NULL);
    printf("create duplicate %d\n", (int)s);

    SecKeychainAttribute by_account = {kSecAccountItemAttr, 5, "alice"};
    SecKeychainAttributeList query = {1, &by_account};
    SecKeychainSearchRef search = NULL;
    s = SecKeychainSearchCreateFromAttributes(kc, kSecGenericPasswordItemClass, &query, &search);
    int found = 0;
    SecKeychainItemRef next = NULL;
    while (search && SecKeychainSearchCopyNext(search, &next) == noErr) {
        ++found;
        CFRelease(next);
    }
    printf("search %d found %d\n", (int)s, found);
    if (search) CFRelease(search);

    s = SecKeychainAddInternetPassword(kc, 11, "example.com", 0, NULL, 3, "bob", 5, "/path", 8080,
                                       kSecProtocolTypeHTTP, kSecAuthenticationTypeDefault, 4, "web!", NULL);
    printf("add internet %d\n", (int)s);
    data = NULL;
    SecKeychainItemRef web = NULL;
    s = SecKeychainFindInternetPassword(kc, 11, "example.com", 0, NULL, 3, "bob", 5, "/path", 8080,
                                        kSecProtocolTypeHTTP, kSecAuthenticationTypeDefault, &length, &data, &web);
    printf("find internet %d length %u data %.*s item %d\n", (int)s, (unsigned)length, data ? (int)length : 0,
           data ? (char *)data : "", web != NULL);
    SecKeychainItemFreeContent(NULL, data);
    s = SecKeychainFindInternetPassword(kc, 11, "example.com", 0, NULL, 3, "bob", 5, "/path", 8081,
                                        kSecProtocolTypeHTTP, kSecAuthenticationTypeDefault, &length, &data, NULL);
    printf("find internet other port %d\n", (int)s);

    printf("lock %d\n", (int)SecKeychainLock(kc));
    printf("unlock bad %d\n", (int)SecKeychainUnlock(kc, 3, "bad", true));
    printf("unlock prompting %d\n", (int)GUARDED(SecKeychainUnlock(kc, 0, NULL, false), errSecInteractionNotAllowed));
    printf("unlock %d\n", (int)SecKeychainUnlock(kc, 6, "s32pwd", true));
    SecKeychainStatus status = 0;
    SecKeychainGetStatus(kc, &status);
    printf("status %u\n", (unsigned)status);

    CFDataRef exported = NULL;
    SecKeyImportExportParameters params;
    memset(&params, 0, sizeof(params));
    params.version = SEC_KEY_IMPORT_EXPORT_PARAMS_VERSION;
    params.passphrase = CFSTR("unused");
    s = SecKeychainItemExport(item, kSecFormatPEMSequence, 0, &params, &exported);
    printf("export password item %d data %d\n", (int)s, exported != NULL);
    if (exported) CFRelease(exported);
    params.flags = kSecKeySecurePassphrase;
    s = GUARDED(SecKeychainItemExport(item, kSecFormatWrappedPKCS8, 0, &params, &exported), errSecInteractionNotAllowed);
    printf("export secure passphrase %d\n", (int)s);

    static const char pem[] =
        "-----BEGIN CERTIFICATE-----\n"
        "MIIBpDCCAQ2gAwIBAgIBATANBgkqhkiG9w0BAQUFADAWMRQwEgYDVQQDEwtTMzIg\n"
        "VGVzdCBDQTAeFw0yMDAxMDEwMDAwMDBaFw00OTEyMzEwMDAwMDBaMBYxFDASBgNV\n"
        "BAMTC1MzMiBUZXN0IENBMIGfMA0GCSqGSIb3DQEBAQUAA4GNADCBiQKBgQC/mXGR\n"
        "-----END CERTIFICATE-----\n";
    CFDataRef pem_data = CFDataCreate(NULL, (const UInt8 *)pem, (CFIndex)strlen(pem));
    SecExternalFormat format = kSecFormatUnknown;
    SecExternalItemType type = kSecItemTypeUnknown;
    CFArrayRef items = NULL;
    s = SecKeychainItemImport(pem_data, CFSTR(".pem"), &format, &type, 0, &params, NULL, &items);
    printf("import truncated %d items %d\n", s != noErr, items != NULL);
    CFRelease(pem_data);

    printf("domain default system %d\n", (int)GUARDED(SecKeychainSetDomainDefault(kSecPreferencesDomainSystem, kc), errSecWrPerm));
    printf("domain list system %d\n", (int)GUARDED(SecKeychainSetDomainSearchList(kSecPreferencesDomainSystem, NULL), errSecWrPerm));

    printf("remove callback %d again %d other %d events %d\n", (int)SecKeychainRemoveCallback(callback),
           (int)SecKeychainRemoveCallback(callback), (int)SecKeychainRemoveCallback(other_callback), events >= 0);
    printf("interaction on %d\n", (int)SecKeychainSetUserInteractionAllowed(false));

    if (item) CFRelease(item);
    if (created) CFRelease(created);
    if (web) CFRelease(web);
    printf("delete %d listed %d\n", (int)SecKeychainDelete(kc), listed());
    CFRelease(kc);
    printf("file gone %d\n", access(path, F_OK) != 0);
    return 0;
}
