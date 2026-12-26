/* Helpers shared by the carbon_textedit*, carbon_dialogs*, carbon_lists and carbon_tsm guest tests
   and app_carbon_dialog_resources (docs/specs/carbon-dialogs.md). No API declarations: the tests
   get those from the 10.6 SDK headers. Input is posted to the main queue as Carbon events at
   global coordinates; every blocking call runs under a watchdog timer, so a call that never
   returns ends the program with a "watchdog" line instead of hanging. */
#include <stdlib.h>
#include "carbon_controls_check.h"

enum {
    dt_key_a = 0, dt_key_s = 1, dt_key_d = 2, dt_key_f = 3, dt_key_h = 4, dt_key_g = 5, dt_key_z = 6, dt_key_x = 7,
    dt_key_c = 8, dt_key_v = 9, dt_key_b = 11, dt_key_q = 12, dt_key_w = 13, dt_key_e = 14, dt_key_r = 15,
    dt_key_y = 16, dt_key_t = 17, dt_key_o = 31, dt_key_u = 32, dt_key_i = 34, dt_key_p = 35, dt_key_l = 37,
    dt_key_return = 36, dt_key_tab = 48, dt_key_delete = 51, dt_key_escape = 53, dt_key_period = 47,
    dt_key_enter = 76, dt_key_forward_delete = 117, dt_key_left = 123, dt_key_right = 124, dt_key_down = 125,
    dt_key_up = 126
};

static const char *dt_watch_label = "start";

static pascal void dt_watchdog(EventLoopTimerRef timer, void *data)
{
    (void)timer;
    (void)data;
    printf("watchdog: no return from %s\n", dt_watch_label);
    fflush(stdout);
    exit(3);
}

/* Arms a one-shot watchdog for the next blocking call; each call re-arms it for 8 seconds. */
static inline void dt_watch(const char *label)
{
    static EventLoopTimerRef timer;
    dt_watch_label = label;
    if (!timer)
        InstallEventLoopTimer(GetMainEventLoop(), 8.0, 0, NewEventLoopTimerUPP(dt_watchdog), NULL, &timer);
    else
        SetEventLoopTimerNextFireTime(timer, 8.0);
}

static inline void dt_post_key(char ch, UInt32 code, UInt32 modifiers)
{
    UInt32 kinds[2] = {kEventRawKeyDown, kEventRawKeyUp};
    for (int k = 0; k < 2; ++k) {
        EventRef e = NULL;
        if (CreateEvent(NULL, kEventClassKeyboard, kinds[k], GetCurrentEventTime(), kEventAttributeUserEvent, &e))
            continue;
        UniChar u = (UniChar)(unsigned char)ch;
        SetEventParameter(e, kEventParamKeyMacCharCodes, typeChar, 1, &ch);
        SetEventParameter(e, kEventParamKeyUnicodes, typeUnicodeText, sizeof(u), &u);
        SetEventParameter(e, kEventParamKeyCode, typeUInt32, sizeof(code), &code);
        SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
        PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
        ReleaseEvent(e);
    }
}

/* The same after a delay, for alerts, which drop the events that were queued before they opened. */
static struct { char ch; UInt32 code, modifiers; EventLoopTimerRef timer; } dt_later;

static pascal void dt_later_fired(EventLoopTimerRef timer, void *data)
{
    (void)timer;
    (void)data;
    dt_later.timer = NULL;
    dt_post_key(dt_later.ch, dt_later.code, dt_later.modifiers);
}

static inline void dt_post_key_later(char ch, UInt32 code, UInt32 modifiers)
{
    dt_later.ch = ch;
    dt_later.code = code;
    dt_later.modifiers = modifiers;
    InstallEventLoopTimer(GetMainEventLoop(), 0.4, 0, NewEventLoopTimerUPP(dt_later_fired), NULL, &dt_later.timer);
}

static inline void dt_cancel_later(void)
{
    if (dt_later.timer) RemoveEventLoopTimer(dt_later.timer);
    dt_later.timer = NULL;
}

static inline void dt_post_text(const char *s)
{
    static const signed char codes[26] = {0, 11, 8, 2, 14, 3, 5, 4, 34, 38, 40, 37, 46,
                                          45, 31, 35, 12, 15, 1, 17, 32, 9, 13, 7, 16, 6};
    for (; *s; ++s) {
        char c = *s;
        UInt32 code = (c >= 'a' && c <= 'z') ? (UInt32)codes[c - 'a'] : (c >= 'A' && c <= 'Z') ? (UInt32)codes[c - 'A'] : 49;
        dt_post_key(c, code, (c >= 'A' && c <= 'Z') ? shiftKey : 0);
    }
}

static inline void dt_post_mouse(UInt32 kind, Point global, UInt32 modifiers, UInt32 clicks)
{
    EventRef e = NULL;
    if (CreateEvent(NULL, kEventClassMouse, kind, GetCurrentEventTime(), kEventAttributeUserEvent, &e)) return;
    HIPoint p = {global.h, global.v};
    EventMouseButton button = kEventMouseButtonPrimary;
    SetEventParameter(e, kEventParamMouseLocation, typeHIPoint, sizeof(p), &p);
    if (kind != kEventMouseMoved) SetEventParameter(e, kEventParamMouseButton, typeMouseButton, sizeof(button), &button);
    SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof(modifiers), &modifiers);
    if (kind == kEventMouseDown || kind == kEventMouseUp)
        SetEventParameter(e, kEventParamClickCount, typeUInt32, sizeof(clicks), &clicks);
    PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard);
    ReleaseEvent(e);
}

/* A local point of window w (port origin 0, 0) as a global point. */
static inline Point dt_global(WindowRef w, short h, short v)
{
    Point local = {v, h};
    return cc_global(w, local);
}

/* Posts a mouse-down and a mouse-up at local point (h, v) of w. */
static inline void dt_click(WindowRef w, short h, short v, UInt32 modifiers, UInt32 clicks)
{
    Point g = dt_global(w, h, v);
    dt_post_mouse(kEventMouseDown, g, modifiers, clicks);
    dt_post_mouse(kEventMouseUp, g, modifiers, clicks);
}

/* Takes the next mouse-down from the queue the classic way, as an application's event loop
   does before it calls TEClick or LClick. Returns whether one was there. */
static inline Boolean dt_take_mouse_down(void)
{
    EventRecord e;
    memset(&e, 0, sizeof(e));
    return WaitNextEvent(mDownMask, &e, 0, NULL) && e.what == mouseDown;
}

static inline void dt_pstring(const char *label, ConstStr255Param s)
{
    char text[256];
    int n = s ? s[0] : 0;
    if (s) memcpy(text, s + 1, (size_t)n);
    text[n] = 0;
    printf("%s \"%s\"\n", label, text);
}

static inline void dt_handle_text(Handle h, long length, char *out, int size)
{
    out[0] = 0;
    if (!h || !*h) return;
    long n = length < 0 ? GetHandleSize(h) : length;
    if (n > size - 1) n = size - 1;
    if (n < 0) n = 0;
    memcpy(out, *h, (size_t)n);
    out[n] = 0;
}

/* The text of a dialog item, through GetDialogItem and GetDialogItemText. */
static inline void dt_item_text(DialogRef d, DialogItemIndex item, char *out)
{
    DialogItemType type = 0;
    Handle h = NULL;
    Rect box = {0, 0, 0, 0};
    Str255 s;
    s[0] = 0;
    out[0] = 0;
    if (!d) return;
    GetDialogItem(d, item, &type, &h, &box);
    if (h) GetDialogItemText(h, s);
    memcpy(out, s + 1, s[0]);
    out[s[0]] = 0;
}

/* Builds an in-memory 'DITL' handle in native byte order from item descriptions. */
typedef struct {
    short top, left, bottom, right;
    unsigned char type;
    const char *text;  /* text items and controls; NULL for user items */
    short resID;       /* icon, picture and resource control items */
} dt_item;

static inline Handle dt_ditl(const dt_item *items, int count)
{
    Handle h = NewHandle(2);
    if (!h) return NULL;
    *(SInt16 *)*h = (SInt16)(count - 1);
    for (int k = 0; k < count; ++k) {
        unsigned char base = items[k].type & 0x7F;
        unsigned char data[260];
        int n = 0;
        if (base == kIconDialogItem || base == kPictureDialogItem || base == kResourceControlDialogItem) {
            memcpy(data, &items[k].resID, 2);
            n = 2;
        } else if (items[k].text) {
            n = (int)strlen(items[k].text);
            memcpy(data, items[k].text, (size_t)n);
        }
        long old = GetHandleSize(h);
        long size = old + 4 + 8 + 2 + n + (n & 1);
        SetHandleSize(h, size);
        char *p = *h + old;
        memset(p, 0, (size_t)(size - old));
        SInt16 rect[4] = {items[k].top, items[k].left, items[k].bottom, items[k].right};
        memcpy(p + 4, rect, 8);
        p[12] = (char)items[k].type;
        p[13] = (char)n;
        memcpy(p + 14, data, (size_t)n);
    }
    return h;
}

/* Copies the bytes of a port's pixels inside r (port-local coordinates) to out; returns the count. */
static inline long dt_grab(CGrafPtr port, const Rect *r, unsigned char *out, long cap)
{
    if (port) LockPortBits(port);
    PixMapHandle pm = port ? GetPortPixMap(port) : NULL;
    unsigned char *base = pm ? (unsigned char *)GetPixBaseAddr(pm) : NULL;
    if (!base) {
        if (port) UnlockPortBits(port);
        return 0;
    }
    long row = GetPixRowBytes(pm) & 0x3FFF, bytes = (*pm)->pixelSize / 8, n = 0;
    Rect b = (*pm)->bounds;
    for (int y = r->top; y < r->bottom; ++y) {
        for (int x = r->left; x < r->right; ++x) {
            if (y < b.top || y >= b.bottom || x < b.left || x >= b.right) continue;
            unsigned char *p = base + (y - b.top) * row + (x - b.left) * bytes;
            for (long k = 0; k < bytes && n < cap; ++k) out[n++] = p[k];
        }
    }
    UnlockPortBits(port);
    return n;
}
