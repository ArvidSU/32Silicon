// sdk: 10.6
// The obsolete managers of docs/specs/long-tail.md, Phase 5: HTMLRendering, NSL and its
// dialog, FontSync, Language Analysis, Image Capture's C API, CSSM key recovery and SPI,
// OSA and AppleScript debugging, SCSI and Ink, with their UPP routines. Expected results
// come from: the HTML Rendering Library Reference (hrHTMLRenderingLibNotInstalledErr "The
// HTML Rendering Library is not available"; HRUtilCreateFullURL builds "a full URL created
// from the specified root URL and the specified link URL" in a handle it resizes, NUL
// terminated; HRUtilGetFSRefFromURL returns fnfErr when the file does not exist); the NSL
// Manager reference and NSLCore.h/NSL.h (kNSLInitializationFailed "UNABLE TO INITIALIZE THE
// MANAGER", kNSLNotInitialized, NSLMakeNewServicesList returns NULL when the manager is not
// initialized, NSLHexEncodeText's character set, "if the URL is http://www.apple.com, the
// service portion of that URL is http", NSLErrorToString's kNSLBadReferenceErr for a code
// outside the NSL range, the NSL UI library code kNSLUILibraryNotAvailable, NSLFreeURL
// returns NULL); the FontSync Reference (FNSEnabled tells whether FontSync operations can
// be performed; kFNSMatchAll when there are no preferences; kFNSInvalidReferenceErr and
// kFNSInvalidProfileErr); the Language Analysis Manager Reference (it "works only with a
// Japanese analysis engine"; LAGetEnvironmentList's count; laEnvironmentNotFoundErr; the
// version Mac OS X 10.7.5 reports); ICAApplication.h (the device list object's
// kICADevicesArrayKey, kICADeviceNotFoundErr, kICAInvalidObjectErr, kICAInvalidSessionErr,
// a NULL completion means synchronous); cssmerr.h (CSSMERR_CSSM_FUNCTION_NOT_IMPLEMENTED);
// the OSA reference and Inside Macintosh: More Macintosh Toolbox (badComponentInstance for
// an invalid component instance); the SCSI Manager reference ("If the SCSIAction function
// returns an error code, the request was not queued and the completion routine will not be
// called"; scsiFunctionNotAvailable); Ink.h ("If there are no text alternates, the menu
// will be untouched", 0 items); and the UPP rule of docs/specs/carbon-core.md. Values the
// documents leave open (NSL's version, the error string format, which error each
// unavailable call returns) are the specification's decisions.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <Security/Security.h>
#include <Security/cssmkrapi.h>
#include <Security/cssmspi.h>
#include <Security/emmspi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int visited_calls;
static Boolean visited(const char *url, void *refcon)
{
    ++visited_calls;
    return true;
}

static OSErr active_calls;
static OSErr active(SRefCon refcon)
{
    ++active_calls;
    return noErr;
}

static int completions;
static OSErr completion_err;
static void completed(ICAHeader *header)
{
    ++completions;
    completion_err = header->err;
}

static int scsi_completions;
static void scsi_done(void *pb) { ++scsi_completions; }

static char tmp[900];

int main(void)
{
    const char *t = getenv("TMPDIR");
    snprintf(tmp, sizeof(tmp), "%s", t ? t : "/tmp/");

    NumVersion version = {9, 9, 9, 9};
    OSStatus err = HRGetHTMLRenderingLibVersion(&version);
    printf("hr version %d untouched %d\n", (int)err, version.majorRev == 9);
    HRReference hr = (HRReference)0x77;
    printf("hr new %d untouched %d\n", (int)HRNewReference(&hr, kHRRendererHTML32Type, NULL), hr == (HRReference)0x77);
    printf("hr new in window %d\n", (int)HRNewReferenceInWindow(&hr, kHRRendererHTML32Type, NULL));
    CFURLRef page = CFURLCreateWithString(NULL, CFSTR("file:///nowhere.html"), NULL);
    printf("hr go %d draw %d title %d dispose %d\n", (int)HRGoToCFURL(hr, page, true, true), (int)HRDraw(hr, NULL),
           (int)HRGetTitle(hr, NULL), (int)HRDisposeReference(hr));
    EventRecord event;
    memset(&event, 0, sizeof(event));
    HRScreenConfigurationChanged();
    printf("hr free memory %d is event %d\n", (int)HRFreeMemory(4096), (int)HRIsHREvent(&event));
    HRWasURLVisitedUPP visit = (NewHRWasURLVisitedUPP)(visited);
    HRRegisterWasURLVisitedUPP(visit, hr, NULL);
    HRUnregisterWasURLVisitedUPP(hr);
    printf("hr upp same %d invoke %d calls %d\n", visit == visited, (int)(InvokeHRWasURLVisitedUPP)("x", NULL, visit), visited_calls);
    (DisposeHRWasURLVisitedUPP)(visit);
    CFURLRef full = NULL;
    err = HRUtilCreateFullCFURL(CFSTR("http://example.com/dir/page.html"), CFSTR("../other.html#top"), &full);
    char text[1200] = "";
    if (full) CFStringGetCString(CFURLGetString(full), text, sizeof(text), kCFStringEncodingUTF8);
    printf("hr full cfurl %d %s\n", (int)err, text);
    Handle h = NewHandle(0);
    err = HRUtilCreateFullURL("http://example.com/a/b.html", "c.html", h);
    long size = GetHandleSize(h);
    printf("hr full url %d size %ld %s\n", (int)err, size, size > 0 ? *h : "");
    DisposeHandle(h);
    char path[1100];
    snprintf(path, sizeof(path), "%shr.txt", tmp);
    remove(path);
    CFURLRef dir = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)tmp, (CFIndex)strlen(tmp), true);
    CFStringRef root = dir ? CFURLGetString(dir) : CFSTR("file:///");
    FSRef ref;
    printf("hr fsref of a missing file %d\n", (int)HRUtilGetFSRefFromURL(root, CFSTR("hr.txt"), &ref));
    FILE *f = fopen(path, "w");
    fputs("hr", f);
    fclose(f);
    err = HRUtilGetFSRefFromURL(root, CFSTR("hr.txt"), &ref);
    CFURLRef back = NULL;
    OSStatus err2 = err == noErr ? HRUtilGetURLFromFSRef(&ref, &back) : err;
    text[0] = 0;
    if (back) CFStringGetCString(CFURLGetString(back), text, sizeof(text), kCFStringEncodingUTF8);
    size_t n = strlen(text);
    printf("hr fsref %d url back %d file url %d ends %d\n", (int)err, (int)err2, !strncmp(text, "file://", 7),
           n > 7 && !strcmp(text + n - 7, "/hr.txt"));

    printf("nsl version 0x%08x\n", (unsigned)NSLLibraryVersion());
    NSLClientRef client = 0x55;
    printf("nsl open %d untouched %d\n", (int)NSLOpenNavigationAPI(&client), client == 0x55);
    printf("nsl services list null %d\n", NSLMakeNewServicesList("http,ftp") == NULL);
    NSLError lookup = NSLStartServicesLookup(0, NULL, NULL, NULL);
    printf("nsl lookup %d context %u\n", (int)lookup.theErr, (unsigned)lookup.theContext);
    char encoded[64];
    UInt16 length = sizeof(encoded);
    Boolean changed = false;
    err = NSLHexEncodeText("Kevs G3/x", 9, encoded, &length, &changed);
    printf("nsl encode %d %.*s length %u changed %d\n", (int)err, err == noErr ? (int)length : 0, encoded, (unsigned)length, changed);
    char decoded[64];
    length = sizeof(decoded);
    err = NSLHexDecodeText("Kevs%20G3%2fx", 13, decoded, &length, &changed);
    printf("nsl decode %d %.*s length %u changed %d\n", (int)err, err == noErr ? (int)length : 0, decoded, (unsigned)length, changed);
    length = sizeof(decoded);
    changed = true;
    err = NSLHexDecodeText("plain", 5, decoded, &length, &changed);
    printf("nsl decode plain %d changed %d\n", (int)err, changed);
    length = 4;
    printf("nsl encode too small %d\n", (int)NSLHexEncodeText("a b c", 5, encoded, &length, &changed));
    char *service = NULL;
    UInt16 service_length = 0;
    char apple[] = "http://www.apple.com";
    err = NSLGetServiceFromURL(apple, &service, &service_length);
    printf("nsl service %d %.*s inside %d\n", (int)err, err == noErr ? (int)service_length : 0, service ? service : "",
           service == apple);
    char problem[256] = "?", solution[256] = "?";
    NSLError code = {kNSLNotInitialized, 0};
    err = NSLErrorToString(code, problem, solution);
    printf("nsl error string %d \"%s\" \"%s\"\n", (int)err, err == noErr ? problem : "", err == noErr ? solution : "");
    NSLError other = {paramErr, 0};
    printf("nsl error outside the range %d\n", (int)NSLErrorToString(other, problem, solution));
    char *chosen = (char *)0x9;
    printf("nsl get url %d cleared %d\n", (int)NSLStandardGetURL(NULL, NULL, NULL, NULL, "Web Servers,http", &chosen), chosen == NULL);
    NSLDialogOptions options;
    memset(&options, 0x5A, sizeof(options));
    err = NSLGetDefaultDialogOptions(&options);
    printf("nsl dialog options %d version %u flags %u title %u\n", (int)err, options.version, (unsigned)options.dialogOptionFlags,
           options.windowTitle[0]);
    printf("nsl free url %d\n", NSLFreeURL(NULL) == NULL);
    NSLClientNotifyUPP notify = (NewNSLClientNotifyUPP)((NSLClientNotifyProcPtr)0x1234);
    printf("nsl upp %d\n", notify == (NSLClientNotifyUPP)0x1234);

    printf("fontsync enabled %d match defaults 0x%08x\n", FNSEnabled(), (unsigned)FNSMatchDefaultsGet());
    FNSSysInfo info;
    memset(&info, 0x5A, sizeof(info));
    info.iSysInfoVersion = kFNSCurSysInfoVersion;
    FNSSysInfoGet(&info);
    printf("fontsync info features %u version %u\n", (unsigned)info.oFeatures, info.oFontSyncVersion);
    FNSFontReference fref = (FNSFontReference)0x66;
    FNSObjectVersion fversion = 0;
    printf("fontsync create %d untouched %d version %d profile version %d dispose %d\n",
           (int)FNSReferenceCreate(0, kFNSCurSysInfoVersion, &fref), fref == (FNSFontReference)0x66,
           (int)FNSReferenceGetVersion(NULL, &fversion), (int)FNSProfileGetVersion(NULL, &fversion),
           (int)FNSReferenceDispose(NULL));

    printf("la version 0x%08x\n", (unsigned)LALibraryVersion());
    UInt32 environments = 99;
    printf("la environments %d count %u\n", (int)LAGetEnvironmentList(0, &environments, NULL), (unsigned)environments);
    LAEnvironmentRef environment = NULL;
    LAContextRef context = NULL;
    printf("la environment %d context %d custom %d morphemes %d\n",
           (int)LAGetEnvironmentRef((ConstStr63Param) "\040kLAJapaneseKanaKanjiEnvironment", &environment),
           (int)LAOpenAnalysisContext(NULL, &context), (int)LACreateCustomEnvironment(NULL, (ConstStr63Param) "\001x", false, &environment),
           (int)LAGetMorphemes(NULL, NULL));

    ICAGetDeviceListPB list;
    memset(&list, 0, sizeof(list));
    err = ICAGetDeviceList(&list, NULL);
    printf("ica device list %d object %d header %d\n", (int)err, list.object != 0, (int)list.header.err);
    CFDictionaryRef properties = NULL;
    ICACopyObjectPropertyDictionaryPB copy;
    memset(&copy, 0, sizeof(copy));
    copy.object = list.object;
    copy.theDict = &properties;
    err = ICACopyObjectPropertyDictionary(&copy, NULL);
    CFArrayRef devices = properties ? CFDictionaryGetValue(properties, kICADevicesArrayKey) : NULL;
    printf("ica properties %d devices %d\n", (int)err,
           devices && CFGetTypeID(devices) == CFArrayGetTypeID() ? (int)CFArrayGetCount(devices) : -1);
    ICAOpenSessionPB open;
    memset(&open, 0, sizeof(open));
    open.deviceObject = 12345;
    err = ICAOpenSession(&open, NULL);
    printf("ica open session %d header %d session %u\n", (int)err, (int)open.header.err, (unsigned)open.sessionID);
    memset(&open, 0, sizeof(open));
    open.deviceObject = 12345;
    err = ICAOpenSession(&open, completed);
    printf("ica open now %d\n", completions);
    for (int k = 0; k < 20 && !completions; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
    printf("ica open async %d completions %d error %d\n", (int)err, completions, (int)completion_err);
    ICACloseSessionPB close;
    memset(&close, 0, sizeof(close));
    close.sessionID = 7;
    printf("ica close session %d\n", (int)ICACloseSession(&close, NULL));
    CFArrayRef images = NULL;
    ICAImportImagePB import;
    memset(&import, 0, sizeof(import));
    import.importedImages = &images;
    printf("ica import %d images %d\n", (int)ICAImportImage(&import, NULL), images == NULL);
    ICARegisterForEventNotificationPB events;
    memset(&events, 0, sizeof(events));
    events.objectOfInterest = list.object;
    printf("ica register %d browser %d\n", (int)ICARegisterForEventNotification(&events, NULL), (int)ICAShowDeviceBrowser(NULL));
    ICALoadDeviceModulePB load;
    memset(&load, 0, sizeof(load));
    printf("ica load module %d\n", (int)ICALoadDeviceModule(&load, NULL));
    ICAScannerOpenSessionPB scanner;
    memset(&scanner, 0, sizeof(scanner));
    scanner.object = 12345;
    printf("ica scanner open %d\n", (int)ICAScannerOpenSession(&scanner, NULL));

    CSSM_KR_POLICY_INFO_PTR policy = NULL;
    CSSM_GUID guid;
    memset(&guid, 0, sizeof(guid));
    printf("cssm key recovery 0x%08x spi load 0x%08x detach 0x%08x module manager 0x%08x\n",
           (unsigned)CSSM_KR_QueryPolicyInfo(0, 0, 0, 0, &policy), (unsigned)CSSM_SPI_ModuleLoad(&guid, &guid, NULL, NULL),
           (unsigned)CSSM_SPI_ModuleDetach(0), (unsigned)ModuleManagerAuthenticate(0, &guid, &guid, NULL));

    OSAActiveUPP act = (NewOSAActiveUPP)(active);
    printf("osa upp same %d invoke %d calls %d\n", act == active, (int)(InvokeOSAActiveUPP)(0, act), active_calls);
    (DisposeOSAActiveUPP)(act);
    OSAID script = 0x33;
    AEDesc name = {typeNull, NULL};
    printf("as get handler %d untouched %d set property %d\n", (int)ASGetHandler(NULL, 0, &name, &script), script == 0x33,
           (int)ASSetProperty(NULL, 0, &name, 0));

    SCSI_PB pb;
    memset(&pb, 0, sizeof(pb));
    pb.scsiPBLength = sizeof(pb);
    pb.scsiFunctionCode = SCSIBusInquiry;
    err = SCSIAction(&pb);
    printf("scsi %d result %d\n", (int)err, (int)pb.scsiResult);
    memset(&pb, 0, sizeof(pb));
    pb.scsiPBLength = sizeof(pb);
    pb.scsiFunctionCode = SCSIExecIO;
    pb.scsiCompletion = (NewSCSICallbackUPP)(scsi_done);
    err = SCSIAction(&pb);
    printf("scsi async %d result %d completions %d upp %d\n", (int)err, (int)pb.scsiResult, scsi_completions,
           pb.scsiCompletion == (SCSICallbackUPP)scsi_done);

    MenuRef menu = NULL;
    CreateNewMenu(200, 0, &menu);
    printf("ink alternates %d\n", (int)InkTextInsertAlternatesInMenu(NULL, menu, 0));
    return 0;
}
