// sdk: 10.6
// The kinds nib windows need, and nib windows made of HIViews: static text, edit Unicode text,
// classic edit text, image views and a nib built at run time (docs/specs/carbon-controls.md,
// "Standard kinds", "Nibs and the migration from AppKit controls", Phase 2). Expected results come
// from documentation:
// - HITextViews.h: the static text tags (kControlStaticTextTextTag, kControlStaticTextCFStringTag
//   "the control retains the string before returning it to you", kControlStaticTextIsMultilineTag
//   "Default is true"); EditUnicodeText's tags (kControlEditTextCFStringTag,
//   kControlEditTextSelectionTag, kControlEditTextCharCount, kControlEditTextPasswordCFStringTag,
//   kControlEditTextLockedTag "Locking disables editability"); kEventTextShouldChangeInRange (the
//   selection and the candidate text; userCanceledErr leaves the text unchanged; "not sent prior to
//   programmatic modification of the text field contents using SetControlData");
//   kEventTextDidChange ("not sent after programmatic modification"); kEventTextAccepted ("when the
//   user presses return or enter"); the kind codes 'stxt', 'eutx' and the class ID
//   com.apple.HITextField; ControlDefinitions.h: the classic edit text kind 'etxt'.
// - Controls.h, SetControlTitleWithCFString: "setting the title of some controls (such as the
//   StaticText and EditText controls) does not affect the text that is displayed".
// - HIView.h, HIViewSetText: "This API first attempts to set the view's text".
// - HIImageViews.h: HIImageViewCreate ("initially invisible"), HIImageViewIsOpaque ("transparent by
//   default"), the default alpha 1.0, scale to fit (normally the view clips), HIImageViewCopyImage
//   ("The image is retained"), HIImageViewSetImage with NULL, kControlKindHIImageView 'imag'.
// - docs/specs/carbon-ui.md, "Nibs": nib windows' controls become HIViews of the matching kinds with
//   their IDs, titles and commands; HIView.h, HIViewSimulateClick; CarbonEvents.h, kEventControlHit
//   and kEventCommandProcess with kHICommandFromControl.
// - Decisions in docs/specs/carbon-controls.md: the selection reads 0 0 without the focus;
//   Return is accepted, not inserted; a password field's CFString tag gives the text; headless focus is traditional (edit text accepts it); the nib loader's element names
//   are those the current loader reads, and buttonType 1 makes the default button.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "carbon_controls_check.h"
#include "carbon_ui_input.h"

static int should_change, did_change, accepted, cancel_q;
static CFRange change_range;
static char candidate[16];

static OSStatus text_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    switch (GetEventKind(event)) {
    case kEventTextShouldChangeInRange: {
        CFStringRef text = NULL;
        ++should_change;
        GetEventParameter(event, kEventParamTextSelection, typeCFRange, NULL, sizeof(change_range), NULL, &change_range);
        GetEventParameter(event, kEventParamCandidateText, typeCFStringRef, NULL, sizeof(text), NULL, &text);
        candidate[0] = 0;
        if (text) CFStringGetCString(text, candidate, sizeof(candidate), kCFStringEncodingUTF8);
        return cancel_q && !strcmp(candidate, "Q") ? userCanceledErr : eventNotHandledErr;
    }
    case kEventTextDidChange: ++did_change; break;
    case kEventTextAccepted: ++accepted; break;
    }
    return eventNotHandledErr;
}

static void dispatch_keys(EventTimeout wait)
{
    EventRef e = NULL;
    while (ReceiveNextEvent(0, NULL, wait, true, &e) == noErr) {
        SendEventToEventTarget(e, GetEventDispatcherTarget());
        ReleaseEvent(e);
    }
}

/* The real keyboard, where the test may use it. */
static void type_key(char c, UInt32 code)
{
    if (ui_real()) {
        CGEventRef down = CGEventCreateKeyboardEvent(NULL, (CGKeyCode)code, true);
        CGEventRef up = CGEventCreateKeyboardEvent(NULL, (CGKeyCode)code, false);
        CGEventFlags flags = c >= 'A' && c <= 'Z' ? kCGEventFlagMaskShift : 0;
        CGEventSetFlags(down, flags);
        CGEventSetFlags(up, flags);
        CGEventPost(kCGHIDEventTap, down);
        CGEventPost(kCGHIDEventTap, up);
        CFRelease(down);
        CFRelease(up);
        dispatch_keys(0.3);
        return;
    }
    EventRef e = NULL;
    CreateEvent(NULL, kEventClassKeyboard, kEventRawKeyDown, GetCurrentEventTime(), kEventAttributeUserEvent, &e);
    UniChar u = (UniChar)(unsigned char)c;
    UInt32 modifiers = 0;
    SetEventParameter(e, kEventParamKeyMacCharCodes, typeChar, 1, &c);
    SetEventParameter(e, kEventParamKeyUnicodes, typeUnicodeText, sizeof(u), &u);
    SetEventParameter(e, kEventParamKeyCode, typeUInt32, sizeof(code), &code);
    SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
    PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
    ReleaseEvent(e);
    dispatch_keys(0);
}

static void text_of(ControlRef c, ResType tag, char *out, int size)
{
    CFStringRef s = NULL;
    out[0] = 0;
    if (c && GetControlData(c, 0, tag, sizeof(s), &s, NULL) == noErr && s) {
        CFStringGetCString(s, out, size, kCFStringEncodingUTF8);
        CFRelease(s);
    }
}

static void selection_of(ControlRef c, ControlEditTextSelectionRec *sel)
{
    sel->selStart = sel->selEnd = -1;
    if (c) GetControlData(c, 0, kControlEditTextSelectionTag, sizeof(*sel), sel, NULL);
}

static int hits;
static UInt32 command;
static ControlRef command_source;

static OSStatus window_handler(EventHandlerCallRef call, EventRef event, void *user)
{
    (void)call;
    (void)user;
    if (GetEventClass(event) == kEventClassControl) {
        ++hits;
    } else {
        HICommandExtended cmd;
        memset(&cmd, 0, sizeof(cmd));
        GetEventParameter(event, kEventParamDirectObject, typeHICommand, NULL, sizeof(cmd), NULL, &cmd);
        command = cmd.commandID;
        command_source = (cmd.attributes & kHICommandFromControl) ? cmd.source.control : NULL;
    }
    return eventNotHandledErr;
}

static const char *nib_xml =
    "<?xml version=\"1.0\" standalone=\"yes\"?>\n"
    "<object class=\"NSIBObjectData\">\n"
    " <object name=\"rootObject\" class=\"NSCustomObject\" id=\"1\"/>\n"
    " <array count=\"1\" name=\"allObjects\">\n"
    "  <object class=\"IBCarbonWindow\" id=\"10\">\n"
    "   <string name=\"windowRect\">120 120 320 420</string>\n"
    "   <string name=\"title\">Nib</string>\n"
    "   <int name=\"carbonWindowClass\">6</int>\n"
    "   <int name=\"windowAttributes\">0</int>\n"
    "   <object name=\"rootControl\" class=\"IBCarbonRootControl\" id=\"11\">\n"
    "    <string name=\"bounds\">0 0 200 300</string>\n"
    "    <array count=\"4\" name=\"subviews\">\n"
    "     <object class=\"IBCarbonButton\" id=\"12\"><string name=\"bounds\">20 20 40 100</string>"
    "<string name=\"title\">OK</string><ostype name=\"command\">ok  </ostype>"
    "<ostype name=\"controlSignature\">S32n</ostype><int name=\"controlID\">1</int>"
    "<int name=\"buttonType\">1</int></object>\n"
    "     <object class=\"IBCarbonStaticText\" id=\"13\"><string name=\"bounds\">50 20 70 200</string>"
    "<string name=\"title\">Hello</string><ostype name=\"controlSignature\">S32n</ostype>"
    "<int name=\"controlID\">2</int></object>\n"
    "     <object class=\"IBCarbonEditText\" id=\"14\"><string name=\"bounds\">80 20 100 200</string>"
    "<string name=\"title\">abc</string><ostype name=\"controlSignature\">S32n</ostype>"
    "<int name=\"controlID\">3</int></object>\n"
    "     <object class=\"IBCarbonImageView\" id=\"15\"><string name=\"bounds\">110 20 150 60</string>"
    "<ostype name=\"controlSignature\">S32n</ostype><int name=\"controlID\">4</int></object>\n"
    "    </array>\n"
    "   </object>\n"
    "  </object>\n"
    " </array>\n"
    " <dictionary count=\"1\" name=\"nameTable\"><string>Main</string><reference idRef=\"10\"/></dictionary>\n"
    "</object>\n";

static int write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fputs(text, f);
    fclose(f);
    return 1;
}

static CFBundleRef make_nib_bundle(void)
{
    const char *tmp = getenv("TMPDIR");
    char dir[512], path[600];
    snprintf(dir, sizeof(dir), "%s/s32-controls-nib.bundle", tmp && *tmp ? tmp : "/tmp");
    mkdir(dir, 0755);
    snprintf(path, sizeof(path), "%s/Contents", dir);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Contents/Info.plist", dir);
    write_file(path, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>"
                     "<key>CFBundleIdentifier</key><string>com.example.s32.controlsnib</string></dict></plist>\n");
    snprintf(path, sizeof(path), "%s/Contents/Resources", dir);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Contents/Resources/Test.nib", dir);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Contents/Resources/Test.nib/objects.xib", dir);
    if (!write_file(path, nib_xml)) return NULL;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)dir, (CFIndex)strlen(dir), true);
    CFBundleRef bundle = url ? CFBundleCreate(NULL, url) : NULL;
    if (url) CFRelease(url);
    return bundle;
}

int main(void)
{
    WindowRef w = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 500, 'W');
    ShowWindow(w);
    SelectWindow(w);
    SetPortWindowPort(w);
    ui_ready();
    Rect r;
    char text[64];
    SetRect(&r, 20, 20, 200, 40);
    ControlRef st = NULL;
    CreateStaticTextControl(w, &r, CFSTR("Hello"), NULL, &st);
    cc_kind("static text kind", st);
    text_of(st, kControlStaticTextCFStringTag, text, sizeof(text));
    printf("static text CFString %s\n", text);
    Size size = 0;
    char bytes[16] = {0};
    GetControlDataSize(st, 0, kControlStaticTextTextTag, &size);
    GetControlData(st, 0, kControlStaticTextTextTag, sizeof(bytes) - 1, bytes, NULL);
    printf("text size %d, bytes %s\n", (int)size, bytes);
    SetControlData(st, 0, kControlStaticTextTextTag, 3, "Bye");
    text_of(st, kControlStaticTextCFStringTag, text, sizeof(text));
    printf("set text %s\n", text);
    Boolean multi = false;
    GetControlData(st, 0, kControlStaticTextIsMultilineTag, sizeof(multi), &multi, NULL);
    printf("multi-line %d\n", multi);
    SetControlTitleWithCFString(st, CFSTR("Title"));
    text_of(st, kControlStaticTextCFStringTag, text, sizeof(text));
    printf("title change keeps the text %d\n", !strcmp(text, "Bye"));
    HIViewSetText(st, CFSTR("New"));
    CFStringRef copied = HIViewCopyText(st);
    text_of(st, kControlStaticTextCFStringTag, text, sizeof(text));
    printf("HIViewSetText sets the text %d\n", !strcmp(text, "New") && copied && CFEqual(copied, CFSTR("New")));
    if (copied) CFRelease(copied);

    ControlRef et = NULL;
    SetRect(&r, 20, 60, 200, 80);
    CreateEditUnicodeTextControl(w, &r, CFSTR("abc"), false, NULL, &et);
    cc_kind("edit text kind", et);
    CFStringRef cls = et ? HIObjectCopyClassID((HIObjectRef)et) : NULL;
    ui_cfstring("edit text class", cls);
    if (cls) CFRelease(cls);
    UInt32 count = 0;
    GetControlData(et, 0, kControlEditTextCharCount, sizeof(count), &count, NULL);
    ControlEditTextSelectionRec sel;
    selection_of(et, &sel);
    printf("char count %u, selection %d %d\n", (unsigned)count, sel.selStart, sel.selEnd);
    sel.selStart = 0;
    sel.selEnd = 1;
    SetControlData(et, 0, kControlEditTextSelectionTag, sizeof(sel), &sel);
    selection_of(et, &sel);
    printf("selection set %d %d\n", sel.selStart, sel.selEnd);
    EventTypeSpec text_kinds[] = {{kEventClassTextField, kEventTextShouldChangeInRange},
                                  {kEventClassTextField, kEventTextDidChange},
                                  {kEventClassTextField, kEventTextAccepted}};
    if (et) InstallEventHandler(GetControlEventTarget(et), NewEventHandlerUPP(text_handler), 3, text_kinds, NULL, NULL);
    ControlRef focused = NULL;
    OSStatus err = SetKeyboardFocus(w, et, kControlFocusNextPart);
    GetKeyboardFocus(w, &focused);
    printf("focus edit text %d, focused %d\n", (int)err, et != NULL && focused == et);
    type_key('X', 7);
    text_of(et, kControlEditTextCFStringTag, text, sizeof(text));
    selection_of(et, &sel);
    printf("typed X: text %s, selection %d %d, should change %d %d %s, did change %d\n", text, sel.selStart, sel.selEnd,
           (int)change_range.location, (int)change_range.length, candidate, did_change);
    type_key(0x08, 0x33);
    text_of(et, kControlEditTextCFStringTag, text, sizeof(text));
    selection_of(et, &sel);
    printf("backspace: text %s, selection %d %d\n", text, sel.selStart, sel.selEnd);
    cancel_q = 1;
    type_key('Q', 12);
    text_of(et, kControlEditTextCFStringTag, text, sizeof(text));
    printf("cancelled Q: text %s\n", text);
    type_key(0x0D, 0x24);
    text_of(et, kControlEditTextCFStringTag, text, sizeof(text));
    printf("return: accepted %d, text %s\n", accepted, text);
    should_change = did_change = 0;
    CFStringRef set = CFSTR("set");
    SetControlData(et, 0, kControlEditTextCFStringTag, sizeof(set), &set);
    text_of(et, kControlEditTextCFStringTag, text, sizeof(text));
    printf("programmatic change sends no notifications %d, text %s\n", should_change == 0 && did_change == 0, text);
    Boolean lock = true;
    SetControlData(et, 0, kControlEditTextLockedTag, sizeof(lock), &lock);
    type_key('Z', 6);
    text_of(et, kControlEditTextCFStringTag, text, sizeof(text));
    printf("locked: text %s\n", text);

    ControlRef pw = NULL;
    SetRect(&r, 20, 90, 200, 110);
    CreateEditUnicodeTextControl(w, &r, CFSTR("abc"), true, NULL, &pw);
    char clear[16], shown[32];
    text_of(pw, kControlEditTextPasswordCFStringTag, clear, sizeof(clear));
    text_of(pw, kControlEditTextCFStringTag, shown, sizeof(shown));
    printf("password: clear %s, text %s\n", clear, shown);
    ControlRef ct = NULL;
    SetRect(&r, 20, 120, 200, 140);
    CreateEditTextControl(w, &r, CFSTR("old"), false, false, NULL, &ct);
    cc_kind("classic edit text kind", ct);
    text_of(ct, kControlEditTextCFStringTag, text, sizeof(text));
    printf("classic edit text %s\n", text);

    unsigned char pixels[4 * 2 * 4];
    memset(pixels, 0x80, sizeof(pixels));
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef bitmap = CGBitmapContextCreate(pixels, 4, 2, 8, 16, space, kCGImageAlphaPremultipliedFirst);
    CGImageRef image = bitmap ? CGBitmapContextCreateImage(bitmap) : NULL;
    HIViewRef iv = NULL;
    HIImageViewCreate(image, &iv);
    cc_kind("image view kind", iv);
    printf("visible %d, opaque %d, alpha %.2f, scale to fit %d, auto transform %u\n", iv ? HIViewIsVisible(iv) : -1,
           iv ? HIImageViewIsOpaque(iv) : -1, iv ? (double)HIImageViewGetAlpha(iv) : -1.0,
           iv ? HIImageViewGetScaleToFit(iv) : -1, iv ? (unsigned)HIImageViewGetAutoTransform(iv) : 99);
    CGImageRef got = iv ? HIImageViewCopyImage(iv) : NULL;
    if (got) CGImageRelease(got);
    CFIndex before = image ? CFGetRetainCount(image) : 0;
    got = iv ? HIImageViewCopyImage(iv) : NULL;
    printf("copied image is the same %d, retained %d\n", got != NULL && got == image,
           image && CFGetRetainCount(image) == before + 1);
    if (got) CGImageRelease(got);
    if (iv) HIImageViewSetImage(iv, NULL);
    printf("image removed NULL %d\n", iv && HIImageViewCopyImage(iv) == NULL);
    if (iv) {
        HIImageViewSetAlpha(iv, 0.5);
        HIImageViewSetOpaque(iv, true);
    }
    HIViewFeatures features = 0;
    if (iv) HIViewGetFeatures(iv, &features);
    printf("alpha %.2f, opaque %d, opaque feature %d\n", iv ? (double)HIImageViewGetAlpha(iv) : -1.0,
           iv ? HIImageViewIsOpaque(iv) : -1, (features & kHIViewFeatureIsOpaque) != 0);

    CFBundleRef bundle = make_nib_bundle();
    IBNibRef nib = NULL;
    WindowRef nw = NULL;
    err = bundle ? CreateNibReferenceWithCFBundle(bundle, CFSTR("Test"), &nib) : -1;
    OSStatus werr = nib ? CreateWindowFromNib(nib, CFSTR("Main"), &nw) : -1;
    printf("nib %d, window %d\n", (int)err, (int)werr);
    ControlRef items[4] = {NULL, NULL, NULL, NULL};
    for (int k = 0; k < 4; ++k) {
        ControlID id = {'S32n', k + 1};
        if (nw) GetControlByID(nw, &id, &items[k]);
    }
    printf("found %d %d %d %d\n", items[0] != NULL, items[1] != NULL, items[2] != NULL, items[3] != NULL);
    printf("nib kinds");
    for (int k = 0; k < 4; ++k) {
        ControlKind kind = {0, 0};
        char a[5];
        if (items[k]) GetControlKind(items[k], &kind);
        printf(" %s", cc_text(kind.kind, a));
    }
    printf("\n");
    CFStringRef title = NULL;
    UInt32 cmd = 0;
    if (items[0]) {
        CopyControlTitleAsCFString(items[0], &title);
        GetControlCommandID(items[0], &cmd);
    }
    char title_text[16] = "";
    if (title) CFStringGetCString(title, title_text, sizeof(title_text), kCFStringEncodingUTF8);
    printf("nib button title %s, command %d\n", title_text, cmd == 'ok  ');
    if (title) CFRelease(title);
    text_of(items[1], kControlStaticTextCFStringTag, text, sizeof(text));
    printf("nib static text %s\n", text);
    text_of(items[2], kControlEditTextCFStringTag, text, sizeof(text));
    printf("nib edit text %s\n", text);
    ControlRef nib_root = NULL, super = NULL;
    if (nw) GetRootControl(nw, &nib_root);
    if (items[0]) GetSuperControl(items[0], &super);
    printf("nib button in the root control %d\n", nib_root != NULL && super == nib_root);
    if (nw) {
        EventTypeSpec kinds[] = {{kEventClassControl, kEventControlHit}, {kEventClassCommand, kEventCommandProcess}};
        InstallEventHandler(GetWindowEventTarget(nw), NewEventHandlerUPP(window_handler), 2, kinds, NULL, NULL);
    }
    HIViewPartCode part = 0;
    if (items[0]) HIViewSimulateClick(items[0], kControlButtonPart, 0, &part);
    printf("nib button simulated click: hit %d, command ok   %d\n", hits,
           command == 'ok  ' && command_source == items[0] && items[0] != NULL);
    ControlRef def = NULL;
    if (nw) GetWindowDefaultButton(nw, &def);
    printf("nib default button %d\n", def != NULL && def == items[0]);
    cc_flush();
    if (nw) DisposeWindow(nw);
    DisposeWindow(w);
    return 0;
}
