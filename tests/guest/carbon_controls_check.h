/* Helpers shared by the carbon_controls_*, carbon_hiview and carbon_appearance guest tests
   (docs/specs/carbon-controls.md). No API declarations: the tests get those from the 10.6 SDK
   headers. Points posted as mouse events are global; the tests convert from local coordinates
   with the window's content rectangle. */
#include <stdio.h>
#include <string.h>
#include "carbon_ui_check.h"

static inline const char *cc_text(OSType t, char out[5])
{
    out[0] = (char)(t >> 24);
    out[1] = (char)(t >> 16);
    out[2] = (char)(t >> 8);
    out[3] = (char)t;
    out[4] = 0;
    for (int k = 0; k < 4; ++k)
        if (out[k] < 32 || out[k] > 126) out[k] = '.';
    return out;
}

static inline void cc_kind(const char *label, ControlRef c)
{
    ControlKind kind = {0, 0};
    char a[5], b[5];
    OSStatus err = c ? GetControlKind(c, &kind) : -1;
    printf("%s %s %s%s\n", label, cc_text(kind.signature, a), cc_text(kind.kind, b), err ? " (error)" : "");
}

static inline void cc_post_mouse(UInt32 kind, short h, short v, UInt32 modifiers)
{
    EventRef e = NULL;
    if (CreateEvent(NULL, kEventClassMouse, kind, GetCurrentEventTime(), kEventAttributeUserEvent, &e) != noErr) return;
    HIPoint p = {h, v};
    EventMouseButton button = kEventMouseButtonPrimary;
    UInt32 clicks = 1;
    SetEventParameter(e, kEventParamMouseLocation, typeHIPoint, sizeof(p), &p);
    if (kind != kEventMouseMoved) SetEventParameter(e, kEventParamMouseButton, typeMouseButton, sizeof(button), &button);
    SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
    if (kind == kEventMouseDown || kind == kEventMouseUp)
        SetEventParameter(e, kEventParamClickCount, typeUInt32, sizeof(clicks), &clicks);
    PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
    ReleaseEvent(e);
}

/* The centre of a control's frame, in the window's local (port) coordinates. */
static inline Point cc_centre(ControlRef c)
{
    Rect r = {0, 0, 0, 0};
    if (c) GetControlBounds(c, &r);
    Point p = {(short)((r.top + r.bottom) / 2), (short)((r.left + r.right) / 2)};
    return p;
}

/* A local point of window w as a global point. */
static inline Point cc_global(WindowRef w, Point local)
{
    Rect content = {0, 0, 0, 0};
    GetWindowBounds(w, kWindowContentRgn, &content);
    Point p = {(short)(local.v + content.top), (short)(local.h + content.left)};
    return p;
}

static inline int cc_region_centre(ControlRef c, ControlPartCode part, Point *out)
{
    RgnHandle rgn = NewRgn();
    Rect box = {0, 0, 0, 0};
    OSStatus err = rgn ? GetControlRegion(c, part, rgn) : -1;
    if (rgn) GetRegionBounds(rgn, &box);
    if (rgn) DisposeRgn(rgn);
    out->v = (short)((box.top + box.bottom) / 2);
    out->h = (short)((box.left + box.right) / 2);
    return err == noErr && box.bottom > box.top && box.right > box.left;
}

/* A Pascal string (the tests are built without -fpascal-strings); four buffers in rotation. */
static inline ConstStr255Param cc_pstr(const char *s)
{
    static unsigned char buffers[4][256];
    static int next;
    unsigned char *b = buffers[next++ & 3];
    size_t n = strlen(s);
    if (n > 255) n = 255;
    b[0] = (unsigned char)n;
    memcpy(b + 1, s, n);
    return b;
}

static inline void cc_flush(void) { FlushEventQueue(GetMainEventQueue()); }
