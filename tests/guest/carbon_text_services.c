// sdk: 10.6
// Calls to a text service of the program's own, and what the Text Services Manager and the input source calls say without changing
// anything

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static int last, count;
static long first_param;

static pascal ComponentResult service(ComponentParameters *p, Handle storage)
{
    if (p->what == kComponentOpenSelect || p->what == kComponentCloseSelect) return noErr;
    last = p->what;
    count = p->paramSize;
    first_param = p->paramSize >= 4 ? p->params[p->paramSize / 4 - 1] : 0;
    return 40 + p->what;
}

static void told(const char *what, ComponentResult r)
{
    printf("%s %d selector %d bytes %d\n", what, (int)r, last, count);
    last = count = 0;
}

static pascal OSStatus nothing(EventHandlerCallRef next, EventRef event, void *data) { return eventNotHandledErr; }

int main(void)
{
    ComponentDescription d = {'tsvc', 'S32s', 'S32 ', 0, 0};
    Component c = RegisterComponent(&d, NewComponentRoutineUPP(service), 0, NULL, NULL, NULL);
    ComponentInstance ts = OpenComponent(c);
    told("initiate", InitiateTextService(ts));
    told("activate", ActivateTextService(ts));
    EventRef event = NULL;
    CreateEvent(NULL, kEventClassKeyboard, kEventRawKeyDown, 0, 0, &event);
    told("event", TextServiceEventRef(ts, event));
    printf("the event %d\n", first_param == (long)event);
    MenuRef menu = NULL;
    told("menu", GetTextServiceMenu(ts, &menu));
    told("fix", FixTextService(ts));
    told("hide palettes", HidePaletteWindows(ts));
    ScriptLanguageSupportHandle support = NULL;
    told("languages", GetScriptLanguageSupport(ts, &support));
    told("set property", SetTextServiceProperty(ts, 'prop', 5));
    TextServicePropertyValue value = 0;
    told("get property", GetTextServiceProperty(ts, 'prop', &value));
    CFDictionaryRef modes = NULL;
    told("input modes", CopyTextServiceInputModeList(ts, &modes));
    told("palette item", InputModePaletteItemHit(ts, 1, 2));
    CFArrayRef items = NULL;
    told("palette menu", GetInputModePaletteMenu(ts, 1, &items));
    told("deactivate", DeactivateTextService(ts));
    told("terminate", TerminateTextService(ts));
    printf("no service %d %d %d\n", (int)ActivateTextService(NULL), (int)FixTextService(NULL), (int)GetTextServiceMenu(NULL, &menu));
    CloseComponent(ts);

    printf("selected %d none %d\n", IsTextServiceSelected(c), IsTextServiceSelected(NULL));
    CFArrayRef enabled = (CFArrayRef)1;
    Boolean some = TSMCopyInputMethodEnabledInputModes(c, &enabled);
    printf("enabled input modes %d nothing %d\n", some, enabled == NULL);
    ScriptLanguageRecord language = {smRoman, langEnglish};
    Component method = (Component)1;
    printf("default input method %d", (int)GetDefaultInputMethodOfClass(&method, &language, kKeyboardInputMethodClass));
    printf(" none %d\n", method == NULL);

    TISInputSourceRef english = TISCopyInputSourceForLanguage(CFSTR("en"));
    printf("source for english %d", english != NULL);
    printf(" is a layout %d", english && CFEqual(TISGetInputSourceProperty(english, kTISPropertyInputSourceType), kTISTypeKeyboardLayout));
    printf(" for klingon %d for nothing %d\n", TISCopyInputSourceForLanguage(CFSTR("tlh")) != NULL, 0);
    printf("override %d\n", TISCopyInputMethodKeyboardLayoutOverride() != NULL);

    OSType types[] = {kUnicodeDocument};
    TSMDocumentID document = NULL;
    printf("document %d", (int)NewTSMDocument(1, types, &document, 0));
    WindowRef window = NULL;
    Rect r = {100, 100, 200, 300};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &window);
    RgnHandle region = NewRgn();
    SetRectRgn(region, 0, 0, 20, 20);
    printf(" inline region %d", (int)TSMSetInlineInputRegion(document, window, region));
    printf(" no region %d", (int)TSMSetInlineInputRegion(document, window, NULL));
    printf(" no window %d", (int)TSMSetInlineInputRegion(document, NULL, region));
    printf(" no document %d\n", (int)TSMSetInlineInputRegion(NULL, window, region));
    DeleteTSMDocument(document);
    InitiateTextService(NULL);

    ToolboxObjectClassRef class = NULL;
    EventTypeSpec kind = {kEventClassWindow, kEventWindowInit};
    printf("object class %d", (int)RegisterToolboxObjectClass(CFSTR("com.test.class"), NULL, 1, &kind, nothing, NULL, &class));
    printf(" made %d", class != NULL);
    printf(" remove %d", (int)UnregisterToolboxObjectClass(class));
    class = NULL;
    printf(" the name is free %d\n", (int)RegisterToolboxObjectClass(CFSTR("com.test.class"), NULL, 1, &kind, nothing, NULL, &class));

    Handle data = NewHandle(0);
    Boolean stop = 9;
    printf("translate the scrap %d", TranslateScrap(NULL, NULL, 'TEXT', data, 0));
    printf(" progress %d", UpdateTranslationProgress(0, 50, &stop));
    printf(" advertisement %d\n", SetTranslationAdvertisement(0, NULL));

    CFStringRef keys[] = {kCTFontNameAttribute};
    CFTypeRef names[] = {CFSTR("Helvetica")};
    CFDictionaryRef wanted = CFDictionaryCreate(NULL, (const void **)keys, names, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    printf("font descriptor %d\n", FCFontDescriptorCreateWithFontAttributes(wanted) != NULL);
    return 0;
}
