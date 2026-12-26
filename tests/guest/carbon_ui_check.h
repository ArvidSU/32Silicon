#pragma once

/* Helpers shared by the carbon_windows_*, carbon_events_classic, carbon_hiobject and
   carbon_drag_toolbar guest tests. No API declarations: the tests get those from the 10.6 SDK
   headers. Windows are named by their refcon, which each test sets to a letter. */
#include <stdio.h>
#include <string.h>

#include "event_pump.h"

static inline void ui_rect(const char *label, const Rect *r)
{
    printf("%s %d %d %d %d\n", label, r->top, r->left, r->bottom, r->right);
}

static inline char ui_name(WindowRef w)
{
    if (!w) return '-';
    long refcon = (long)GetWRefCon(w);
    return refcon >= 'A' && refcon <= 'Z' ? (char)refcon : '?';
}

static inline WindowRef ui_window(WindowClass cls, WindowAttributes attributes, short top, short left, short bottom,
                                  short right, char name)
{
    Rect r;
    WindowRef w = NULL;
    SetRect(&r, left, top, right, bottom);
    if (CreateNewWindow(cls, attributes, &r, &w) != noErr || !w) return NULL;
    SetWRefCon(w, (SRefCon)(long)name);
    return w;
}

/* A program is only told that it is active when it handles events. */
static inline void ui_settle(void) { pump_events(0.3); }

/* The window list from GetWindowList, front to back, as names; invisible windows in lower case.
   10.7 has a window of its own in the list; only the named ones are the test's. */
static inline void ui_list(const char *label)
{
    char text[64];
    int n = 0;
    for (WindowRef w = GetWindowList(); w && n < 60; w = GetNextWindow(w)) {
        char c = ui_name(w);
        if (c == '?') continue;
        text[n++] = IsWindowVisible(w) ? c : (char)(c + ('a' - 'A'));
    }
    text[n] = 0;
    printf("%s %s\n", label, n ? text : "(empty)");
}

static inline int ui_rect_inside(const Rect *inner, const Rect *outer)
{
    return inner->top >= outer->top && inner->left >= outer->left && inner->bottom <= outer->bottom &&
           inner->right <= outer->right;
}

static inline void ui_cfstring(const char *label, CFStringRef s)
{
    char text[256] = "(null)";
    if (s) CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s %s\n", label, text);
}
