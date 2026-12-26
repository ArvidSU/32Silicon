// sdk: 10.6
// Navigation Services headless: creation, the event callback sequence, replies, filters, save
// dialogs, ask dialogs, sheets, NavCustomControl, the classic calls, and Apple event descriptor
// lists (docs/specs/carbon-text-browser.md, Phase 1, Correction 2). Panels are answered through
// S32_PANEL_ANSWERS, which the runtime reads at the moment each panel would be shown, so this test
// sets it before each call. Expected results come from documentation:
// - Navigation.h (10.6): kNavDefaultNavDlogOptions 0xE4; NavGetDefaultDialogCreationOptions; "The
//   default modality for all dialogs is kWindowModalityAppModal"; kNavCBCustomize "will continue to
//   send ... until the client leaves the customRect field unchanged"; kNavCBStart; kNavCBTerminate
//   "the last message sent, after the dialog has been hidden"; "A kNavCBPopupMenuSelect message is
//   also sent as the dialog opens"; kNavCBUserAction; kNavCtlSetSelection sends kNavCBSelectEntry
//   "once when the previous selection is deselected, and once when the new selection is made";
//   kNavCtlTerminate "the final user action is kNavUserActionNone"; the reply's selection ("For
//   NavCreatePutFileDialog, a list containing one item: the DIRECTORY", "When using the original
//   modal API, each descriptor will contain an FSSpec (typeFSS)", a folder's FSSpec "parID field
//   contains the directory ID"); NavDialogSetFilterTypeIdentifiers "only applicable for GetFile and
//   ChooseFile dialogs"; kNavPreserveSaveFileExtension "initially hidden"; NavCompleteSave; "Because
//   a NavDialogRef is an Objective-C object underneath, -release or CFRelease may be called on it";
//   NavDialogDispose "is safe to call from within a callback".
// - Navigation Services Reference (2006): creation errors ("You must have an event-handling function
//   in order to create modeless or window-modal (sheet) dialogs", window-modal needs "a valid window
//   reference in the parentWindow field", AskDiscardChanges "returns paramErr" without
//   saveFileName); "NavDialogRun shows the dialog and returns immediately" for sheets; "If the
//   dialog is terminated using ... kNavCtlTerminate ... kNavUserActionNone"; kNavCtlAccept "does not
//   act on this constant if there is no current selection"; NavServicesCanRun; NavCreatePreview.
// - Deprecation appendix: NavPutFile with kNavDontResolveAliases "returns a paramErr"; NavLoad and
//   NavUnload not needed on Mac OS X; NavAskSaveChanges and NavAskDiscardChanges results.
// - Navigation Services Programming Guide (2007): the user-canceled result of NavDialogRun ("the
//   user-canceled result code is not an error condition"); "The Documents folder for the user is the
//   default location"; "Nav Services creates the folder as specified by the user".
// - AEDataModel.h: AECreateList "Creates an empty descriptor list", AECountItems "the number of
//   descriptors", AEGetNthPtr; errAEDescNotFound -1701 (MacErrors.h).
// - Decisions in the specification: dialog errors (version, second run, NULL ask options); the
//   event order; ask dialogs send start, user action and terminate only; kNavCBRec window NULL;
//   S32_PANEL_ANSWERS grammar (paths, a|b, cancel, save, dontsave, discard, review); headless sheets
//   answered from a 0-second timer; NavLibraryVersion 0x02008000; ask dialogs' replies invalid.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum {
    F_NEGOTIATE = 1,
    F_ACCEPT_IN_START = 2,
    F_TERMINATE_IN_START = 4,
    F_SETSEL_IN_START = 8,
    F_BLOCK_FIRST_OPEN = 16,
    F_DISPOSE_IN_TERMINATE = 32,
};

static char dir[900];
static char logbuf[4096];
static int flags_, open_count, cbrec_checked;
static NavDialogRef current;
static OSStatus ctl_result = 1;
static char filtered[512];
static int reject_zzq, reject_all;

static void logw(const char *fmt, ...)
{
    char piece[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(piece, sizeof(piece), fmt, ap);
    va_end(ap);
    if (logbuf[0]) strncat(logbuf, " ", sizeof(logbuf) - strlen(logbuf) - 1);
    strncat(logbuf, piece, sizeof(logbuf) - strlen(logbuf) - 1);
}

static const char *take_log(void)
{
    static char out[4096];
    strcpy(out, logbuf[0] ? logbuf : "(none)");
    logbuf[0] = 0;
    return out;
}

static const char *fcc(OSType t)
{
    static char text[16];
    unsigned char c[4] = {(unsigned char)(t >> 24), (unsigned char)(t >> 16), (unsigned char)(t >> 8), (unsigned char)t};
    if (c[0] >= 32 && c[0] < 127 && c[1] >= 32 && c[1] < 127 && c[2] >= 32 && c[2] < 127 && c[3] >= 32 && c[3] < 127)
        snprintf(text, sizeof(text), "%c%c%c%c", c[0], c[1], c[2], c[3]);
    else
        snprintf(text, sizeof(text), "%lu", (unsigned long)t);
    return text;
}

static void base_name(const char *path, char *out, size_t size)
{
    size_t n = strlen(path);
    while (n > 1 && path[n - 1] == '/') n--;
    size_t start = n;
    while (start > 0 && path[start - 1] != '/') start--;
    snprintf(out, size, "%.*s", (int)(n - start), path + start);
}

static void ref_name(const FSRef *ref, char *out, size_t size)
{
    UInt8 path[1024];
    if (FSRefMakePath(ref, path, sizeof(path)) != noErr) {
        snprintf(out, size, "?");
        return;
    }
    base_name((const char *)path, out, size);
}

static int list_count(const AEDescList *list)
{
    long n = 0;
    if (!list || AECountItems(list, &n) != noErr) return -1;
    return (int)n;
}

static void list_names(const AEDescList *list, char *out, size_t size)
{
    int n = list_count(list);
    out[0] = 0;
    for (int i = 1; i <= n; i++) {
        FSRef ref;
        AEKeyword key;
        DescType type;
        Size actual = 0;
        char name[256];
        if (AEGetNthPtr(list, i, typeFSRef, &key, &type, &ref, sizeof(ref), &actual) != noErr) {
            strcpy(name, "?");
        } else {
            ref_name(&ref, name, sizeof(name));
        }
        if (out[0]) strncat(out, ",", size - strlen(out) - 1);
        strncat(out, name, size - strlen(out) - 1);
    }
    if (!out[0]) snprintf(out, size, "-");
}

static OSStatus make_ref(const char *name, FSRef *ref)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return FSPathMakeRef((const UInt8 *)path, ref, NULL);
}

static void make_list(const char *name, AEDescList *list)
{
    FSRef ref;
    AECreateList(NULL, 0, false, list);
    if (make_ref(name, &ref) == noErr) AEPutPtr(list, 0, typeFSRef, &ref, sizeof(ref));
}

static void answer(const char *text)
{
    if (text)
        setenv("S32_PANEL_ANSWERS", text, 1);
    else
        unsetenv("S32_PANEL_ANSWERS");
}

static void answer_paths(const char *names)
{
    char text[2048] = "";
    char copy[512];
    snprintf(copy, sizeof(copy), "%s", names);
    for (char *part = strtok(copy, "|"); part; part = strtok(NULL, "|")) {
        if (text[0]) strncat(text, "|", sizeof(text) - strlen(text) - 1);
        strncat(text, dir, sizeof(text) - strlen(text) - 1);
        strncat(text, "/", sizeof(text) - strlen(text) - 1);
        strncat(text, part, sizeof(text) - strlen(text) - 1);
    }
    answer(text);
}

static void evproc(NavEventCallbackMessage msg, NavCBRecPtr p, void *ud)
{
    (void)ud;
    switch (msg) {
    case kNavCBCustomize:
        if (flags_ & F_NEGOTIATE) {
            logw("customize %d %d %d %d", p->customRect.top, p->customRect.left, p->customRect.bottom,
                 p->customRect.right);
            if (p->customRect.bottom == 0) {
                p->customRect.bottom = 40;
                p->customRect.right = 200;
            }
        } else {
            logw("customize");
        }
        break;
    case kNavCBStart:
        logw("start");
        if (!cbrec_checked) {
            cbrec_checked = 1;
            printf("cbrec version %d context %d window %d itemhit %d action %d\n", p->version, p->context == current,
                   p->window == NULL, p->eventData.itemHit, (int)p->userAction);
        }
        if (flags_ & F_SETSEL_IN_START) {
            AEDescList list;
            make_list("a.txt", &list);
            ctl_result = NavCustomControl(p->context, kNavCtlSetSelection, &list);
            AEDisposeDesc(&list);
        }
        if (flags_ & F_ACCEPT_IN_START) ctl_result = NavCustomControl(p->context, kNavCtlAccept, NULL);
        if (flags_ & F_TERMINATE_IN_START) ctl_result = NavCustomControl(p->context, kNavCtlTerminate, NULL);
        break;
    case kNavCBPopupMenuSelect: {
        NavMenuItemSpec *item = (NavMenuItemSpec *)p->eventData.eventDataParms.param;
        logw("popup %s", item ? fcc(item->menuType) : "null");
        break;
    }
    case kNavCBSelectEntry:
        logw("select %d", list_count((AEDescList *)p->eventData.eventDataParms.param));
        break;
    case kNavCBOpenSelection:
        logw("open %d", list_count((AEDescList *)p->eventData.eventDataParms.param));
        if (flags_ & F_BLOCK_FIRST_OPEN) {
            NavActionState state = open_count++ == 0 ? kNavDontOpenState : kNavNormalState;
            NavCustomControl(p->context, kNavCtlSetActionState, &state);
        }
        break;
    case kNavCBAccept:
        logw("accept");
        break;
    case kNavCBCancel:
        logw("cancel");
        break;
    case kNavCBUserAction:
        logw("action %d", (int)p->userAction);
        break;
    case kNavCBTerminate:
        logw("terminate %d", (int)p->userAction);
        if (flags_ & F_DISPOSE_IN_TERMINATE) NavDialogDispose(p->context);
        break;
    case kNavCBEvent:
        logw("event");
        break;
    case kNavCBNewLocation:
        logw("newloc");
        break;
    default:
        logw("msg %ld", (long)msg);
        break;
    }
}

static Boolean filter(AEDesc *item, void *info, void *ud, NavFilterModes mode)
{
    NavFileOrFolderInfo *fi = (NavFileOrFolderInfo *)info;
    char name[256] = "?";
    (void)ud;
    if (item && item->descriptorType == typeFSRef) {
        FSRef ref;
        if (AEGetDescData(item, &ref, sizeof(ref)) == noErr) ref_name(&ref, name, sizeof(name));
    }
    char piece[300];
    snprintf(piece, sizeof(piece), "%s%s:%d:%d:%d", filtered[0] ? " " : "", name, fi ? fi->version : -1,
             fi ? fi->isFolder : -1, (int)mode);
    strncat(filtered, piece, sizeof(filtered) - strlen(filtered) - 1);
    if (reject_all) return false;
    if (reject_zzq && strstr(name, ".zzq")) return false;
    return true;
}

static void print_reply(const char *label, NavDialogRef d)
{
    NavReplyRecord r;
    char names[512] = "-";
    int n = -1;
    memset(&r, 0, sizeof(r));
    OSStatus e = NavDialogGetReply(d, &r);
    if (e == noErr) {
        n = list_count(&r.selection);
        list_names(&r.selection, names, sizeof(names));
    }
    printf("%s %d valid %d version %d count %d names %s replacing %d translate %d\n", label, (int)e, r.validRecord,
           r.version, n, names, r.replacing, r.translationNeeded);
    if (e == noErr) NavDisposeReply(&r);
}

static NavDialogCreationOptions options(void)
{
    NavDialogCreationOptions o;
    memset(&o, 0, sizeof(o));
    NavGetDefaultDialogCreationOptions(&o);
    return o;
}

static void write_file(const char *name, const char *text)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static int exists(const char *name)
{
    char path[1024];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return stat(path, &st) == 0;
}

static void get_file_run(const char *label, const char *answers, int extra_flags)
{
    NavDialogCreationOptions o = options();
    NavDialogRef d = NULL;
    flags_ = extra_flags;
    OSStatus e = NavCreateGetFileDialog(&o, NULL, evproc, NULL, filter, NULL, &d);
    current = d;
    if (answers) answer_paths(answers);
    OSStatus run = e == noErr ? NavDialogRun(d) : e;
    printf("%s run %d %s\n", label, (int)run, take_log());
    if (d) {
        printf("%s user action %d\n", label, (int)NavDialogGetUserAction(d));
        print_reply(label, d);
        NavDialogDispose(d);
    }
    flags_ = 0;
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    const char *home = getenv("HOME");
    char path[1024];
    snprintf(dir, sizeof(dir), "%s/navtest", tmp && tmp[0] ? tmp : "/tmp");
    size_t dl = strlen(dir);
    if (dl > 1 && dir[dl - 1] == '/') dir[dl - 1] = 0;
    for (char *s = strstr(dir, "//"); s; s = strstr(dir, "//")) memmove(s, s + 1, strlen(s));
    mkdir(dir, 0755);
    write_file("a.txt", "alpha\n");
    write_file("b.zzq", "beta\n");
    snprintf(path, sizeof(path), "%s/sub", dir);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/made", dir);
    rmdir(path);
    if (home) {
        snprintf(path, sizeof(path), "%s/Documents", home);
        mkdir(path, 0755);
    }
    answer(NULL);

    printf("canrun %d\n", NavServicesCanRun() ? 1 : 0);
    printf("version %08lx\n", (unsigned long)NavLibraryVersion());
    printf("load %d unload %d\n", (int)NavLoad(), (int)NavUnload());
    printf("upp %d\n", (NewNavEventUPP)(evproc) == evproc && (NewNavObjectFilterUPP)(filter) == filter);
    filtered[0] = 0;
    printf("invoke filter %d %s\n", (InvokeNavObjectFilterUPP)(NULL, NULL, NULL, 0, filter) ? 1 : 0, filtered);
    filtered[0] = 0;

    {
        NavReplyRecord r;
        memset(&r, 0, sizeof(r));
        printf("translate %d\n", (int)NavTranslateFile(&r, kNavTranslateInPlace));
        AEDesc object = {typeNull, NULL};
        FSRef ref;
        if (make_ref("a.txt", &ref) == noErr) AECreateDesc(typeFSRef, &ref, sizeof(ref), &object);
        printf("preview %d\n", (int)NavCreatePreview(&object, 'PICT', "x", 1));
        AEDisposeDesc(&object);
    }

    {
        AEDescList list = {typeNull, NULL};
        SInt32 v1 = 11, v2 = 22, out = 0;
        OSStatus e = AECreateList(NULL, 0, false, &list);
        OSStatus p1 = AEPutPtr(&list, 0, typeSInt32, &v1, sizeof(v1));
        OSStatus p2 = AEPutPtr(&list, 0, typeSInt32, &v2, sizeof(v2));
        AEKeyword key;
        DescType type;
        Size actual = 0;
        OSStatus g = AEGetNthPtr(&list, 2, typeSInt32, &key, &type, &out, sizeof(out), &actual);
        OSStatus past = AEGetNthPtr(&list, 3, typeSInt32, &key, &type, &out, sizeof(out), &actual);
        printf("ae create %d %s put %d %d count %d nth %d %ld size %ld past %d\n", (int)e, fcc(list.descriptorType),
               (int)p1, (int)p2, list_count(&list), (int)g, (long)out, (long)actual, (int)past);
        AEDisposeDesc(&list);
        printf("ae dispose %s %d\n", fcc(list.descriptorType), list.dataHandle == NULL);
    }

    NavDialogCreationOptions o;
    memset(&o, 0x55, sizeof(o));
    OSStatus e = NavGetDefaultDialogCreationOptions(&o);
    printf("defaults %d version %d flags %lx location %d %d strings %d modality %ld parent %d\n", (int)e, o.version,
           (unsigned long)o.optionFlags, o.location.h, o.location.v,
           !o.clientName && !o.windowTitle && !o.actionButtonLabel && !o.cancelButtonLabel && !o.saveFileName &&
               !o.message && !o.popupExtension,
           (long)o.modality, o.parentWindow == NULL);
    printf("defaults null %d\n", (int)NavGetDefaultDialogCreationOptions(NULL));

    NavDialogOptions co;
    memset(&co, 0x55, sizeof(co));
    e = NavGetDefaultDialogOptions(&co);
    printf("classic defaults %d version %d flags %lx location %d %d strings %d %d %d %d %d %d\n", (int)e, co.version,
           (unsigned long)co.dialogOptionFlags, co.location.h, co.location.v, co.clientName[0], co.windowTitle[0],
           co.actionButtonLabel[0], co.cancelButtonLabel[0], co.savedFileName[0], co.message[0]);

    {
        NavDialogRef d = NULL;
        NavDialogCreationOptions bad = options();
        OSStatus e1 = NavCreateGetFileDialog(&bad, NULL, evproc, NULL, NULL, NULL, NULL);
        bad.version = 1;
        OSStatus e2 = NavCreateGetFileDialog(&bad, NULL, evproc, NULL, NULL, NULL, &d);
        bad = options();
        bad.modality = kWindowModalityWindowModal;
        OSStatus e3 = NavCreateGetFileDialog(&bad, NULL, evproc, NULL, NULL, NULL, &d);
        bad = options();
        bad.modality = kWindowModalityNone;
        OSStatus e4 = NavCreateGetFileDialog(&bad, NULL, NULL, NULL, NULL, NULL, &d);
        bad = options();
        OSStatus e5 = NavCreateAskDiscardChangesDialog(&bad, evproc, NULL, &d);
        OSStatus e6 = NavCreateAskSaveChangesDialog(NULL, kNavSaveChangesClosingDocument, evproc, NULL, &d);
        printf("create errors %d %d %d %d %d %d\n", (int)e1, (int)e2, (int)e3, (int)e4, (int)e5, (int)e6);
    }

    {
        NavDialogCreationOptions co2 = options();
        NavDialogRef d = NULL;
        e = NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        printf("getfile create %d %d\n", (int)e, d != NULL);
        if (d) {
            CFIndex r1 = CFGetRetainCount(d);
            CFRetain(d);
            CFIndex r2 = CFGetRetainCount(d);
            CFRelease(d);
            printf("retain %ld %ld %ld\n", (long)r1, (long)r2, (long)CFGetRetainCount(d));
            printf("window null %d action %d\n", NavDialogGetWindow(d) == NULL, (int)NavDialogGetUserAction(d));
            NavReplyRecord r;
            memset(&r, 0, sizeof(r));
            printf("reply before run %d\n", (int)NavDialogGetReply(d, &r));
            printf("save name on getfile %d %d\n", NavDialogGetSaveFileName(d) == NULL,
                   (int)NavDialogSetSaveFileName(d, CFSTR("x.txt")));
            AEDesc loc = {typeNull, NULL};
            char name[256] = "?";
            e = NavCustomControl(d, kNavCtlGetLocation, &loc);
            if (e == noErr && loc.descriptorType == typeFSRef) {
                FSRef ref;
                AEGetDescData(&loc, &ref, sizeof(ref));
                ref_name(&ref, name, sizeof(name));
            }
            printf("default location %d %s %s\n", (int)e, fcc(loc.descriptorType), name);
            AEDisposeDesc(&loc);
            printf("accept before run %d\n", (int)NavCustomControl(d, kNavCtlAccept, NULL));
            Boolean showing = true;
            printf("preview before run %d %d\n", (int)NavCustomControl(d, kNavCtlIsPreviewShowing, &showing),
                   showing);
            current = d;
            answer_paths("a.txt");
            OSStatus run = NavDialogRun(d);
            printf("getfile run %d %s\n", (int)run, take_log());
            printf("getfile user action %d\n", (int)NavDialogGetUserAction(d));
            print_reply("getfile reply", d);
            printf("run again %d\n", (int)NavDialogRun(d));
            NavDialogDispose(d);
        }
    }

    get_file_run("cancel", NULL, 0);
    answer("cancel");
    get_file_run("cancel word", NULL, 0);
    get_file_run("multiple", "a.txt|b.zzq", 0);

    reject_zzq = 1;
    filtered[0] = 0;
    get_file_run("filtered", "a.txt|b.zzq", 0);
    printf("filter calls %s\n", filtered[0] ? filtered : "(none)");
    reject_zzq = 0;
    reject_all = 1;
    filtered[0] = 0;
    get_file_run("all rejected", "b.zzq", 0);
    reject_all = 0;
    filtered[0] = 0;

    {
        NavDialogCreationOptions co2 = options();
        NavDialogRef d = NULL;
        NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        CFStringRef utis[1] = {CFSTR("public.plain-text")};
        CFArrayRef array = CFArrayCreate(NULL, (const void **)utis, 1, &kCFTypeArrayCallBacks);
        printf("uti set %d\n", (int)NavDialogSetFilterTypeIdentifiers(d, array));
        current = d;
        answer_paths("a.txt|b.zzq");
        printf("uti run %d %s\n", (int)NavDialogRun(d), take_log());
        print_reply("uti reply", d);
        NavDialogDispose(d);
        NavDialogRef put = NULL;
        co2 = options();
        NavCreatePutFileDialog(&co2, 'TEXT', 'ttxt', evproc, NULL, &put);
        printf("uti on putfile %d\n", (int)NavDialogSetFilterTypeIdentifiers(put, array));
        if (put) NavDialogDispose(put);
        CFRelease(array);
    }

    {
        NavDialogCreationOptions co2 = options();
        NavDialogRef d = NULL;
        NavCreateChooseFolderDialog(&co2, evproc, NULL, NULL, &d);
        current = d;
        answer_paths("sub");
        printf("folder run %d %s\n", (int)(d ? NavDialogRun(d) : -1), take_log());
        if (d) {
            printf("folder user action %d\n", (int)NavDialogGetUserAction(d));
            print_reply("folder reply", d);
            NavDialogDispose(d);
        }
        d = NULL;
        NavCreateChooseFolderDialog(&co2, evproc, NULL, NULL, &d);
        answer_paths("a.txt");
        printf("folder file run %d %s\n", (int)(d ? NavDialogRun(d) : -1), take_log());
        if (d) NavDialogDispose(d);
    }

    {
        NavDialogCreationOptions co2 = options();
        co2.saveFileName = CFSTR("new.txt");
        NavDialogRef d = NULL;
        e = NavCreatePutFileDialog(&co2, 'TEXT', 'ttxt', evproc, NULL, &d);
        CFStringRef name = d ? NavDialogGetSaveFileName(d) : NULL;
        char text[256] = "(null)";
        if (name) CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
        printf("put create %d name %s hidden %d\n", (int)e, text, d ? NavDialogGetSaveFileExtensionHidden(d) : -1);
        if (d) {
            printf("put set name %d\n", (int)NavDialogSetSaveFileName(d, CFSTR("other.txt")));
            current = d;
            answer_paths("out.txt");
            printf("put run %d %s\n", (int)NavDialogRun(d), take_log());
            printf("put user action %d\n", (int)NavDialogGetUserAction(d));
            NavReplyRecord r;
            memset(&r, 0, sizeof(r));
            e = NavDialogGetReply(d, &r);
            char names[256] = "-";
            text[0] = 0;
            if (e == noErr) {
                list_names(&r.selection, names, sizeof(names));
                if (r.saveFileName) CFStringGetCString(r.saveFileName, text, sizeof(text), kCFStringEncodingUTF8);
            }
            printf("put reply %d valid %d count %d names %s file %s replacing %d hidden %d\n", (int)e, r.validRecord,
                   list_count(&r.selection), names, text, r.replacing, r.saveFileExtensionHidden);
            printf("complete save %d\n", (int)NavCompleteSave(&r, kNavTranslateInPlace));
            OSStatus disposed = NavDisposeReply(&r);
            printf("dispose reply %d %s %d\n", (int)disposed, fcc(r.selection.descriptorType), r.saveFileName == NULL);
            NavDialogDispose(d);
        }
        d = NULL;
        co2 = options();
        NavCreatePutFileDialog(&co2, 'TEXT', 'ttxt', evproc, NULL, &d);
        if (d) {
            current = d;
            answer_paths("a.txt");
            NavDialogRun(d);
            take_log();
            NavReplyRecord r;
            memset(&r, 0, sizeof(r));
            NavDialogGetReply(d, &r);
            printf("put existing replacing %d\n", r.replacing);
            NavDisposeReply(&r);
            NavDialogDispose(d);
        }
        d = NULL;
        co2 = options();
        co2.optionFlags |= kNavPreserveSaveFileExtension;
        co2.saveFileName = CFSTR("doc.txt");
        NavCreatePutFileDialog(&co2, 'TEXT', 'ttxt', evproc, NULL, &d);
        if (d) {
            int h1 = NavDialogGetSaveFileExtensionHidden(d);
            NavDialogSetSaveFileExtensionHidden(d, false);
            int h2 = NavDialogGetSaveFileExtensionHidden(d);
            NavDialogSetSaveFileExtensionHidden(d, true);
            NavDialogSetSaveFileName(d, CFSTR("plain"));
            int h3 = NavDialogGetSaveFileExtensionHidden(d);
            NavDialogSetSaveFileName(d, CFSTR("doc.txt"));
            printf("extension hidden %d %d %d\n", h1, h2, h3);
            current = d;
            answer("ok");
            NavDialogRun(d);
            take_log();
            NavReplyRecord r;
            memset(&r, 0, sizeof(r));
            NavDialogGetReply(d, &r);
            text[0] = 0;
            if (r.saveFileName) CFStringGetCString(r.saveFileName, text, sizeof(text), kCFStringEncodingUTF8);
            char names[256] = "-";
            list_names(&r.selection, names, sizeof(names));
            printf("put ok reply valid %d names %s file %s hidden %d\n", r.validRecord, names, text,
                   r.saveFileExtensionHidden);
            NavDisposeReply(&r);
            NavDialogDispose(d);
        }
        d = NULL;
        co2 = options();
        NavCreatePutFileDialog(&co2, 'TEXT', 'ttxt', evproc, NULL, &d);
        if (d) {
            current = d;
            answer("cancel");
            printf("put cancel run %d %s\n", (int)NavDialogRun(d), take_log());
            NavReplyRecord r;
            memset(&r, 0, sizeof(r));
            NavDialogGetReply(d, &r);
            printf("complete invalid %d\n", (int)NavCompleteSave(&r, kNavTranslateInPlace));
            NavDisposeReply(&r);
            NavDialogDispose(d);
        }
    }

    {
        NavDialogCreationOptions co2 = options();
        NavDialogRef d = NULL;
        NavCreateNewFolderDialog(&co2, evproc, NULL, &d);
        if (d) {
            current = d;
            answer_paths("made");
            printf("newfolder run %d %s\n", (int)NavDialogRun(d), take_log());
            printf("newfolder exists %d\n", exists("made"));
            print_reply("newfolder reply", d);
            NavDialogDispose(d);
        } else {
            printf("newfolder create failed\n");
        }
    }

    {
        const char *words[3] = {"save", "dontsave", "cancel"};
        for (int i = 0; i < 3; i++) {
            NavDialogCreationOptions co2 = options();
            co2.saveFileName = CFSTR("Doc");
            NavDialogRef d = NULL;
            e = NavCreateAskSaveChangesDialog(&co2, kNavSaveChangesClosingDocument, evproc, NULL, &d);
            if (!d) {
                printf("ask save create %d\n", (int)e);
                continue;
            }
            current = d;
            answer(words[i]);
            OSStatus run = NavDialogRun(d);
            printf("ask save %s run %d %s action %d\n", words[i], (int)run, take_log(),
                   (int)NavDialogGetUserAction(d));
            if (i == 0) print_reply("ask save reply", d);
            NavDialogDispose(d);
        }
        NavDialogCreationOptions co2 = options();
        co2.saveFileName = CFSTR("Doc");
        NavDialogRef d = NULL;
        NavCreateAskDiscardChangesDialog(&co2, evproc, NULL, &d);
        if (d) {
            current = d;
            answer("discard");
            OSStatus run = NavDialogRun(d);
            printf("ask discard run %d %s action %d\n", (int)run, take_log(), (int)NavDialogGetUserAction(d));
            NavDialogDispose(d);
        }
        const char *review[2] = {"review", "discard"};
        for (int i = 0; i < 2; i++) {
            co2 = options();
            d = NULL;
            NavCreateAskReviewDocumentsDialog(&co2, 2, evproc, NULL, &d);
            if (!d) continue;
            current = d;
            answer(review[i]);
            OSStatus run = NavDialogRun(d);
            printf("ask review %s run %d %s action %d\n", review[i], (int)run, take_log(),
                   (int)NavDialogGetUserAction(d));
            NavDialogDispose(d);
        }
    }

    {
        NavDialogCreationOptions co2 = options();
        NavDialogRef d = NULL;
        flags_ = F_NEGOTIATE;
        NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        current = d;
        answer("cancel");
        if (d) {
            printf("negotiate run %d %s\n", (int)NavDialogRun(d), take_log());
            NavDialogDispose(d);
        }
        flags_ = 0;
    }

    {
        NavDialogCreationOptions co2 = options();
        NavDialogRef d = NULL;
        NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        current = d;
        flags_ = F_SETSEL_IN_START | F_ACCEPT_IN_START;
        answer("cancel");
        if (d) {
            OSStatus run = NavDialogRun(d);
            printf("control accept run %d %s result %d\n", (int)run, take_log(), (int)ctl_result);
            print_reply("control accept reply", d);
            const char *left = getenv("S32_PANEL_ANSWERS");
            printf("control accept answers %s\n", left ? left : "(none)");
            NavDialogDispose(d);
        }
        flags_ = 0;
        ctl_result = 1;
        d = NULL;
        NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        current = d;
        flags_ = F_TERMINATE_IN_START;
        answer(NULL);
        if (d) {
            OSStatus run = NavDialogRun(d);
            printf("control terminate run %d %s result %d action %d\n", (int)run, take_log(), (int)ctl_result,
                   (int)NavDialogGetUserAction(d));
            print_reply("control terminate reply", d);
            NavDialogDispose(d);
        }
        flags_ = 0;
        ctl_result = 1;
        d = NULL;
        NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        current = d;
        flags_ = F_ACCEPT_IN_START;
        answer("cancel");
        if (d) {
            OSStatus run = NavDialogRun(d);
            printf("control accept empty run %d %s result %d\n", (int)run, take_log(), (int)ctl_result);
            NavDialogDispose(d);
        }
        flags_ = 0;
        d = NULL;
        NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        current = d;
        flags_ = F_BLOCK_FIRST_OPEN;
        open_count = 0;
        {
            char text[2048];
            snprintf(text, sizeof(text), "%s/a.txt;%s/b.zzq", dir, dir);
            answer(text);
        }
        if (d) {
            OSStatus run = NavDialogRun(d);
            printf("blocked open run %d %s\n", (int)run, take_log());
            print_reply("blocked open reply", d);
            NavDialogDispose(d);
        }
        flags_ = 0;
        d = NULL;
        NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        if (d) {
            current = d;
            answer("cancel");
            int unknown = 0;
            printf("unknown selector %d\n", (int)NavCustomControl(d, (NavCustomControlMessage)99, &unknown));
            NavDialogRun(d);
            take_log();
            printf("after end %d\n", (int)NavCustomControl(d, kNavCtlAccept, NULL));
            NavDialogDispose(d);
        }
        d = NULL;
        NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        if (d) {
            current = d;
            flags_ = F_DISPOSE_IN_TERMINATE;
            answer("cancel");
            OSStatus run = NavDialogRun(d);
            printf("dispose in callback run %d %s\n", (int)run, take_log());
            flags_ = 0;
        }
    }

    {
        WindowRef parent = NULL;
        Rect r;
        SetRect(&r, 100, 100, 500, 400);
        CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &parent);
        NavDialogCreationOptions co2 = options();
        co2.modality = kWindowModalityWindowModal;
        co2.parentWindow = parent;
        NavDialogRef d = NULL;
        e = NavCreateGetFileDialog(&co2, NULL, evproc, NULL, NULL, NULL, &d);
        printf("sheet create %d %d\n", (int)e, d != NULL);
        if (d) {
            current = d;
            answer_paths("a.txt");
            OSStatus run = NavDialogRun(d);
            printf("sheet run %d %s action %d\n", (int)run, take_log(), (int)NavDialogGetUserAction(d));
            RunCurrentEventLoop(0.2);
            printf("sheet loop %s action %d\n", take_log(), (int)NavDialogGetUserAction(d));
            print_reply("sheet reply", d);
            NavDialogDispose(d);
        }
        if (parent) DisposeWindow(parent);
    }

    {
        NavReplyRecord r;
        memset(&r, 0, sizeof(r));
        answer_paths("a.txt");
        e = NavGetFile(NULL, &r, NULL, evproc, NULL, NULL, NULL, NULL);
        AEKeyword key;
        DescType type = 0;
        FSSpec spec;
        Size actual = 0;
        memset(&spec, 0, sizeof(spec));
        OSStatus g = e == noErr ? AEGetNthPtr(&r.selection, 1, typeWildCard, &key, &type, &spec, sizeof(spec), &actual)
                                : e;
        printf("classic getfile %d %s count %d type %s name %.*s\n", (int)e, take_log(), list_count(&r.selection),
               g == noErr ? fcc(type) : "-", spec.name[0], (const char *)spec.name + 1);
        if (e == noErr) NavDisposeReply(&r);

        memset(&r, 0, sizeof(r));
        answer_paths("sub");
        e = NavChooseFolder(NULL, &r, NULL, evproc, NULL, NULL);
        memset(&spec, 0, sizeof(spec));
        type = 0;
        g = e == noErr ? AEGetNthPtr(&r.selection, 1, typeFSS, &key, &type, &spec, sizeof(spec), &actual) : e;
        char name[256] = "-";
        FSRef ref;
        if (g == noErr && FSpMakeFSRef(&spec, &ref) == noErr) ref_name(&ref, name, sizeof(name));
        printf("classic folder %d %s type %s namelen %d folder %s\n", (int)e, take_log(), g == noErr ? fcc(type) : "-",
               spec.name[0], name);
        if (e == noErr) NavDisposeReply(&r);

        memset(&r, 0, sizeof(r));
        answer("cancel");
        e = NavGetFile(NULL, &r, NULL, evproc, NULL, NULL, NULL, NULL);
        printf("classic cancel %d %s valid %d\n", (int)e, take_log(), r.validRecord);
        if (e == noErr || e == userCanceledErr) NavDisposeReply(&r);

        NavDialogOptions co2;
        memset(&co2, 0, sizeof(co2));
        NavGetDefaultDialogOptions(&co2);
        co2.dialogOptionFlags |= kNavDontResolveAliases;
        memset(&r, 0, sizeof(r));
        answer(NULL);
        printf("classic put no resolve %d %s\n", (int)NavPutFile(NULL, &r, &co2, evproc, 'TEXT', 'ttxt', NULL),
               take_log());

        NavGetDefaultDialogOptions(&co2);
        co2.savedFileName[0] = 11;
        memcpy(co2.savedFileName + 1, "classic.txt", 11);
        memset(&r, 0, sizeof(r));
        answer_paths("classic.txt");
        e = NavPutFile(NULL, &r, &co2, evproc, 'TEXT', 'ttxt', NULL);
        memset(&spec, 0, sizeof(spec));
        type = 0;
        g = e == noErr ? AEGetNthPtr(&r.selection, 1, typeFSS, &key, &type, &spec, sizeof(spec), &actual) : e;
        printf("classic put %d %s type %s name %.*s file %d\n", (int)e, take_log(), g == noErr ? fcc(type) : "-",
               spec.name[0], (const char *)spec.name + 1, r.saveFileName == NULL);
        if (e == noErr) NavDisposeReply(&r);

        NavAskSaveChangesResult save = 0;
        answer("dontsave");
        e = NavAskSaveChanges(NULL, kNavSaveChangesClosingDocument, &save, evproc, NULL);
        printf("classic ask save %d %s result %d\n", (int)e, take_log(), (int)save);
        NavAskDiscardChangesResult discard = 0;
        answer("cancel");
        e = NavAskDiscardChanges(NULL, &discard, evproc, NULL);
        printf("classic ask discard %d %s result %d\n", (int)e, take_log(), (int)discard);
    }

    const char *left = getenv("S32_PANEL_ANSWERS");
    printf("answers left %s\n", left && left[0] ? left : "(none)");
    return 0;
}
