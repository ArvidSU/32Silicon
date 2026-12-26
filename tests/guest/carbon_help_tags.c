// sdk: 10.6
// The Carbon Help Manager: help tag state, content for windows and menus, callbacks, explicit tags,
// the balloon calls, the Help menu, and an automatic tag for a window (docs/specs/carbon-menus.md,
// Phase 3). Expected results come from documentation only:
// - MacHelp.h (10.6 SDK): the content types ("The string is automatically retained by the Help
//   Manager when provided to the HMSetControl/Window/MenuItemHelpContent APIs"), kMacHelpVersion,
//   errHMIllegalContentForMinimumState and errHMIllegalContentForMaximumState, kHMHelpMenuID, the
//   UPP functions, HMHideTag ("If there is no current help tag, this call does nothing"),
//   HMHideTagWithOptions ("noErr is returned if there is no tag currently visible"), and
//   HMSetMenuHelpFromBalloonRsrc and HMSetDialogHelpFromBalloonRsrc ("completely non-functional").
// - Carbon Help Manager Reference: HMSetHelpTagsDisplayed ("Help tags are enabled by default"),
//   HMGetTagDelay (milliseconds), HMSetMenuItemHelpContent (item 0 is the menu title), the content
//   callbacks (kHMSupplyContent, then kHMDisposeContent "when the help tag ... is no longer needed").
// - Providing Help Tags in Carbon: "by default, 1.5 seconds"; "When a mouse-moved event occurs, the
//   Carbon Help Manager records the current position of the pointer. If the pointer does not move
//   from that position within the current help tag display time ... examines the user interface
//   element underneath the pointer"; "When the user moves the pointer ... removes the help tag";
//   HMDisplayTag needs a hot rectangle ("you cannot supply an empty rectangle").
// - Inside Macintosh ch. 3, InsertMenu: a menu inserted with beforeID 0 goes "after all others
//   (except before the Help, Keyboard, and Application menus)".
// - Decisions in docs/specs/carbon-menus.md: content that was never set reads back as kHMNoContent;
//   the balloon calls return noErr; the Help menu has no items without CFBundleHelpBookName.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "carbon_menus_check.h"
#include "carbon_ui_input.h"

static char requests[32];
static Point mouse;

static OSStatus window_content(WindowRef w, Point where, HMContentRequest request, HMContentProvidedType *provided,
                               HMHelpContentRec *content)
{
    (void)w;
    size_t n = strlen(requests);
    if (n < sizeof(requests) - 2) {
        requests[n] = request == kHMSupplyContent ? 'S' : request == kHMDisposeContent ? 'D' : '?';
        requests[n + 1] = 0;
    }
    if (request == kHMSupplyContent) {
        mouse = where;
        content->version = kMacHelpVersion;
        SetRect(&content->absHotRect, 0, 0, 0, 0);
        content->tagSide = kHMDefaultSide;
        content->content[kHMMinimumContentIndex].contentType = kHMCFStringContent;
        content->content[kHMMinimumContentIndex].u.tagCFString = CFSTR("Window help");
        content->content[kHMMaximumContentIndex].contentType = kHMNoContent;
        *provided = kHMContentProvided;
    }
    return noErr;
}

static OSStatus title_content(MenuRef m, HMContentRequest r, HMContentProvidedType *p, HMHelpContentRec *c)
{
    (void)m;
    (void)r;
    (void)c;
    *p = kHMContentNotProvided;
    return noErr;
}

static OSStatus item_content(const MenuTrackingData *t, HMContentRequest r, HMContentProvidedType *p,
                             HMHelpContentRec *c)
{
    (void)t;
    (void)r;
    (void)c;
    *p = kHMContentNotProvided;
    return noErr;
}

static void move_and_wait(short h, short v, EventTimeout wait)
{
    if (ui_real()) ui_post_real(kEventMouseMoved, h, v);
    else ui_post_queue(kEventMouseMoved, h, v);
    EventTime end = GetCurrentEventTime() + wait;
    EventRef e;
    while (GetCurrentEventTime() < end) {
        if (ReceiveNextEvent(0, NULL, 0.05, true, &e) != noErr) continue;
        SendEventToEventTarget(e, GetEventDispatcherTarget());
        ReleaseEvent(e);
    }
}

static void print_requests(const char *label)
{
    printf("%s: requests %s\n", label, requests[0] ? requests : "(none)");
    memset(requests, 0, sizeof(requests));
}

static void cfstring_content(HMHelpContentRec *rec, CFStringRef s)
{
    memset(rec, 0, sizeof(*rec));
    rec->version = kMacHelpVersion;
    rec->tagSide = kHMOutsideTopLeftAligned;
    rec->content[kHMMinimumContentIndex].contentType = kHMCFStringContent;
    rec->content[kHMMinimumContentIndex].u.tagCFString = s;
    rec->content[kHMMaximumContentIndex].contentType = kHMNoContent;
}

int main(void)
{
    ui_ready();
    move_and_wait(700, 600, 0.1);
    Boolean shown = HMAreHelpTagsDisplayed();
    HMSetHelpTagsDisplayed(false);
    Boolean off = HMAreHelpTagsDisplayed();
    HMSetHelpTagsDisplayed(true);
    Duration delay = 0, set = 0;
    HMGetTagDelay(&delay);
    HMSetTagDelay(50);
    HMGetTagDelay(&set);
    printf("displayed %d, off %d, on %d, delay %d, set %d\n", shown, off, HMAreHelpTagsDisplayed(), (int)delay, (int)set);

    Rect bounds;
    SetRect(&bounds, 100, 100, 400, 300);
    WindowRef w = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &bounds, &w);
    if (w) ShowWindow(w);
    CFStringRef text = mc_string("Window help");
    HMHelpContentRec rec, out;
    cfstring_content(&rec, text);
    OSStatus e1 = HMSetWindowHelpContent(w, &rec);
    long retained = (long)CFGetRetainCount(text);
    memset(&out, 0, sizeof(out));
    OSStatus e2 = HMGetWindowHelpContent(w, &out);
    printf("window content %d, retain %ld, get %d, version %d, side %d, type %08x, same string %d, retain %ld\n", (int)e1,
           retained, (int)e2, (int)out.version, out.tagSide, (unsigned)out.content[kHMMinimumContentIndex].contentType,
           out.content[kHMMinimumContentIndex].u.tagCFString == text, (long)CFGetRetainCount(text));
    OSStatus e3 = HMSetWindowHelpContent(w, NULL);
    memset(&out, 0xFF, sizeof(out));
    OSStatus e4 = HMGetWindowHelpContent(w, &out);
    printf("removed %d, retain %ld, get %d, version %d, types %08x %08x\n", (int)e3, (long)CFGetRetainCount(text), (int)e4,
           (int)out.version, (unsigned)out.content[0].contentType, (unsigned)out.content[1].contentType);
    rec.content[kHMMinimumContentIndex].contentType = 'junk';
    OSStatus bad1 = HMSetWindowHelpContent(w, &rec);
    cfstring_content(&rec, text);
    rec.content[kHMMaximumContentIndex].contentType = 'junk';
    OSStatus bad2 = HMSetWindowHelpContent(w, &rec);
    printf("illegal minimum %d, illegal maximum %d, retain %ld\n", (int)bad1, (int)bad2, (long)CFGetRetainCount(text));

    MenuRef m = mc_menu(128, "Help Test");
    mc_add(m, "One", 0);
    mc_add(m, "Two", 0);
    memset(&rec, 0, sizeof(rec));
    rec.version = kMacHelpVersion;
    rec.content[0].contentType = kHMPascalStrContent;
    memcpy(rec.content[0].u.tagString, mc_p("Help text"), 10);
    rec.content[1].contentType = kHMNoContent;
    OSStatus m1 = HMSetMenuItemHelpContent(m, 1, &rec), m2 = HMSetMenuItemHelpContent(m, 0, &rec);
    OSStatus m3 = HMSetMenuItemHelpContent(m, 5, &rec);
    memset(&out, 0, sizeof(out));
    OSStatus m4 = HMGetMenuItemHelpContent(m, 1, &out);
    HMHelpContentRec none;
    memset(&none, 0xFF, sizeof(none));
    HMGetMenuItemHelpContent(m, 2, &none);
    printf("menu item content %d %d, bad item %d, get %d type %08x text %.*s, item 2 type %08x\n", (int)m1, (int)m2,
           (int)m3, (int)m4, (unsigned)out.content[0].contentType, out.content[0].u.tagString[0],
           out.content[0].u.tagString + 1, (unsigned)none.content[0].contentType);

    HMWindowContentUPP wcb = (HMWindowContentUPP)1;
    HMMenuTitleContentUPP tcb = (HMMenuTitleContentUPP)1;
    HMMenuItemContentUPP icb = (HMMenuItemContentUPP)1;
    OSStatus c1 = HMInstallWindowContentCallback(w, window_content);
    HMGetWindowContentCallback(w, &wcb);
    HMInstallMenuTitleContentCallback(m, title_content);
    HMInstallMenuItemContentCallback(m, item_content);
    HMGetMenuTitleContentCallback(m, &tcb);
    HMGetMenuItemContentCallback(m, &icb);
    printf("callbacks %d: window %d, title %d, item %d", (int)c1, wcb == window_content, tcb == title_content,
           icb == item_content);
    HMInstallMenuItemContentCallback(m, NULL);
    icb = (HMMenuItemContentUPP)1;
    HMGetMenuItemContentCallback(m, &icb);
    printf(", removed %d\n", icb == NULL);

    HMHelpContentRec tag;
    cfstring_content(&tag, CFSTR("A tag"));
    OSStatus t1 = HMDisplayTag(&tag);
    SetRect(&tag.absHotRect, 10, 10, 20, 20);
    OSStatus t2 = HMDisplayTag(&tag), t3 = HMHideTag(), t4 = HMHideTag();
    OSStatus t5 = HMHideTagWithOptions(kHMHideTagImmediately), t6 = HMDisplayTag(NULL);
    printf("display empty %d, display %d, hide %d %d, hide with options %d, NULL %d\n", (int)t1, (int)t2, (int)t3,
           (int)t4, (int)t5, (int)t6);
    printf("balloon calls %d %d\n", (int)HMSetMenuHelpFromBalloonRsrc(m, 128),
           (int)HMSetDialogHelpFromBalloonRsrc(NULL, 128, 1));
    HMWindowContentUPP upp = (NewHMWindowContentUPP)(window_content);
    HMContentProvidedType provided = kHMContentNotProvided;
    Point where = {0, 0};
    requests[0] = 0;
    OSStatus invoked = (InvokeHMWindowContentUPP)(w, where, kHMDisposeContent, &provided, &rec, window_content);
    printf("new UPP same %d, invoke %d requests %s\n", upp == window_content, (int)invoked, requests);

    MenuRef help = NULL, again = NULL;
    MenuItemIndex first = 0;
    OSStatus h1 = HMGetHelpMenu(&help, &first);
    HMGetHelpMenu(&again, NULL);
    printf("help menu %d, id %d, items %d, first %d, same %d, found by id %d\n", (int)h1, help ? GetMenuID(help) : 0,
           CountMenuItems(help), first, again == help && help, GetMenuHandle(kHMHelpMenuID) == help && help);
    MenuRef other = mc_menu(129, "Other");
    InsertMenu(other, 0);
    printf("menus %d, other first %d\n", mc_top_count(), mc_top(1) == other && other);

    memset(requests, 0, sizeof(requests));
    move_and_wait(250, 200, 0.6);
    printf("mouse %d %d\n", mouse.h, mouse.v);
    print_requests("still over the window");
    move_and_wait(260, 210, 0.6);
    print_requests("moved inside the window");
    HMHideTag();
    print_requests("hidden");
    HMSetHelpTagsDisplayed(false);
    move_and_wait(250, 200, 0.6);
    print_requests("tags off");
    HMSetHelpTagsDisplayed(true);
    CFRelease(text);
    return 0;
}
