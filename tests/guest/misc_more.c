// sdk: 10.6
// Leftover Carbon calls: printer output resolution, GetNextFOND
// across two resource files, and, headless under 32Silicon only, font collections (kept
// for the process), the dictionary service's range checks, Apple Help (no Help Viewer opens), the SecurityHI panels (cancelled,
// with the sheet forms sending kHICommandCancel to the target), the Font Panel's
// visibility and selection, and the old speech dictionary and phoneme calls with no speech
// channel. The first part's expected output is the host running the program natively
// (clang -arch arm64, which skips the second part); the second part's comes from the
// headers and docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static UInt32 last_command;

static OSStatus on_command(EventHandlerCallRef next, EventRef e, void *data)
{
    HICommand cmd;
    GetEventParameter(e, kEventParamDirectObject, typeHICommand, NULL, sizeof(cmd), NULL, &cmd);
    last_command = cmd.commandID;
    return noErr;
}

static short make_file(const char *dir, const char *name, const char *text)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    unlink(path);
    FSRef parent, file;
    FSPathMakeRef((const UInt8 *)dir, &parent, NULL);
    UniChar u[64];
    UniCharCount n = strlen(name);
    for (UniCharCount k = 0; k < n; ++k) u[k] = (UniChar)name[k];
    FSCreateResourceFile(&parent, n, u, kFSCatInfoNone, NULL, 0, NULL, &file, NULL);
    ResFileRefNum ref = -1;
    FSOpenResourceFile(&file, 0, NULL, fsRdWrPerm, &ref);
    Handle h = NewHandle((Size)strlen(text));
    memcpy(*h, text, strlen(text));
    AddResource(h, 'FOND', 300, (ConstStr255Param) "\0");
    UpdateResFile(ref);
    return ref;
}

static void put16(unsigned char *p, int v)
{
    p[0] = (unsigned char)(v >> 8);
    p[1] = (unsigned char)v;
}

static void put32(unsigned char *p, unsigned v)
{
    put16(p, (int)(v >> 16));
    put16(p + 2, (int)v);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    CFStringRef text = CFSTR("an apple a day");

    PMPrinter printer = NULL;
    PMPrintSettings settings = NULL;
    PMCreateGenericPrinter(&printer);
    PMCreatePrintSettings(&settings);
    PMResolution res = {0, 0}, want = {300, 600};
    printf("set resolution %d", (int)PMPrinterSetOutputResolution(printer, settings, &want));
    OSStatus err = PMPrinterGetOutputResolution(printer, settings, &res);
    printf(" get %d %g %g\n", (int)err, res.hRes, res.vRes);

    const char *tmp = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    char dir[1024];
    snprintf(dir, sizeof(dir), "%s", tmp);
    size_t len = strlen(dir);
    if (len > 1 && dir[len - 1] == '/') dir[len - 1] = 0;
    short a = make_file(dir, "fond_a.rsrc", "first");
    short b = make_file(dir, "fond_b.rsrc", "second");
    UseResFile(b);
    Handle top = GetResource('FOND', 300);
    Handle next = GetNextFOND(top);
    printf("fond top %d next %d", top ? (int)GetHandleSize(top) : -1, next ? (int)GetHandleSize(next) : -1);
    Handle none = next ? GetNextFOND(next) : NULL;
    printf(" after %d\n", none == NULL);
    CloseResFile(b);
    CloseResFile(a);
    char path[1024];
    snprintf(path, sizeof(path), "%s/fond_a.rsrc", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/fond_b.rsrc", dir);
    unlink(path);

    int alone = getenv("S32_HEADLESS") != NULL;
    printf("term past end %d definition past end %d\n", (int)DCSGetTermRangeInString(NULL, text, 99).location,
           DCSCopyTextDefinition(NULL, text, CFRangeMake(10, 20)) == NULL);
    FCFontDescriptorRef fd = FCFontDescriptorCreateWithName(CFSTR("Helvetica"), 12);
    printf("descriptor %d\n", fd != NULL);
    CFArrayRef names = FCCopyCollectionNames();
    printf("collections %d\n", names && CFArrayGetCount(names) > 0);
    printf("missing collection %d\n", FCCopyFontDescriptorsInCollection(CFSTR("S32 No Such Collection")) == NULL);
    printf("add collection %d again %d", (int)FCAddCollection(CFSTR("S32 Test"), 0), (int)FCAddCollection(CFSTR("S32 Test"), 0));
    printf(" add font %d", (int)FCAddFontDescriptorToCollection(fd, CFSTR("S32 Test")));
    CFArrayRef in = FCCopyFontDescriptorsInCollection(CFSTR("S32 Test"));
    printf(" fonts %d", in ? (int)CFArrayGetCount(in) : -1);
    names = FCCopyCollectionNames();
    printf(" listed %d", CFArrayContainsValue(names, CFRangeMake(0, CFArrayGetCount(names)), CFSTR("S32 Test")));
    printf(" remove font %d", (int)FCRemoveFontDescriptorFromCollection(fd, CFSTR("S32 Test")));
    in = FCCopyFontDescriptorsInCollection(CFSTR("S32 Test"));
    printf(" fonts %d", in ? (int)CFArrayGetCount(in) : -1);
    printf(" remove %d again %d\n", (int)FCRemoveCollection(CFSTR("S32 Test")), (int)FCRemoveCollection(CFSTR("S32 Test")));
    if (alone)
        printf("help %d %d %d %d\n", (int)AHGotoPage(NULL, NULL, NULL), (int)AHSearch(CFSTR("Book"), CFSTR("query")),
           (int)AHLookupAnchor(NULL, CFSTR("anchor")), (int)AHGotoMainTOC(kAHTOCTypeUser));
    CFURLRef missing = CFURLCreateWithFileSystemPath(NULL, CFSTR("/nonexistent/S32.app"), kCFURLPOSIXPathStyle, true);
    CFURLRef here = CFURLCreateWithFileSystemPath(NULL, CFStringCreateWithCString(NULL, dir, kCFStringEncodingUTF8),
                                                  kCFURLPOSIXPathStyle, true);
    printf("register missing %d here %d\n", (int)AHRegisterHelpBookWithURL(missing), (int)AHRegisterHelpBookWithURL(here));

    EventTypeSpec spec = {kEventClassCommand, kEventCommandProcess};
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(on_command), 1, &spec, NULL, NULL);
    if (alone) {
        CFArrayRef empty = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
        SecIdentityRef id = (SecIdentityRef)1;
        printf("choose %d id %d", (int)SecChooseIdentity(CFSTR("Pick"), empty, &id), id == NULL);
        printf(" sheet %d command %.4s\n", (int)SecChooseIdentityAsSheet(NULL, GetApplicationEventTarget(), CFSTR("Pick"), empty),
               (const char *)&(UInt32){CFSwapInt32HostToBig(last_command)});
        printf("bad choose %d\n", (int)SecChooseIdentity(NULL, NULL, &id));
    }

    printf("panel %d", FPIsFontPanelVisible());
    printf(" toggle %d %d", (int)FPShowHideFontPanel(), FPIsFontPanelVisible());
    printf(" toggle %d %d\n", (int)FPShowHideFontPanel(), FPIsFontPanelVisible());
    FontSelectionQDStyle qd;
    memset(&qd, 0, sizeof(qd));
    qd.instance.fontFamily = 0;
    qd.size = 12;
    printf("selection %d bad type %d\n", (int)SetFontInfoForSelection(kFontSelectionQDType, 1, &qd, NULL),
           (int)SetFontInfoForSelection('nope', 1, &qd, NULL));

    Handle phon = NewHandle(0);
    long n = -1;
    printf("phonemes %d\n", (int)TextToPhonemes(NULL, "hello", 5, phon, &n));
    unsigned char dict[128];
    memset(dict, 0, sizeof(dict));
    int at = 42;
    put32(dict + 4, 'dict');
    put32(dict + 8, 1);
    put32(dict + 38, 1);
    put16(dict + at + 2, 0x21);
    put16(dict + at + 4, 2);
    put16(dict + at + 6, 4 + 5);
    put16(dict + at + 8, 0x21);
    memcpy(dict + at + 10, "HELLO", 5);
    put16(dict + at + 16, 4 + 4);
    put16(dict + at + 18, 0x22);
    memcpy(dict + at + 20, "_h1E", 4);
    int entry = 6 + 10 + 8;
    put16(dict + at, entry);
    put32(dict, (unsigned)(at + entry));
    Handle good = NewHandle(at + entry);
    memcpy(*good, dict, (size_t)(at + entry));
    Handle bad = NewHandle(at + entry);
    memcpy(*bad, dict, (size_t)(at + entry));
    (*bad)[4] = 'x';
    printf("dictionary %d bad %d nil %d\n", (int)UseDictionary(NULL, good), (int)UseDictionary(NULL, bad),
           (int)UseDictionary(NULL, NULL));
    printf("identity %d\n", (int)CSIdentityGetPosixID(NULL));
    return 0;
}
