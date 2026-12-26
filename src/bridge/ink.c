#include <ApplicationServices/ApplicationServices.h>

#include "bridge.h"
#include "cf.h"

#include <stdlib.h>

typedef const void *InkText;
typedef const void *InkStroke;

extern CFTypeID InkTextGetTypeID(void);
extern CFTypeID InkStrokeGetTypeID(void);
extern InkText InkTextCreateFromCFData(CFDataRef, CFIndex);
extern CFIndex InkTextFlatten(InkText, CFMutableDataRef, CFIndex);
extern InkText InkTextCopy(InkText);
extern CFIndex InkTextAlternatesCount(InkText);
extern CFStringRef InkTextCreateCFString(InkText, CFIndex);
extern CGRect InkTextBounds(InkText);
extern void InkTextDraw(InkText, CGContextRef, const CGRect *, uint32_t);
extern InkStroke InkTextGetStroke(InkText, CFIndex);
extern CFIndex InkTextGetStrokeCount(InkText);
extern UInt32 InkTextKeyModifiers(InkText);
extern CFIndex InkStrokeGetPointCount(InkStroke);
extern void *InkStrokeGetPoints(InkStroke, void *);

enum { kInkWriteNowhere = 'nowh' };

#pragma pack(push, 2)
struct host_ink_point {
    double x, y;
    uint8_t tablet[32];
    uint32_t modifiers;
};
#pragma pack(pop)

enum { GUEST_POINT = 44 };

static InkText text_arg(struct gcall *c, unsigned i)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return o && CFGetTypeID(o) == InkTextGetTypeID() ? o : NULL;
}

static InkStroke stroke_arg(struct gcall *c, unsigned i)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return o && CFGetTypeID(o) == InkStrokeGetTypeID() ? o : NULL;
}

BRIDGE(b_InkTextGetTypeID) { R32(c, (uint32_t)InkTextGetTypeID()); }
BRIDGE(b_InkStrokeGetTypeID) { R32(c, (uint32_t)InkStrokeGetTypeID()); }
BRIDGE(b_InkUserWritingMode) { R32(c, kInkWriteNowhere); }
BRIDGE(b_InkIsPhraseInProgress) { R32(c, 0); }

BRIDGE(b_InkNothing) {}

BRIDGE(b_InkTextCreateFromCFData)
{
    CFTypeRef d = A(c, 0) ? s32_cf_from_guest(A(c, 0)) : NULL;
    if (!d || CFGetTypeID(d) != CFDataGetTypeID() || (int32_t)A(c, 1) < 0) {
        R32(c, 0);
        return;
    }
    R32(c, cf_give(InkTextCreateFromCFData((CFDataRef)d, (CFIndex)(int32_t)A(c, 1))));
}

BRIDGE(b_InkTextFlatten)
{
    InkText t = text_arg(c, 0);
    CFTypeRef d = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    if (!t || !d || CFGetTypeID(d) != CFDataGetTypeID()) {
        R32(c, 0);
        return;
    }
    R32(c, (uint32_t)InkTextFlatten(t, (CFMutableDataRef)d, (CFIndex)(int32_t)A(c, 2)));
}

BRIDGE(b_InkTextCopy)
{
    InkText t = text_arg(c, 0);
    R32(c, t ? cf_give(InkTextCopy(t)) : 0);
}

BRIDGE(b_InkTextAlternatesCount)
{
    InkText t = text_arg(c, 0);
    R32(c, t ? (uint32_t)InkTextAlternatesCount(t) : 0);
}

BRIDGE(b_InkTextCreateCFString)
{
    InkText t = text_arg(c, 0);
    R32(c, t ? cf_give(InkTextCreateCFString(t, (CFIndex)(int32_t)A(c, 1))) : 0);
}

BRIDGE(b_InkTextBounds)
{
    uint32_t out = A(c, 0);
    CFTypeRef o = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    CGRect r = o && CFGetTypeID(o) == InkTextGetTypeID() ? InkTextBounds(o) : CGRectZero;
    float f[4] = {(float)r.origin.x, (float)r.origin.y, (float)r.size.width, (float)r.size.height};
    if (out) memcpy(g2h(out), f, 16);
    c->pop = 4;
    R32(c, out);
}

BRIDGE(b_InkTextDraw)
{
    InkText t = text_arg(c, 0);
    CFTypeRef ctx = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    if (!t || !ctx || CFGetTypeID(ctx) != CGContextGetTypeID()) return;
    CGRect r;
    if (A(c, 2)) {
        float f[4];
        memcpy(f, g2h(A(c, 2)), 16);
        r = CGRectMake(f[0], f[1], f[2], f[3]);
    }
    InkTextDraw(t, (CGContextRef)ctx, A(c, 2) ? &r : NULL, A(c, 3));
}

BRIDGE(b_InkTextGetStroke)
{
    InkText t = text_arg(c, 0);
    R32(c, t ? s32_cf_to_guest(InkTextGetStroke(t, (CFIndex)(int32_t)A(c, 1))) : 0);
}

BRIDGE(b_InkTextGetStrokeCount)
{
    InkText t = text_arg(c, 0);
    R32(c, t ? (uint32_t)InkTextGetStrokeCount(t) : 0);
}

BRIDGE(b_InkTextKeyModifiers)
{
    InkText t = text_arg(c, 0);
    R32(c, t ? (uint32_t)InkTextKeyModifiers(t) : 0);
}

BRIDGE(b_InkStrokeGetPointCount)
{
    InkStroke s = stroke_arg(c, 0);
    R32(c, s ? (uint32_t)InkStrokeGetPointCount(s) : 0);
}

BRIDGE(b_InkStrokeGetPoints)
{
    InkStroke s = stroke_arg(c, 0);
    uint32_t out = A(c, 1);
    CFIndex n = s ? InkStrokeGetPointCount(s) : 0;
    if (s && out && n > 0) {
        struct host_ink_point *p = calloc((size_t)n, sizeof(*p));
        InkStrokeGetPoints(s, p);
        for (CFIndex k = 0; k < n; ++k) {
            uint8_t *g = g2h(out + (uint32_t)k * GUEST_POINT);
            float xy[2] = {(float)p[k].x, (float)p[k].y};
            memcpy(g, xy, 8);
            memcpy(g + 8, p[k].tablet, 32);
            memcpy(g + 40, &p[k].modifiers, 4);
        }
        free(p);
    }
    R32(c, out);
}

static const struct bridge_def defs[] = {
    BFN("_InkTextGetTypeID", b_InkTextGetTypeID),
    BFN("_InkStrokeGetTypeID", b_InkStrokeGetTypeID),
    BFN("_InkUserWritingMode", b_InkUserWritingMode),
    BFN("_InkIsPhraseInProgress", b_InkIsPhraseInProgress),
    BFN("_InkSetApplicationWritingMode", b_InkNothing),
    BFN("_InkSetApplicationRecognitionMode", b_InkNothing),
    BFN("_InkSetDrawingMode", b_InkNothing),
    BFN("_InkSetPhraseTerminationMode", b_InkNothing),
    BFN("_InkAddStrokeToCurrentPhrase", b_InkNothing),
    BFN("_InkTerminateCurrentPhrase", b_InkNothing),
    BFN("_InkTextCreateFromCFData", b_InkTextCreateFromCFData),
    BFN("_InkTextFlatten", b_InkTextFlatten),
    BFN("_InkTextCopy", b_InkTextCopy),
    BFN("_InkTextAlternatesCount", b_InkTextAlternatesCount),
    BFN("_InkTextCreateCFString", b_InkTextCreateCFString),
    BFN("_InkTextBounds", b_InkTextBounds),
    BFN("_InkTextDraw", b_InkTextDraw),
    BFN("_InkTextGetStroke", b_InkTextGetStroke),
    BFN("_InkTextGetStrokeCount", b_InkTextGetStrokeCount),
    BFN("_InkTextKeyModifiers", b_InkTextKeyModifiers),
    BFN("_InkStrokeGetPointCount", b_InkStrokeGetPointCount),
    BFN("_InkStrokeGetPoints", b_InkStrokeGetPoints),
};

void ink_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
