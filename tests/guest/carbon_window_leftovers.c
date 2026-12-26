// sdk: 10.6
// Collapsing every window, Dock tile contexts of windows, proxy drags without a file, growing a text window without the mouse,
// component calls passed on whole, and what the translation and file list calls say

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

extern OSStatus HICocoaViewCreate(void *view, OptionBits options, HIViewRef *out);
extern OSStatus HICocoaViewSetView(HIViewRef view, void *cocoa);
extern void *HICocoaViewGetView(HIViewRef view);

static int got_what, got_size;

static pascal ComponentResult add_up(Handle storage, long a, long b) { return (storage ? **(long **)storage : 1000) + a * 10 + b; }

static pascal ComponentResult entry(ComponentParameters *p, Handle storage)
{
    got_what = p->what;
    got_size = p->paramSize;
    switch (p->what) {
    case kComponentOpenSelect: {
        Handle h = NewHandle(sizeof(long));
        **(long **)h = 500;
        SetComponentInstanceStorage((ComponentInstance)p->params[0], h);
        return noErr;
    }
    case kComponentCloseSelect: return noErr;
    case 7: return CallComponentFunctionWithStorageProcInfo(storage, p, (ProcPtr)add_up, 0xff0);
    }
    return badComponentSelector;
}

static void sheet_done(PMPrintSession session, WindowRef window, Boolean accepted) { printf("sheet done %d %d %d\n", session == (PMPrintSession)1, window == (WindowRef)2, accepted); }

int main(void)
{
    Rect r = {100, 100, 300, 400};
    WindowRef a = NULL, b = NULL;
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &r, &a);
    CreateNewWindow(kDocumentWindowClass, kWindowCloseBoxAttribute, &r, &b);
    ShowWindow(a);
    ShowWindow(b);
    printf("nothing collapsed %d %d\n", IsWindowCollapsed(a), IsWindowCollapsed(b));
    printf("expand all %d", (int)CollapseAllWindows(false));
    printf(" collapsed %d %d\n", IsWindowCollapsed(a), IsWindowCollapsed(b));

    CGContextRef context = (CGContextRef)1;
    OSStatus e = HIWindowCreateCollapsedDockTileContext(a, &context, NULL);
    printf("tile of an open window %d nothing %d", (int)e, context == NULL);
    printf(" release %d", (int)HIWindowReleaseCollapsedDockTileContext(a, NULL));
    printf(" no window %d\n", (int)HIWindowReleaseCollapsedDockTileContext(NULL, NULL));

    DragRef drag = NULL;
    NewDrag(&drag);
    EventRef event = NULL;
    CreateEvent(NULL, kEventClassMouse, kEventMouseDown, 0, 0, &event);
    printf("proxy drag without a file %d", (int)HIWindowTrackProxyDrag(a, event, drag));
    printf(" no window %d", (int)HIWindowTrackProxyDrag(NULL, event, drag));
    RgnHandle outline = NewRgn();
    printf(" existing drag %d no window %d\n", (int)TrackWindowProxyFromExistingDrag(a, (Point){10, 10}, drag, outline),
           (int)TrackWindowProxyFromExistingDrag(NULL, (Point){10, 10}, drag, outline));
    DisposeDrag(drag);

    ComponentDescription d = {'S32w', 'pass', 'S32 ', 0, 0};
    Component c = RegisterComponent(&d, NewComponentRoutineUPP(entry), 0, NULL, NULL, NULL);
    ComponentInstance ci = OpenComponent(c);
    struct {
        UInt8 flags, size;
        SInt16 what;
        long params[3];
    } call = {0, 8, 7, {3, 4, (long)ci}};
    printf("passed on %d", (int)CallComponentDispatch((ComponentParameters *)&call));
    printf(" selector %d size %d\n", got_what, got_size);
    call.params[2] = 0;
    printf("no instance %d\n", (int)CallComponentDispatch((ComponentParameters *)&call));
    CloseComponent(ci);

    HIViewRef view = NULL;
    printf("cocoa view %d made %d", (int)HICocoaViewCreate(NULL, 0, &view), view != NULL);
    printf(" set none %d", view ? (int)HICocoaViewSetView(view, NULL) : -1);
    printf(" nothing in it %d\n", view ? HICocoaViewGetView(view) == NULL : -1);

    PMSheetDoneUPP done = NewPMSheetDoneUPP(sheet_done);
    InvokePMSheetDoneUPP((PMPrintSession)1, (WindowRef)2, true, done);
    DisposePMSheetDoneUPP(done);

    FSSpec none = {0, 0, {1, 'x'}}, some;
    FileType types[2] = {'TEXT', 0}, pictures[2] = {'PICT', 0};
    DocOpenMethod how = 9;
    FileTranslationSpec translate;
    char path[] = "/tmp/s32-doc-XXXXXX";
    close(mkstemp(path));
    FSRef ref;
    FInfo info;
    FSPathMakeRef((UInt8 *)path, &ref, NULL);
    FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, &some, NULL);
    printf("a text file %d", (int)CanDocBeOpened(&some, 0, 'zzzz', types, true, &how, &translate));
    printf(" %d", how);
    FSpGetFInfo(&some, &info);
    info.fdType = 'TEXT';
    info.fdCreator = 'S32w';
    FSpSetFInfo(&some, &info);
    how = 9;
    printf(" with its type %d", (int)CanDocBeOpened(&some, 0, 'zzzz', types, true, &how, &translate));
    printf(" %d", how);
    how = 9;
    printf(" as a picture %d", (int)CanDocBeOpened(&some, 0, 'zzzz', pictures, true, &how, &translate));
    printf(" %d", how);
    how = 9;
    printf(" native only %d", (int)CanDocBeOpened(&some, 0, 'zzzz', pictures, false, &how, NULL));
    printf(" %d", how);
    how = 9;
    printf(" own creator %d", (int)CanDocBeOpened(&some, 0, 'S32w', pictures, false, &how, NULL));
    printf(" %d\n", how);
    unlink(path);
    how = 9;
    printf("a file that is not there %d", CanDocBeOpened(&none, 0, 'zzzz', types, true, &how, &translate));
    printf(" %d\n", how);
    return 0;
}
