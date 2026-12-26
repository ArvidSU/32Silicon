// sdk: 10.6
// The Text Services Manager, TSMTE, text input sources and HITextUtils (docs/specs/carbon-dialogs.md,
// Phase 4). Expected results come from documentation only:
// - Text Services Manager Reference (Carbon): NewTSMDocument ("If NewTSMDocument fails to create a
//   new TSM document, it returns an error and sets idocID to NULL"; "turns on the
//   kTSMDocumentUnicodeInputWindowPropertyTag implicitly for TSMDocuments of interface type
//   kUnicodeDocumentInterfaceType"); TSMGetDocumentProperty (value-independent properties: "If the
//   function TSMGetDocumentProperty returns noErr ... it indicated the property is present"; "Pass
//   ... 0 for the bufferSize parameter ... to obtain the size"); UseInputWindow ("If you pass NULL
//   for the idocID parameter, the useWindow parameter affects all your application's TSM documents,
//   including documents you create after making this call"); TSMGetActiveDocument; SendTextInputEvent
//   ("returns noErr if the event is successfully handled").
// - TextServices.h: the property tags ('refc' "initially contains the Refcon value passed to
//   NewTSMDocument"; 'uswm' "indicates that the TSMDocument should use TSM's floating input
//   window"); MacErrors.h: tsmInvalidDocIDErr -2505, tsmDocNotActiveErr -2507,
//   tsmTSNotOpenErr -2514, tsmUnsupportedTypeErr -2518, tsmDefaultIsNotInputMethodErr -2524 ("Current
//   Input source is KCHR or uchr, not Input Method (GetDefaultInputMethod)"), tsmDocPropertyNotFoundErr
//   -2528, tsmDocPropertyBufferTooSmallErr -2529, badComponentInstance 0x80008001.
// - TSMTE.h: "Use kTSMTESignature for the dialog refCon, and use the accessors below"; Technote TE27,
//   "Inline Input for TextEdit with TSMTE": "If you pass kTSMTEInterfaceType to NewTSMDocument, the
//   refCon argument ... you should pass in the address of a variable of type TSMTERecHandle. TSMTE
//   allocates a data structure of type TSMTERec and assigns a handle to it to your variable"; "The
//   textH field has to be set" by the application.
// - TextInputSources.h: TISInputSourceGetTypeID ("for comparison with the result of CFGetTypeID()"),
//   TISCopyCurrentKeyboardInputSource, TISGetInputSourceProperty (kTISPropertyInputSourceID is a
//   CFString), TISCreateInputSourceList.
// - HITextUtils.h: GetTextAndEncodingFromCFString ("a string containing only Unicode characters that
//   are present in the MacRoman one-byte encoding will be translated to MacRoman ... A string
//   containing Unicode characters that are present in the MacJapanese two-byte encoding will be
//   translated to MacJapanese (Shift-JIS)"). Real macOS tries the one-byte encodings first.
// - Decisions of docs/specs/carbon-dialogs.md are marked "(decision)".
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_dialogs_check.h"

static int text_events;
static pascal OSStatus text_handler(EventHandlerCallRef call, EventRef e, void *data)
{
    (void)call;
    (void)data;
    if (GetEventClass(e) == kEventClassTextInput && GetEventKind(e) == kEventTextInputUnicodeForKeyEvent) {
        ++text_events;
        return noErr;
    }
    return eventNotHandledErr;
}

static OSStatus has(TSMDocumentID doc, OSType tag)
{
    UInt32 size = 0;
    return TSMGetDocumentProperty(doc, tag, 0, &size, NULL);
}

static int send_text(void)
{
    EventRef e = NULL;
    UniChar u = 'A';
    CreateEvent(NULL, kEventClassTextInput, kEventTextInputUnicodeText, GetCurrentEventTime(), 0, &e);
    SetEventParameter(e, kEventParamTextInputSendText, typeUnicodeText, sizeof(u), &u);
    OSStatus err = SendTextInputEvent(e);
    ReleaseEvent(e);
    return (int)err;
}

int main(void)
{
    InterfaceTypeList unicode = {kUnicodeDocumentInterfaceType};
    TSMDocumentID doc = NULL;
    OSErr err = NewTSMDocument(1, unicode, &doc, 0x1234);
    printf("NewTSMDocument %d, document %d\n", (int)err, doc != NULL);
    printf("unicode property %d, text service property %d, unicode input window property %d\n",
           (int)has(doc, kTSMDocumentUnicodePropertyTag), (int)has(doc, kTSMDocumentTextServicePropertyTag),
           (int)has(doc, kTSMDocumentUnicodeInputWindowPropertyTag));
    SRefCon refcon = 0;
    UInt32 actual = 0;
    OSStatus perr = TSMGetDocumentProperty(doc, kTSMDocumentRefconPropertyTag, sizeof(refcon), &actual, &refcon);
    printf("refcon property %d: size %lu value %lx\n", (int)perr, (unsigned long)actual, (unsigned long)refcon);
    SRefCon other = 0x5678;
    TSMSetDocumentProperty(doc, kTSMDocumentRefconPropertyTag, sizeof(other), &other);
    refcon = 0;
    TSMGetDocumentProperty(doc, kTSMDocumentRefconPropertyTag, sizeof(refcon), &actual, &refcon);
    printf("set refcon property: %lx\n", (unsigned long)refcon);
    char data[8] = "abcdefg";
    perr = TSMSetDocumentProperty(doc, 'S32t', 8, data);
    actual = 0;
    char small[4];
    OSStatus gerr = TSMGetDocumentProperty(doc, 'S32t', 4, &actual, small);
    printf("custom property set %d, a buffer of 4 bytes gets %d: \"%.4s\" of size %lu, one of 0 bytes %d\n", (int)perr,
           (int)gerr, small, (unsigned long)actual, (int)TSMGetDocumentProperty(doc, 'S32t', 0, NULL, small));
    char back[8] = "";
    gerr = TSMGetDocumentProperty(doc, 'S32t', 8, &actual, back);
    printf("get %d \"%s\"\n", (int)gerr, back);
    printf("remove %d, then %d\n", (int)TSMRemoveDocumentProperty(doc, 'S32t'), (int)has(doc, 'S32t'));

    printf("no active document at first %d\n", TSMGetActiveDocument() == NULL);
    printf("FixTSMDocument while inactive %d\n", (int)FixTSMDocument(doc));
    printf("ActivateTSMDocument %d, active %d\n", (int)ActivateTSMDocument(doc), TSMGetActiveDocument() == doc);
    printf("FixTSMDocument while active %d\n", (int)FixTSMDocument(doc));
    printf("DeactivateTSMDocument %d, none active %d, again %d\n", (int)DeactivateTSMDocument(doc),
           TSMGetActiveDocument() == NULL, (int)DeactivateTSMDocument(doc));
    printf("UseInputWindow %d, floating window property %d\n", (int)UseInputWindow(doc, true),
           (int)has(doc, kTSMDocumentUseFloatingWindowPropertyTag));
    UseInputWindow(doc, false);
    printf("UseInputWindow false removes it %d\n", (int)has(doc, kTSMDocumentUseFloatingWindowPropertyTag));
    UseInputWindow(NULL, true);
    TSMDocumentID later = NULL;
    NewTSMDocument(1, unicode, &later, 0);
    printf("UseInputWindow(NULL) leaves the property of later documents alone %d\n", (int)has(later, kTSMDocumentUseFloatingWindowPropertyTag));
    UseInputWindow(NULL, false);
    if (later) DeleteTSMDocument(later);

    InterfaceTypeList unknown = {'xxxx'};
    TSMDocumentID bad = (TSMDocumentID)1;
    err = NewTSMDocument(1, unknown, &bad, 0);
    printf("unknown interface type %d, document NULL %d\n", (int)err, bad == NULL);
    InterfaceTypeList te_type = {kTSMTEDocumentInterfaceType};
    TSMDocumentID tedoc = NULL;
    TSMTERecHandle terec = NULL;
    err = NewTSMDocument(1, te_type, &tedoc, (SRefCon)&terec);
    printf("TSMTE document %d, TSMTE property %d, TSMTERec made %d, textH NULL %d\n", (int)err,
           (int)has(tedoc, kTSMDocumentTSMTEPropertyTag), terec != NULL, terec && (**terec).textH == NULL);

    ActivateTSMDocument(doc);
    printf("DeleteTSMDocument of the active document %d, none active (decision) %d\n", (int)DeleteTSMDocument(doc),
           TSMGetActiveDocument() == NULL);
    printf("a deleted document is invalid %d\n", (int)ActivateTSMDocument(doc));

    EventTypeSpec spec = {kEventClassTextInput, kEventTextInputUnicodeForKeyEvent};
    EventHandlerRef handler = NULL;
    InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(text_handler), 1, &spec, NULL, &handler);
    int serr = send_text();
    printf("SendTextInputEvent without an active document %d, handled %d\n", serr, text_events);
    TSMDocumentID input = NULL;
    NewTSMDocument(1, unicode, &input, 0);
    ActivateTSMDocument(input);
    serr = send_text();
    printf("SendTextInputEvent with one %d, handled %d\n", serr, text_events);
    DeactivateTSMDocument(input);
    DeleteTSMDocument(input);
    RemoveEventHandler(handler);

    Rect bounds = {100, 100, 200, 300};
    Handle ditl = NewHandleClear(2);
    *(SInt16 *)*ditl = -1;
    DialogRef plain = NewDialog(NULL, &bounds, cc_pstr("Plain"), false, kWindowModalDialogProc, (WindowRef)-1, false, 0, ditl);
    printf("ordinary dialog: IsTSMTEDialog %d, document NULL %d, record NULL %d\n", plain ? IsTSMTEDialog(plain) : -1,
           plain && GetTSMTEDialogDocumentID(plain) == NULL, plain && GetTSMTEDialogTSMTERecHandle(plain) == NULL);
    dt_item item = {10, 10, 26, 190, kEditTextDialogItem, "x", 0};
    DialogRef tsmte = NewDialog(NULL, &bounds, cc_pstr("TSMTE"), false, kWindowModalDialogProc, (WindowRef)-1, false,
                                kTSMTESignature, dt_ditl(&item, 1));
    TSMTERecHandle rec = tsmte ? GetTSMTEDialogTSMTERecHandle(tsmte) : NULL;
    printf("dialog with refCon kTSMTESignature: IsTSMTEDialog %d, document %d, record %d, record's TEHandle is the "
           "dialog's %d\n",
           tsmte ? IsTSMTEDialog(tsmte) : -1, tsmte && GetTSMTEDialogDocumentID(tsmte) != NULL, rec != NULL,
           rec && (**rec).textH == GetDialogTextEditHandle(tsmte));
    if (plain) {
        SetTSMTEDialogDocumentID(plain, tedoc);
        TSMTERecHandle mine = (TSMTERecHandle)NewHandleClear(sizeof(TSMTERec));
        SetTSMTEDialogTSMTERecHandle(plain, mine);
        printf("setters change only TSMTE dialogs: document %d, record %d\n", GetTSMTEDialogDocumentID(plain) == tedoc,
               GetTSMTEDialogTSMTERecHandle(plain) == mine);
        SetTSMTEDialogTSMTERecHandle(plain, NULL);
        DisposeHandle((Handle)mine);
        DisposeDialog(plain);
    } else {
        printf("setters: no dialog\n");
    }
    if (tsmte) DisposeDialog(tsmte);
    if (tedoc) DeleteTSMDocument(tedoc);

    CFTypeID tid = TISInputSourceGetTypeID();
    TISInputSourceRef cur = TISCopyCurrentKeyboardInputSource();
    printf("TISCopyCurrentKeyboardInputSource %d, its type %d\n", cur != NULL, cur && CFGetTypeID(cur) == tid && tid != 0);
    CFStringRef sid = cur ? (CFStringRef)TISGetInputSourceProperty(cur, kTISPropertyInputSourceID) : NULL;
    printf("input source ID is a string %d\n", sid && CFGetTypeID(sid) == CFStringGetTypeID());
    TISInputSourceRef layout = TISCopyCurrentKeyboardLayoutInputSource();
    printf("current keyboard layout %d\n", layout != NULL);
    CFArrayRef list = TISCreateInputSourceList(NULL, false);
    printf("enabled input sources %d\n", list && CFArrayGetCount(list) > 0);
    printf("TISEnableInputSource of an enabled source %d\n", cur ? (int)TISEnableInputSource(cur) : -1);
    if (list) CFRelease(list);
    if (layout) CFRelease(layout);
    if (cur) CFRelease(cur);

    Component comp = NULL;
    ScriptLanguageRecord slr = {0, 0};
    printf("GetDefaultInputMethod (decision) %d\n", (int)GetDefaultInputMethod(&comp, &slr));
    ComponentInstance inst = (ComponentInstance)1;
    TSMDocumentID odoc = NULL;
    NewTSMDocument(1, unicode, &odoc, 0);
    printf("OpenTextService of an invalid component %d, instance NULL %d\n", (int)OpenTextService(odoc, (Component)1, &inst),
           inst == NULL);
    printf("CloseTextService with none open %d\n", (int)CloseTextService(odoc, (ComponentInstance)1));
    if (odoc) DeleteTSMDocument(odoc);
    printf("InitiateTextService on a non-instance (decision) %ld\n", (long)InitiateTextService((ComponentInstance)1));
    ScriptLanguageRecord now = {-1, -1};
    OSErr lerr = GetTextServiceLanguage(&now);
    printf("GetTextServiceLanguage (decision) %d: script %d language %d\n", (int)lerr, now.fScript, now.fLanguage);
    TextServiceListHandle services = NULL;
    SInt32 seed = -1;
    InterfaceTypeList service_type = {kTextServiceDocumentInterfaceType};
    OSErr glerr = GetServiceList(1, unicode, &services, &seed);
    printf("GetServiceList of unicode documents %d", (int)glerr);
    glerr = GetServiceList(1, service_type, &services, &seed);
    printf(", of text services %d: %d services\n", (int)glerr, services ? (**services).fTextServiceCount : -1);
    if (services) DisposeHandle((Handle)services);

    static const char *strings[] = {"caf\u00e9", "\u65e5\u672c", "abc\u0416", "\u0416\u00e9", "\u0161",
                                    "\u05e9", "\ud55c", "\u65e5\ud55c", "\u011f", "\u1ebf", "e\u0301", ""};
    for (unsigned i = 0; i < sizeof(strings) / sizeof(strings[0]); ++i) {
        UInt8 bytes[32];
        ByteCount n = 0;
        TextEncoding enc = 99;
        CFStringRef string = CFStringCreateWithCString(NULL, strings[i], kCFStringEncodingUTF8);
        OSStatus terr = GetTextAndEncodingFromCFString(string, bytes, sizeof(bytes), &n, &enc);
        printf("GetTextAndEncodingFromCFString \"%s\" %d: encoding %lx, bytes", strings[i], (int)terr, (unsigned long)enc);
        for (ByteCount k = 0; k < n && k < 32; ++k) printf(" %02x", bytes[k]);
        printf("\n");
        CFRelease(string);
    }
    UInt8 few[3];
    ByteCount n = 0;
    printf("a buffer that is too small %d", (int)GetTextAndEncodingFromCFString(CFSTR("abcdef"), few, 3, &n, NULL));
    printf(": %lu bytes\n", (unsigned long)n);
    printf("done\n");
    return 0;
}
