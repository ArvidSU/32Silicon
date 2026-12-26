// sdk: 10.6
// Controls made from 'CNTL' resources (docs/specs/carbon-controls.md, "Resources: 'CNTL' and
// GetNewControl", Phase 1; docs/specs/carbon-ui.md, "Resources"). The resources are in
// resources.txt, big-endian as on disk. Expected results come from documentation only:
// - Inside Macintosh: Macintosh Toolbox Essentials, ch. 5: the compiled 'CNTL' format (rectangle,
//   initial setting, visibility, fill, maximum, minimum, control definition ID, reference value,
//   title; Figure 5-25 and the Controls.r template); GetNewControl "creates a control record from
//   the information in the specified control resource", draws visible controls, and "If
//   GetNewControl can't read the control resource from the resource file, GetNewControl returns
//   NIL"; the procIDs pushButProc 0, checkBoxProc 1, useWFont 8, scrollBarProc 16; procID = 16 x
//   resource ID + variation code.
// - Control Manager Reference: GetNewControl embeds new controls in the root control; the
//   pre-Appearance IDs "will be automatically mapped to Appearance-compliant equivalents".
// - Controls.h: RegisterControlDefinition "In GetNewControl or NewControl on Carbon, the Control
//   Manager needs to know how to map the procID to a ControlDefSpec", with the conversion proc
//   receiving the creation parameters; 'cctb' colour tables are "not supported in Carbon".
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "../carbon_controls_check.h"

static SInt16 init_variant = -1;

static pascal SInt32 cdef(SInt16 varCode, ControlRef c, ControlDefProcMessage message, SInt32 param)
{
    (void)c;
    (void)param;
    if (message == initCntl) init_variant = varCode;
    return 0;
}

static int conversions;
static SInt16 cv_value, cv_min, cv_max, cv_proc;
static SRefCon cv_refcon;
static char cv_title[32];

static pascal OSStatus conversion(const Rect *bounds, SInt16 value, Boolean visible, SInt16 max, SInt16 min,
                                  SInt16 procID, SRefCon refCon, ConstStr255Param title, Collection collection)
{
    (void)bounds;
    (void)visible;
    (void)collection;
    ++conversions;
    cv_value = value;
    cv_min = min;
    cv_max = max;
    cv_proc = procID;
    cv_refcon = refCon;
    int n = title[0] < 31 ? title[0] : 31;
    memcpy(cv_title, title + 1, (size_t)n);
    cv_title[n] = 0;
    return noErr;
}

static void describe(const char *label, ControlRef c)
{
    Rect r = {0, 0, 0, 0};
    GetControlBounds(c, &r);
    printf("%s: bounds %d %d %d %d, value %d min %d max %d, visible %d, refcon %08lx\n", label, r.top, r.left, r.bottom,
           r.right, (int)GetControl32BitValue(c), (int)GetControl32BitMinimum(c), (int)GetControl32BitMaximum(c),
           IsControlVisible(c), (unsigned long)GetControlReference(c));
}

int main(void)
{
    WindowRef w = ui_window(kDocumentWindowClass, 0, 100, 100, 300, 400, 'W');
    ShowWindow(w);
    SetPortWindowPort(w);
    ControlRef push = GetNewControl(128, w);
    printf("CNTL 128 control %d\n", push != NULL);
    cc_kind("CNTL 128 kind", push);
    describe("CNTL 128", push);
    CFStringRef title = NULL;
    if (push) CopyControlTitleAsCFString(push, &title);
    ui_cfstring("CNTL 128 title", title);
    if (title) CFRelease(title);
    ControlRef root = NULL, super = NULL;
    GetRootControl(w, &root);
    if (push) GetSuperControl(push, &super);
    printf("embedded in the root control %d\n", root != NULL && super == root);

    ControlRef bar = GetNewControl(129, w);
    cc_kind("CNTL 129 kind", bar);
    describe("CNTL 129", bar);
    ControlRef box = GetNewControl(130, w);
    cc_kind("CNTL 130 kind", box);
    printf("CNTL 130 variant %d, value %d\n", box ? GetControlVariant(box) : -1, box ? (int)GetControl32BitValue(box) : -1);

    ControlRef missing = GetNewControl(999, w);
    printf("missing CNTL NULL %d\n", missing == NULL);
    printf("unregistered CDEF 300 NULL %d\n", GetNewControl(131, w) == NULL);

    ControlDefSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.defType = kControlDefProcPtr;
    spec.u.defProc = NewControlDefUPP(cdef);
    OSStatus err = RegisterControlDefinition(300, &spec, NewControlCNTLToCollectionUPP(conversion));
    ControlRef custom = GetNewControl(131, w);
    printf("registered CDEF 300: register %d, control %d, conversions %d\n", (int)err, custom != NULL, conversions);
    printf("conversion: value %d min %d max %d procID %d refcon %ld title %s\n", cv_value, cv_min, cv_max, cv_proc,
           (long)cv_refcon, cv_title);
    printf("variant %d, GetControlVariant %d\n", init_variant, custom ? GetControlVariant(custom) : -1);
    DisposeWindow(w);
    return 0;
}
