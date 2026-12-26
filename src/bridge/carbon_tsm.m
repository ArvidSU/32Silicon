#import "carbon_controls.h"

#include "carbon_dialogs.h"
#include "cf.h"
#include "../log.h"

#include <objc/runtime.h>
#include <pthread.h>

enum {
    E_INVALID_DOC = -2505,
    E_NOT_ACTIVE = -2507,
    E_NO_OPEN_TS = -2508,
    E_TS_NOT_FOUND = -2510,
    E_TS_NOT_OPEN = -2514,
    E_UNSUPPORTED_TYPE = -2518,
    E_DEFAULT_NOT_IM = -2524,
    E_PROP_NOT_FOUND = -2528,
    E_PROP_UNSUPPORTED = -2531,
    E_IM_NOT_FOUND = -2501,
    E_UNSUP_SCRIPT = -2500,
};

enum { T_TSVC = 'tsvc', T_TMTE = 'tmTE', T_UDOC = 'udoc' };
enum { P_REFCON = 'refc', P_UNICODE_WINDOW = 'dpub', P_FLOATING = 'uswm', P_ACCESS = 'dapy', P_INPUT_MODE = 'imim',
       P_OVERRIDE = 'inis', P_ENABLED = 'enis' };

struct prop {
    uint32_t tag;
    uint8_t *data;
    uint32_t size;
    CFTypeRef cf;
    int readonly;
};

struct tsmdoc {
    uint32_t ref;
    uint32_t types[8];
    int ntypes;
    uint32_t refcon;
    struct prop *props;
    int nprops;
    int use_window;
    uint32_t inline_window;
    struct qrgn *inline_rgn;
    int session;
    CFMutableStringRef text;
    int32_t area_start;
    uint32_t tsmte;
    uint32_t handler;
    struct tsmdoc *next;
};

static void post_classic_keys(CFStringRef text);

static struct tsmdoc *docs;
static struct tsmdoc *active;
static int global_window;
static uint32_t te_handler_cb;

static struct tsmdoc *doc_of(uint32_t ref)
{
    if (!ref) return NULL;
    for (struct tsmdoc *d = docs; d; d = d->next) {
        if (d->ref == ref) return d;
    }
    return NULL;
}

static struct prop *find_prop(struct tsmdoc *d, uint32_t tag)
{
    for (int k = 0; k < d->nprops; ++k) {
        if (d->props[k].tag == tag) return &d->props[k];
    }
    return NULL;
}

static int cf_tag(uint32_t tag) { return tag == P_INPUT_MODE || tag == P_OVERRIDE || tag == P_ENABLED; }

static struct prop *add_prop(struct tsmdoc *d, uint32_t tag)
{
    struct prop *p = find_prop(d, tag);
    if (p) {
        free(p->data);
        if (p->cf) CFRelease(p->cf);
        p->data = NULL;
        p->cf = NULL;
        p->size = 0;
        return p;
    }
    d->props = realloc(d->props, sizeof(*d->props) * (size_t)(d->nprops + 1));
    p = &d->props[d->nprops++];
    memset(p, 0, sizeof(*p));
    p->tag = tag;
    return p;
}

static void remove_prop(struct tsmdoc *d, uint32_t tag)
{
    for (int k = 0; k < d->nprops; ++k) {
        if (d->props[k].tag != tag) continue;
        free(d->props[k].data);
        if (d->props[k].cf) CFRelease(d->props[k].cf);
        d->props[k] = d->props[--d->nprops];
        return;
    }
}

static void set_bytes(struct tsmdoc *d, uint32_t tag, const void *bytes, uint32_t size)
{
    struct prop *p = add_prop(d, tag);
    p->size = size;
    p->data = malloc(size ? size : 1);
    if (size) memcpy(p->data, bytes, size);
}

static int has_type(struct tsmdoc *d, uint32_t type)
{
    for (int k = 0; k < d->ntypes; ++k) {
        if (d->types[k] == type) return 1;
    }
    return 0;
}

static int32_t send_text(struct tsmdoc *d, CFStringRef text, int32_t fix, int32_t caret);

static void fix_session(struct tsmdoc *d)
{
    if (!d->session) return;
    CFStringRef text = d->text ? CFStringCreateCopy(NULL, d->text) : CFSTR("");
    int32_t n = (int32_t)CFStringGetLength(text);
    if (send_text(d, text, n, n) == eventNotHandledErr) post_classic_keys(text);
    CFRelease(text);
    d->session = 0;
    if (d->text) CFStringReplaceAll(d->text, CFSTR(""));
}

static void install_te_handler(struct tsmdoc *d);
static void remove_te_handler(struct tsmdoc *d);

static void deactivate(struct tsmdoc *d)
{
    if (active != d) return;
    remove_te_handler(d);
    active = NULL;
}

static void adopt_text_input_client(void);

static void activate(struct tsmdoc *d)
{
    if (active == d) return;
    if (active) deactivate(active);
    active = d;
    if (d->tsmte) install_te_handler(d);
    if (!s32_headless() && !d->use_window && (has_type(d, T_UDOC) || has_type(d, T_TMTE))) adopt_text_input_client();
}

static void free_doc(struct tsmdoc *d)
{
    for (struct tsmdoc **link = &docs; *link; link = &(*link)->next) {
        if (*link == d) {
            *link = d->next;
            break;
        }
    }
    for (int k = 0; k < d->nprops; ++k) {
        free(d->props[k].data);
        if (d->props[k].cf) CFRelease(d->props[k].cf);
    }
    free(d->props);
    if (d->inline_rgn) wm_rgn_free(d->inline_rgn);
    if (d->text) CFRelease(d->text);
    if (d->tsmte) s32_handle_dispose(d->tsmte);
    handle_drop(d->ref);
    free(d);
}

static struct tsmdoc *new_doc(const uint32_t *types, int n, uint32_t refcon)
{
    struct tsmdoc *d = calloc(1, sizeof(*d));
    d->ref = handle_for_opaque(d);
    d->ntypes = n > 8 ? 8 : n;
    memcpy(d->types, types, sizeof(uint32_t) * (size_t)d->ntypes);
    d->refcon = refcon;
    d->text = CFStringCreateMutable(NULL, 0);
    for (int k = 0; k < d->ntypes; ++k) {
        struct prop *p = add_prop(d, d->types[k]);
        p->readonly = 1;
    }
    set_bytes(d, P_REFCON, &refcon, 4);
    if (has_type(d, T_UDOC)) set_bytes(d, P_UNICODE_WINDOW, &(uint32_t){1}, 4);
    d->use_window = global_window;
    d->next = docs;
    docs = d;
    return d;
}

BRIDGE(b_NewTSMDocument)
{
    int n = (int16_t)A(c, 0);
    uint32_t list = A(c, 1), out = A(c, 2), refcon = A(c, 3);
    if (out) gw32(out, 0);
    if (n < 1 || !list || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t types[8];
    int m = n > 8 ? 8 : n;
    for (int k = 0; k < m; ++k) {
        types[k] = gr32(list + 4 * (uint32_t)k);
        if (types[k] != T_TSVC && types[k] != T_TMTE && types[k] != T_UDOC) {
            R32(c, (uint32_t)E_UNSUPPORTED_TYPE);
            return;
        }
    }
    struct tsmdoc *d = new_doc(types, m, refcon);
    if (has_type(d, T_TMTE) && refcon) {
        d->tsmte = s32_handle_new(20, 1);
        gw32(refcon, d->tsmte);
    }
    gw32(out, d->ref);
    R32(c, noErr);
}

BRIDGE(b_DeleteTSMDocument)
{
    struct tsmdoc *d = doc_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    deactivate(d);
    free_doc(d);
    R32(c, noErr);
}

BRIDGE(b_ActivateTSMDocument)
{
    struct tsmdoc *d = doc_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    activate(d);
    R32(c, noErr);
}

BRIDGE(b_DeactivateTSMDocument)
{
    struct tsmdoc *d = doc_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    if (active == d) deactivate(d);
    R32(c, noErr);
}

BRIDGE(b_FixTSMDocument)
{
    struct tsmdoc *d = doc_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    if (active != d) {
        R32(c, (uint32_t)E_NOT_ACTIVE);
        return;
    }
    fix_session(d);
    R32(c, noErr);
}

BRIDGE(b_TSMGetActiveDocument) { R32(c, active ? active->ref : 0); }

BRIDGE(b_TSMSetDocumentProperty)
{
    struct tsmdoc *d = doc_of(A(c, 0));
    uint32_t tag = A(c, 1), size = A(c, 2), data = A(c, 3);
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    struct prop *p = find_prop(d, tag);
    if (p && p->readonly) {
        R32(c, (uint32_t)E_PROP_UNSUPPORTED);
        return;
    }
    if (cf_tag(tag)) {
        CFTypeRef v = size >= 4 && data ? s32_cf_from_guest(gr32(data)) : NULL;
        p = add_prop(d, tag);
        p->cf = v ? CFRetain(v) : NULL;
        p->size = 4;
    } else {
        set_bytes(d, tag, data ? g2h(data) : (void *)"", data ? size : 0);
    }
    if (tag == P_FLOATING) d->use_window = 1;
    R32(c, noErr);
}

BRIDGE(b_TSMGetDocumentProperty)
{
    struct tsmdoc *d = doc_of(A(c, 0));
    uint32_t tag = A(c, 1), size = A(c, 2), actual = A(c, 3), buffer = A(c, 4);
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    struct prop *p = find_prop(d, tag);
    if (!p) {
        R32(c, (uint32_t)E_PROP_NOT_FOUND);
        return;
    }
    if (buffer && !size) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (actual) gw32(actual, p->size);
    if (!buffer) {
        R32(c, noErr);
        return;
    }
    if (p->cf || cf_tag(tag)) {
        if (size >= 4) gw32(buffer, p->cf ? cf_give(CFRetain(p->cf)) : 0);
    } else if (p->size) {
        memcpy(g2h(buffer), p->data, size < p->size ? size : p->size);
    }
    R32(c, noErr);
}

BRIDGE(b_TSMRemoveDocumentProperty)
{
    struct tsmdoc *d = doc_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    struct prop *p = find_prop(d, A(c, 1));
    if (!p) {
        R32(c, (uint32_t)E_PROP_NOT_FOUND);
        return;
    }
    if (p->readonly) {
        R32(c, (uint32_t)E_PROP_UNSUPPORTED);
        return;
    }
    if (A(c, 1) == P_FLOATING) d->use_window = 0;
    remove_prop(d, A(c, 1));
    R32(c, noErr);
}

static void use_window(struct tsmdoc *d, int on)
{
    d->use_window = on;
    if (on) set_bytes(d, P_FLOATING, &(uint32_t){1}, 4);
    else remove_prop(d, P_FLOATING);
}

BRIDGE(b_UseInputWindow)
{
    int on = (uint8_t)A(c, 1) != 0;
    if (!A(c, 0)) {
        global_window = on;
        for (struct tsmdoc *d = docs; d; d = d->next) d->use_window = on || find_prop(d, P_FLOATING);
        R32(c, noErr);
        return;
    }
    struct tsmdoc *d = doc_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    use_window(d, on);
    R32(c, noErr);
}

BRIDGE(b_TSMSetInlineInputRegion)
{
    struct tsmdoc *d = doc_of(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)E_INVALID_DOC);
        return;
    }
    uint32_t w = A(c, 1) ? A(c, 1) : carbon_focus_window();
    if (d->inline_rgn) wm_rgn_free(d->inline_rgn);
    d->inline_rgn = wm_rgn_new();
    d->inline_window = w;
    if (A(c, 2)) {
        wm_rgn_read(A(c, 2), d->inline_rgn);
    } else {
        struct cwindow *cw = carbon_window(w);
        int16_t r[4] = {0, 0, 0, 0};
        if (cw) {
            r[2] = (int16_t)(cw->guest[2] - cw->guest[0]);
            r[3] = (int16_t)(cw->guest[3] - cw->guest[1]);
        }
        wm_rgn_rect(d->inline_rgn, r);
    }
    R32(c, noErr);
}

uint32_t carbon_user_focus_target(void);

static void post_classic_keys(CFStringRef text)
{
    CFIndex n = CFStringGetLength(text), used = 0;
    CFStringGetBytes(text, CFRangeMake(0, n), kCFStringEncodingMacRoman, 0, false, NULL, 0, &used);
    uint8_t *bytes = malloc((size_t)used + 1);
    CFIndex out = 0;
    for (CFIndex k = 0; k < n; ++k) {
        UniChar u = CFStringGetCharacterAtIndex(text, k);
        uint8_t b = 0;
        CFIndex got = 0;
        CFStringRef one = CFStringCreateWithCharacters(NULL, &u, 1);
        CFStringGetBytes(one, CFRangeMake(0, 1), kCFStringEncodingMacRoman, 0, false, &b, 1, &got);
        CFRelease(one);
        if (got == 1) bytes[out++] = b;
    }
    for (CFIndex k = 0; k < out; ++k) {
        UniChar u = 0;
        CFStringRef one = CFStringCreateWithBytes(NULL, &bytes[k], 1, kCFStringEncodingMacRoman, false);
        if (one && CFStringGetLength(one)) u = CFStringGetCharacterAtIndex(one, 0);
        if (one) CFRelease(one);
        uint32_t down = carbon_key_event(kEventRawKeyDown, bytes[k], 0, 0, &u, 1);
        uint32_t up = carbon_key_event(kEventRawKeyUp, bytes[k], 0, 0, &u, 1);
        carbon_event_post(down);
        carbon_event_post(up);
        carbon_event_release(down);
        carbon_event_release(up);
    }
    free(bytes);
}

BRIDGE(b_SendTextInputEvent)
{
    uint32_t e = A(c, 0);
    uint32_t cls = carbon_event_class(e), kind = carbon_event_kind(e);
    if (cls != kEventClassTextInput && cls != kEventClassTSMDocumentAccess) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t slot0 = gcalloc(1, 4), window = DG0("_GetUserFocusWindow");
    if (window) DG("_GetKeyboardFocus", window, slot0);
    int focused = gr32(slot0) != 0;
    gfree(slot0);
    if (!active && !focused) {
        R32(c, (uint32_t)eventNotHandledErr);
        return;
    }
    int text = cls == kEventClassTextInput && (kind == kEventTextInputUnicodeForKeyEvent || kind == kEventTextInputUnicodeText);
    uint32_t size = 0, slot = gcalloc(1, 4), buf = 0;
    if (text && DG("_GetEventParameter", e, kEventParamTextInputSendText, typeUnicodeText, 0, 0, slot, 0) == noErr) {
        size = gr32(slot);
        buf = gcalloc(1, size ? size : 1);
        DG("_GetEventParameter", e, kEventParamTextInputSendText, typeUnicodeText, 0, size, 0, buf);
    }
    gfree(slot);
    int32_t status = eventNotHandledErr;
    if (size && kind == kEventTextInputUnicodeText) {
        uint32_t key = carbon_event_create(kEventClassTextInput, kEventTextInputUnicodeForKeyEvent, nil);
        carbon_event_set_param(key, kEventParamTextInputSendText, typeUnicodeText, size, gp(buf));
        status = carbon_send(key, carbon_user_focus_target(), 0);
        carbon_event_release(key);
    }
    if (status != noErr) status = carbon_send(e, carbon_user_focus_target(), 0);
    if (status != noErr && size) {
        CFStringRef s = CFStringCreateWithCharacters(NULL, g2h(buf), size / 2);
        if (s) {
            post_classic_keys(s);
            CFRelease(s);
        }
        status = noErr;
    }
    if (buf) gfree(buf);
    R32(c, status == noErr ? noErr : (uint32_t)eventNotHandledErr);
}

static void te_update_area(struct tsmdoc *d, uint32_t e)
{
    uint32_t rec = d->tsmte ? gr32(d->tsmte) : 0;
    uint32_t te = rec ? gr32(rec) : 0;
    if (!te || !te_valid(te)) return;
    uint32_t pre = gr32(rec + 4), post = gr32(rec + 8), flags = gr32(rec + 12), refcon = gr32(rec + 16);
    uint32_t hook_pre = 0, hook_post = 0;
    te_tsmte_procs(te, &hook_pre, &hook_post);
    if (pre) {
        uint32_t args[2] = {te, refcon};
        cpu_call(pre, args, 2);
    }
    if (hook_pre) {
        uint32_t args[2] = {te, refcon};
        cpu_call(hook_pre, args, 2);
    }
    uint32_t slot = gcalloc(1, 8), fn = bridge_lookup("_GetEventParameter");
    uint32_t size = 0;
    if (fn) {
        uint32_t args[7] = {e, kEventParamTextInputSendText, typeUnicodeText, 0, 0, slot, 0};
        if ((int32_t)cpu_call(fn, args, 7) == noErr) size = gr32(slot);
    }
    CFStringRef text = CFSTR("");
    if (size && fn) {
        uint32_t buf = gcalloc(1, size);
        uint32_t args[7] = {e, kEventParamTextInputSendText, typeUnicodeText, 0, size, 0, buf};
        cpu_call(fn, args, 7);
        text = CFStringCreateWithCharacters(NULL, g2h(buf), size / 2);
        gfree(buf);
    } else {
        CFRetain(text);
    }
    int32_t fix = 0;
    carbon_event_get_param(e, kEventParamTextInputSendFixLen, typeSInt32, 4, &fix);
    gfree(slot);
    CFIndex n = CFStringGetLength(text), used = 0;
    CFStringGetBytes(text, CFRangeMake(0, n), kCFStringEncodingMacRoman, '?', false, NULL, 0, &used);
    uint8_t *bytes = malloc((size_t)used + 1);
    CFStringGetBytes(text, CFRangeMake(0, n), kCFStringEncodingMacRoman, '?', false, bytes, used, &used);
    uint32_t tp = gr32(te);
    int32_t ss = (int16_t)gr16(tp + TE_SELSTART), se = (int16_t)gr16(tp + TE_SELEND);
    int32_t start, end;
    if (!d->session) {
        d->session = 1;
        d->area_start = ss;
        start = ss;
        end = se;
    } else {
        start = d->area_start;
        end = start + (int32_t)CFStringGetLength(d->text);
        if (end > te_length(te)) end = te_length(te);
    }
    te_replace_range(te, start, end, bytes, (int32_t)used);
    int32_t fixed = fix < 0 ? (int32_t)used : fix / 2;
    if (fixed > (int32_t)used) fixed = (int32_t)used;
    te_set_select(te, start + (int32_t)used, start + (int32_t)used);
    CFStringReplaceAll(d->text, text);
    int32_t area_start = start + fixed, area_end = start + (int32_t)used;
    if (fixed >= (int32_t)used) {
        d->session = 0;
        CFStringReplaceAll(d->text, CFSTR(""));
        area_start = area_end = -1;
    } else {
        CFStringRef rest = CFStringCreateWithSubstring(NULL, text, CFRangeMake(fixed, n - fixed));
        CFStringReplaceAll(d->text, rest);
        CFRelease(rest);
        d->area_start = start + fixed;
    }
    free(bytes);
    CFRelease(text);
    uint32_t args[7] = {te, (uint32_t)fixed, (uint32_t)area_start, (uint32_t)area_end, (uint32_t)area_start,
                        (uint32_t)area_end, refcon};
    if (post) cpu_call(post, args, 7);
    if (hook_post) cpu_call(hook_post, args, 7);
    if (flags & 1) te_sel_view(te);
}

static void b_te_handler(struct gcall *c)
{
    struct tsmdoc *d = active;
    uint32_t e = A(c, 1);
    R32(c, (uint32_t)eventNotHandledErr);
    if (!d || !d->tsmte) return;
    uint32_t rec = gr32(d->tsmte);
    uint32_t te = rec ? gr32(rec) : 0;
    if (!te || !te_valid(te)) return;
    uint32_t kind = carbon_event_kind(e);
    if (kind == kEventTextInputUpdateActiveInputArea) {
        te_update_area(d, e);
        R32(c, noErr);
    } else if (kind == kEventTextInputOffsetToPos) {
        int32_t offset = 0;
        carbon_event_get_param(e, kEventParamTextInputSendTextOffset, typeSInt32, 4, &offset);
        uint32_t pt = DG("_TEGetPoint", (uint32_t)(offset / 2), te);
        uint32_t g = gcalloc(1, 4);
        gw32(g, pt);
        uint32_t saved = ctl_current_port();
        ctl_set_current_port(gr32(gr32(te) + TE_INPORT));
        DG("_LocalToGlobal", g);
        ctl_set_current_port(saved);
        int16_t q[2] = {(int16_t)gr16(g), (int16_t)gr16(g + 2)};
        gfree(g);
        carbon_event_set_param(e, kEventParamTextInputReplyPoint, typeQDPoint, 4, q);
        int16_t lh = (int16_t)gr16(gr32(te) + TE_LINEHEIGHT);
        carbon_event_set_param(e, kEventParamTextInputReplyLineHeight, typeSInt16, 2, &lh);
        R32(c, noErr);
    } else if (kind == kEventTextInputPosToOffset) {
        double h = 0, v = 0;
        if (!carbon_event_get_point(e, kEventParamTextInputSendCurrentPoint, &h, &v)) return;
        uint32_t g = gcalloc(1, 4);
        gw16(g, (uint16_t)(int16_t)v);
        gw16(g + 2, (uint16_t)(int16_t)h);
        uint32_t saved = ctl_current_port();
        ctl_set_current_port(gr32(gr32(te) + TE_INPORT));
        DG("_GlobalToLocal", g);
        ctl_set_current_port(saved);
        int32_t off = (int16_t)DG("_TEGetOffset", gr32(g), te) * 2;
        gfree(g);
        carbon_event_set_param(e, kEventParamTextInputReplyTextOffset, typeSInt32, 4, &off);
        int16_t region = 1;
        carbon_event_set_param(e, kEventParamTextInputReplyRegionClass, typeSInt16, 2, &region);
        R32(c, noErr);
    }
}

static void install_te_handler(struct tsmdoc *d)
{
    if (d->handler || !te_handler_cb) return;
    uint32_t spec = gcalloc(1, 24), slot = gcalloc(1, 4);
    uint32_t kinds[3] = {kEventTextInputUpdateActiveInputArea, kEventTextInputOffsetToPos, kEventTextInputPosToOffset};
    for (int k = 0; k < 3; ++k) {
        gw32(spec + 8 * (uint32_t)k, kEventClassTextInput);
        gw32(spec + 8 * (uint32_t)k + 4, kinds[k]);
    }
    DG("_InstallEventHandler", carbon_application_target(), te_handler_cb, 3, spec, d->ref, slot);
    d->handler = gr32(slot);
    gfree(spec);
    gfree(slot);
}

static void remove_te_handler(struct tsmdoc *d)
{
    if (!d->handler) return;
    DG("_RemoveEventHandler", d->handler);
    d->handler = 0;
}

static int32_t send_text(struct tsmdoc *d, CFStringRef text, int32_t fix, int32_t caret)
{
    uint32_t e = carbon_event_create(kEventClassTextInput, kEventTextInputUpdateActiveInputArea, nil);
    CFIndex n = CFStringGetLength(text);
    UniChar *units = malloc(sizeof(UniChar) * (size_t)(n ? n : 1));
    CFStringGetCharacters(text, CFRangeMake(0, n), units);
    carbon_event_set_param(e, kEventParamTextInputSendText, typeUnicodeText, (uint32_t)(n * 2), units);
    free(units);
    int32_t fixlen = fix * 2;
    carbon_event_set_param(e, kEventParamTextInputSendFixLen, typeSInt32, 4, &fixlen);
    carbon_event_set_param(e, kEventParamTextInputSendRefCon, typeSInt32, 4, &d->refcon);
    uint32_t none = 0;
    carbon_event_set_param(e, kEventParamTextInputSendComponentInstance, typeComponentInstance, 4, &none);
    int16_t sl[2] = {0, 0};
    carbon_event_set_param(e, kEventParamTextInputSendSLRec, typeIntlWritingCode, 4, sl);
    uint8_t ranges[2 + 10 * 2];
    int16_t count = 1;
    memcpy(ranges, &count, 2);
    int32_t at = caret * 2;
    memcpy(ranges + 2, &at, 4);
    memcpy(ranges + 6, &at, 4);
    int16_t kind = kTSMHiliteCaretPosition;
    memcpy(ranges + 10, &kind, 2);
    carbon_event_set_param(e, kEventParamTextInputSendHiliteRng, typeTextRangeArray, 12, ranges);
    int32_t status = carbon_send(e, carbon_user_focus_target(), 0);
    carbon_event_release(e);
    return status;
}

static void ensure_callbacks(void)
{
    if (!te_handler_cb) te_handler_cb = bridge_callback(b_te_handler, "TSMTE text input handler");
}

static void tsm_dialog_created(uint32_t window)
{
    ensure_callbacks();
    uint32_t types[1] = {T_TMTE};
    struct tsmdoc *d = new_doc(types, 1, 0);
    d->tsmte = s32_handle_new(20, 1);
    uint32_t te = dlg_text_te(window);
    gw32(gr32(d->tsmte), te);
    dlg_tsm_doc(window, 1, d->ref);
    dlg_tsm_rec(window, 1, d->tsmte);
}

static int te_click_fix(uint32_t te, int16_t v, int16_t h)
{
    struct tsmdoc *d = active;
    if (!d || !d->tsmte || !d->session) return 0;
    uint32_t rec = gr32(d->tsmte);
    if (!rec || gr32(rec) != te) return 0;
    int32_t o = (int16_t)DG("_TEGetOffset", dg_point(v, h), te);
    int32_t end = d->area_start + (int32_t)CFStringGetLength(d->text);
    if (o >= d->area_start && o <= end) return 0;
    fix_session(d);
    return 1;
}

BRIDGE(b_IsTSMTEDialog) { R32(c, (uint32_t)dlg_is_tsmte(A(c, 0))); }
BRIDGE(b_GetTSMTEDialogDocumentID) { R32(c, dlg_tsm_doc(A(c, 0), 0, 0)); }
BRIDGE(b_GetTSMTEDialogTSMTERecHandle) { R32(c, dlg_tsm_rec(A(c, 0), 0, 0)); }

BRIDGE(b_SetTSMTEDialogDocumentID)
{
    if (dlg_is_tsmte(A(c, 0))) dlg_tsm_doc(A(c, 0), 1, A(c, 1));
}

BRIDGE(b_SetTSMTEDialogTSMTERecHandle)
{
    if (dlg_is_tsmte(A(c, 0))) dlg_tsm_rec(A(c, 0), 1, A(c, 1));
}

enum { ROMAN_EURO = 0x20000, CYRILLIC_EURO = 0x30007, GREEK_EURO = 0x20006 };

static const uint32_t encodings[] = {ROMAN_EURO,
                                     kTextEncodingMacSymbol,
                                     kTextEncodingMacDingbats,
                                     CYRILLIC_EURO,
                                     kTextEncodingMacCentralEurRoman,
                                     GREEK_EURO,
                                     kTextEncodingMacHebrew,
                                     kTextEncodingMacArabic,
                                     kTextEncodingMacThai,
                                     kTextEncodingMacDevanagari,
                                     kTextEncodingMacGurmukhi,
                                     kTextEncodingMacGujarati,
                                     kTextEncodingMacJapanese,
                                     kTextEncodingMacChineseSimp,
                                     kTextEncodingMacChineseTrad,
                                     kTextEncodingMacKorean};

static uint8_t roman_loose(CFStringRef s, CFRange r, uint8_t *mark)
{
    static const struct { UniChar mark; uint8_t code; } marks[] = {
        {0x0302, 0xF6}, {0x0303, 0xF7}, {0x0304, 0xF8}, {0x0306, 0xF9}, {0x0307, 0xFA}, {0x030A, 0xFB},
        {0x0327, 0xFC}, {0x030B, 0xFD}, {0x0328, 0xFE}, {0x030C, 0xFF},
    };
    *mark = 0;
    CFStringRef one = CFStringCreateWithSubstring(NULL, s, r);
    CFMutableStringRef m = CFStringCreateMutableCopy(NULL, 0, one);
    CFRelease(one);
    CFStringNormalize(m, kCFStringNormalizationFormD);
    uint8_t base = '?';
    if (CFStringGetLength(m) == 2 && CFStringGetCharacterAtIndex(m, 0) < 0x80) {
        for (size_t k = 0; k < sizeof(marks) / sizeof(marks[0]); ++k) {
            if (CFStringGetCharacterAtIndex(m, 1) != marks[k].mark) continue;
            base = (uint8_t)CFStringGetCharacterAtIndex(m, 0);
            *mark = marks[k].code;
        }
    }
    CFRelease(m);
    return base;
}

static CFIndex leading_run(CFStringRef s, CFStringEncoding enc)
{
    CFIndex n = CFStringGetLength(s), k = 0;
    while (k < n) {
        CFRange r = CFStringGetRangeOfComposedCharactersAtIndex(s, k);
        CFIndex used = 0;
        CFIndex got = CFStringGetBytes(s, r, enc, 0, false, NULL, 0, &used);
        if (got != r.length) break;
        k = r.location + r.length;
    }
    return k;
}

int32_t tsm_text_bytes(CFStringRef s, uint8_t *out, uint32_t max, uint32_t *length, uint32_t *encoding)
{
    CFMutableStringRef str = CFStringCreateMutableCopy(NULL, 0, s);
    CFStringNormalize(str, kCFStringNormalizationFormC);
    CFIndex n = CFStringGetLength(str), k = 0;
    uint32_t enc = ROMAN_EURO, total = 0;
    for (size_t j = 0; j < sizeof(encodings) / sizeof(encodings[0]); ++j) {
        if (leading_run(str, encodings[j] & 0xFFFF) != n) continue;
        enc = encodings[j];
        break;
    }
    int32_t status = noErr;
    while (k < n) {
        CFRange r = CFStringGetRangeOfComposedCharactersAtIndex(str, k);
        uint8_t bytes[32], mark;
        CFIndex used = 0;
        if (CFStringGetBytes(str, r, enc & 0xFFFF, 0, false, bytes, sizeof(bytes), &used) != r.length) {
            bytes[0] = roman_loose(str, r, &mark);
            bytes[1] = mark;
            used = mark ? 2 : 1;
        }
        if (total + (uint32_t)used > max) {
            status = kTECOutputBufferFullStatus;
            break;
        }
        memcpy(out + total, bytes, (size_t)used);
        total += (uint32_t)used;
        k = r.location + r.length;
    }
    CFRelease(str);
    *length = total;
    *encoding = n ? enc : 0;
    return status;
}

BRIDGE(b_GetTextAndEncodingFromCFString)
{
    CFTypeRef s = s32_cf_from_guest(A(c, 0));
    if (!s || CFGetTypeID(s) != CFStringGetTypeID() || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t length, encoding;
    int32_t status = tsm_text_bytes(s, AP(c, 1), A(c, 2), &length, &encoding);
    if (A(c, 3)) gw32(A(c, 3), length);
    if (A(c, 4) && status == noErr) gw32(A(c, 4), encoding);
    R32(c, (uint32_t)status);
}

BRIDGE(b_OpenTextService)
{
    if (A(c, 2)) gw32(A(c, 2), 0);
    R32(c, (uint32_t)(doc_of(A(c, 0)) ? invalidComponentID : E_INVALID_DOC));
}

BRIDGE(b_CloseTextService) { R32(c, (uint32_t)(doc_of(A(c, 0)) ? E_NO_OPEN_TS : E_INVALID_DOC)); }
BRIDGE(b_SendAEFromTSMComponent) { R32(c, (uint32_t)E_NO_OPEN_TS); }

BRIDGE(b_GetDefaultInputMethod)
{
    if (A(c, 0)) gw32(A(c, 0), 0);
    R32(c, (uint32_t)E_DEFAULT_NOT_IM);
}

BRIDGE(b_GetDefaultInputMethodOfClass)
{
    if (A(c, 0)) gw32(A(c, 0), 0);
    R32(c, (uint32_t)(A(c, 2) == 'inpm' ? E_DEFAULT_NOT_IM : paramErr));
}

BRIDGE(b_SetDefaultInputMethod) { R32(c, (uint32_t)E_IM_NOT_FOUND); }
BRIDGE(b_SetDefaultInputMethodOfClass) { R32(c, (uint32_t)(A(c, 2) == 'inpm' ? E_IM_NOT_FOUND : paramErr)); }
BRIDGE(b_TSNotFound) { R32(c, (uint32_t)E_TS_NOT_FOUND); }
BRIDGE(b_False) { R32(c, 0); }

BRIDGE(b_TSMCopyInputMethodEnabledInputModes)
{
    if (A(c, 1)) gw32(A(c, 1), 0);
    R32(c, 0);
}

BRIDGE(b_ParamErr) { R32(c, (uint32_t)paramErr); }
BRIDGE(b_Nothing) { (void)c; }

BRIDGE(b_GetServiceList)
{
    for (uint32_t k = 0; k < (uint32_t)(int16_t)A(c, 0) && A(c, 1); ++k) {
        if (gr32(A(c, 1) + 4 * k) == T_TSVC) continue;
        R32(c, (uint32_t)E_UNSUPPORTED_TYPE);
        return;
    }
    if (A(c, 2)) gw32(A(c, 2), s32_handle_new(4 + 22, 1));
    if (A(c, 3)) gw32(A(c, 3), 0);
    R32(c, noErr);
}

BRIDGE(b_GetTextServiceLanguage)
{
    if (A(c, 0)) {
        gw16(A(c, 0), 0);
        gw16(A(c, 0) + 2, 0);
    }
    R32(c, noErr);
}

BRIDGE(b_SetTextServiceLanguage)
{
    R32(c, A(c, 0) && (int16_t)gr16(A(c, 0)) == 0 ? noErr : (uint32_t)E_UNSUP_SCRIPT);
}

BRIDGE(b_TISInputSourceGetTypeID) { R32(c, (uint32_t)TISInputSourceGetTypeID()); }

static TISInputSourceRef source_arg(struct gcall *c, unsigned i)
{
    CFTypeRef s = s32_cf_from_guest(A(c, i));
    return s && CFGetTypeID(s) == TISInputSourceGetTypeID() ? (TISInputSourceRef)s : NULL;
}

BRIDGE(b_TISGetInputSourceProperty)
{
    TISInputSourceRef s = source_arg(c, 0);
    CFTypeRef key = s32_cf_from_guest(A(c, 1));
    if (!s || !key || CFGetTypeID(key) != CFStringGetTypeID()) {
        R32(c, 0);
        return;
    }
    __block void *found = NULL;
    void *value = CFEqual(key, kTISPropertyIconRef) || !s32_try_on_main(^{
        found = TISGetInputSourceProperty(s, (CFStringRef)key);
    }) ? TISGetInputSourceProperty(s, (CFStringRef)key) : found;
    if (!value) {
        R32(c, 0);
        return;
    }
    if (CFEqual(key, kTISPropertyIconRef)) {
        R32(c, handle_for_opaque(value));
        return;
    }
    RCF(c, value);
}

enum { CURRENT_KEYBOARD, CURRENT_LAYOUT, ASCII_KEYBOARD, ASCII_LAYOUT, METHOD_OVERRIDE, ASCII_LIST, NO_SLOT };

static pthread_mutex_t answers_lock = PTHREAD_MUTEX_INITIALIZER;
static CFTypeRef answers[NO_SLOT];

static void give_from_main(struct gcall *c, int slot, CFTypeRef (^make)(void))
{
    __block CFTypeRef made = NULL;
    CFTypeRef object = NULL;
    if (s32_try_on_main(^{ made = make(); })) {
        object = made;
        if (slot != NO_SLOT) {
            pthread_mutex_lock(&answers_lock);
            if (answers[slot]) CFRelease(answers[slot]);
            answers[slot] = object ? CFRetain(object) : NULL;
            pthread_mutex_unlock(&answers_lock);
        }
    } else {
        if (slot != NO_SLOT) {
            pthread_mutex_lock(&answers_lock);
            object = answers[slot] ? CFRetain(answers[slot]) : NULL;
            pthread_mutex_unlock(&answers_lock);
        }
        if (!object) object = make();
    }
    RGIVE(c, object);
}

BRIDGE(b_TISCreateInputSourceList)
{
    CFTypeRef props = A(c, 0) ? s32_cf_from_guest(A(c, 0)) : NULL;
    if (props && CFGetTypeID(props) != CFDictionaryGetTypeID()) props = NULL;
    Boolean all = (uint8_t)A(c, 1) != 0;
    give_from_main(c, NO_SLOT, ^CFTypeRef { return TISCreateInputSourceList((CFDictionaryRef)props, all); });
}

BRIDGE(b_TISCreateASCIICapableInputSourceList)
{
    give_from_main(c, ASCII_LIST, ^CFTypeRef { return TISCreateASCIICapableInputSourceList(); });
}
BRIDGE(b_TISCopyCurrentKeyboardInputSource)
{
    give_from_main(c, CURRENT_KEYBOARD, ^CFTypeRef { return TISCopyCurrentKeyboardInputSource(); });
}
BRIDGE(b_TISCopyCurrentKeyboardLayoutInputSource)
{
    give_from_main(c, CURRENT_LAYOUT, ^CFTypeRef { return TISCopyCurrentKeyboardLayoutInputSource(); });
}
BRIDGE(b_TISCopyCurrentASCIICapableKeyboardInputSource)
{
    give_from_main(c, ASCII_KEYBOARD, ^CFTypeRef { return TISCopyCurrentASCIICapableKeyboardInputSource(); });
}
BRIDGE(b_TISCopyCurrentASCIICapableKeyboardLayoutInputSource)
{
    give_from_main(c, ASCII_LAYOUT, ^CFTypeRef { return TISCopyCurrentASCIICapableKeyboardLayoutInputSource(); });
}
BRIDGE(b_TISCopyInputMethodKeyboardLayoutOverride)
{
    give_from_main(c, METHOD_OVERRIDE, ^CFTypeRef { return TISCopyInputMethodKeyboardLayoutOverride(); });
}

BRIDGE(b_TISCopyInputSourceForLanguage)
{
    CFTypeRef lang = s32_cf_from_guest(A(c, 0));
    if (!lang || CFGetTypeID(lang) != CFStringGetTypeID()) {
        R32(c, 0);
        return;
    }
    give_from_main(c, NO_SLOT, ^CFTypeRef { return TISCopyInputSourceForLanguage((CFStringRef)lang); });
}

BRIDGE(b_TISEnableInputSource)
{
    TISInputSourceRef s = source_arg(c, 0);
    __block int enabled = 0;
    if (s && !s32_try_on_main(^{ enabled = TISGetInputSourceProperty(s, kTISPropertyInputSourceIsEnabled) == kCFBooleanTrue; }))
        enabled = TISGetInputSourceProperty(s, kTISPropertyInputSourceIsEnabled) == kCFBooleanTrue;
    R32(c, enabled ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_TISSelectInputSource)
{
    TISInputSourceRef s = source_arg(c, 0);
    if (!s) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    __block OSStatus status = noErr;
    OSStatus (^choose)(void) = ^OSStatus {
        if (TISGetInputSourceProperty(s, kTISPropertyInputSourceIsSelectCapable) != kCFBooleanTrue ||
            TISGetInputSourceProperty(s, kTISPropertyInputSourceIsEnabled) != kCFBooleanTrue)
            return paramErr;
        return s32_headless() ? noErr : TISSelectInputSource(s);
    };
    if (!s32_try_on_main(^{ status = choose(); })) status = choose();
    R32(c, (uint32_t)status);
}

BRIDGE(b_TISDeselectInputSource)
{
    TISInputSourceRef s = source_arg(c, 0);
    if (!s) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    __block OSStatus status = noErr;
    if (!s32_headless() && !s32_try_on_main(^{ status = TISDeselectInputSource(s); })) status = TISDeselectInputSource(s);
    R32(c, (uint32_t)status);
}

#define TIS_CONSTANTS(X)                                                                                              \
    X(kTISPropertyInputSourceCategory) X(kTISPropertyInputSourceType) X(kTISPropertyInputSourceIsASCIICapable)       \
    X(kTISPropertyInputSourceIsEnableCapable) X(kTISPropertyInputSourceIsSelectCapable)                             \
    X(kTISPropertyInputSourceIsEnabled) X(kTISPropertyInputSourceIsSelected) X(kTISPropertyInputSourceID)            \
    X(kTISPropertyBundleID) X(kTISPropertyInputModeID) X(kTISPropertyLocalizedName)                                 \
    X(kTISPropertyInputSourceLanguages) X(kTISPropertyUnicodeKeyLayoutData) X(kTISPropertyIconRef)                  \
    X(kTISPropertyIconImageURL) X(kTISCategoryKeyboardInputSource) X(kTISCategoryPaletteInputSource)               \
    X(kTISCategoryInkInputSource) X(kTISTypeKeyboardLayout) X(kTISTypeKeyboardInputMethodWithoutModes)             \
    X(kTISTypeKeyboardInputMethodModeEnabled) X(kTISTypeKeyboardInputMode) X(kTISTypeCharacterPalette)             \
    X(kTISTypeKeyboardViewer) X(kTISTypeInk) X(kTISNotifySelectedKeyboardInputSourceChanged)                       \
    X(kTISNotifyEnabledKeyboardInputSourcesChanged)

#define TIS_INIT(sym)                                                                                                  \
    static void init_##sym(uint32_t a)                                                                                \
    {                                                                                                                 \
        cf_make_immortal(sym);                                                                                        \
        gw32(a, s32_cf_to_guest(sym));                                                                                \
    }
#define TIS_DEF(sym) BDATA("_" #sym, 4, init_##sym),

TIS_CONSTANTS(TIS_INIT)

static int tsm_wants_keys(void)
{
    struct tsmdoc *d = active;
    return d && !d->use_window && (has_type(d, T_UDOC) || has_type(d, T_TMTE));
}

static NSEvent *current_key;
static int key_consumed;

static int inline_click(NSEvent *event)
{
    struct tsmdoc *d = active;
    NSEventType t = [event type];
    if (!d || !d->session || !d->inline_rgn || (t != NSEventTypeLeftMouseDown && t != NSEventTypeLeftMouseDragged &&
                                                 t != NSEventTypeLeftMouseUp))
        return 0;
    struct cwindow *w = carbon_window(d->inline_window);
    if (!w || [event window] != w->ns) return 0;
    double gh = 0, gv = 0, left = 0, top = 0;
    carbon_screen_to_global([NSEvent mouseLocation], &gh, &gv);
    carbon_window_content_origin(w, &left, &top);
    if (!wm_rgn_contains(d->inline_rgn, (int)(gv - top), (int)(gh - left))) return 0;
    NSTextInputContext *context = [w->content inputContext];
    return context && [context handleEvent:event];
}

int s32_tsm_key(NSEvent *event);
int s32_tsm_key(NSEvent *event)
{
    if (!tsm_wants_keys()) return 0;
    if ([event type] != NSEventTypeKeyDown) return inline_click(event);
    struct cwindow *w = carbon_window(carbon_focus_window());
    NSView *view = w ? w->content : nil;
    if (!view || ![view conformsToProtocol:@protocol(NSTextInputClient)]) return 0;
    NSTextInputContext *context = [view inputContext];
    if (!context) return 0;
    current_key = event;
    key_consumed = 1;
    BOOL handled = [context handleEvent:event];
    current_key = nil;
    return handled && key_consumed;
}

static void tsm_send_marked(NSString *text, NSRange selected)
{
    struct tsmdoc *d = active;
    if (!d) return;
    d->session = 1;
    CFStringReplaceAll(d->text, (CFStringRef)text);
    uint32_t e = carbon_event_create(kEventClassTextInput, kEventTextInputUpdateActiveInputArea, nil);
    NSUInteger n = [text length];
    UniChar *units = malloc(sizeof(UniChar) * (n ? n : 1));
    [text getCharacters:units range:NSMakeRange(0, n)];
    carbon_event_set_param(e, kEventParamTextInputSendText, typeUnicodeText, (uint32_t)(n * 2), units);
    free(units);
    int32_t fix = 0;
    carbon_event_set_param(e, kEventParamTextInputSendFixLen, typeSInt32, 4, &fix);
    carbon_event_set_param(e, kEventParamTextInputSendRefCon, typeSInt32, 4, &d->refcon);
    uint8_t ranges[2 + 30];
    int16_t count = 3;
    memcpy(ranges, &count, 2);
    int32_t vals[3][2] = {{0, (int32_t)(n * 2)}, {(int32_t)(selected.location * 2), (int32_t)((selected.location + selected.length) * 2)},
                          {(int32_t)((selected.location + selected.length) * 2), (int32_t)((selected.location + selected.length) * 2)}};
    int16_t kinds[3] = {kTSMHiliteRawText, kTSMHiliteSelectedRawText, kTSMHiliteCaretPosition};
    for (int k = 0; k < 3; ++k) {
        memcpy(ranges + 2 + 10 * k, &vals[k][0], 4);
        memcpy(ranges + 6 + 10 * k, &vals[k][1], 4);
        memcpy(ranges + 10 + 10 * k, &kinds[k], 2);
    }
    carbon_event_set_param(e, kEventParamTextInputSendHiliteRng, typeTextRangeArray, sizeof(ranges), ranges);
    carbon_send(e, carbon_user_focus_target(), 0);
    carbon_event_release(e);
}

static void tsm_insert(NSString *text)
{
    struct tsmdoc *d = active;
    if (!d) return;
    if (!d->session) {
        key_consumed = 0;
        return;
    }
    int32_t n = (int32_t)[text length];
    if (send_text(d, (CFStringRef)text, n, n) == eventNotHandledErr) post_classic_keys((CFStringRef)text);
    d->session = 0;
    CFStringReplaceAll(d->text, CFSTR(""));
}

static void m_insert(id self, SEL _cmd, id string, NSRange range)
{
    (void)self;
    (void)_cmd;
    (void)range;
    NSString *s = [string isKindOfClass:[NSAttributedString class]] ? [string string] : string;
    tsm_insert(s);
}

static void m_set_marked(id self, SEL _cmd, id string, NSRange selected, NSRange replacement)
{
    (void)self;
    (void)_cmd;
    (void)replacement;
    NSString *s = [string isKindOfClass:[NSAttributedString class]] ? [string string] : string;
    if (![s length] && active && !active->session) {
        key_consumed = 0;
        return;
    }
    tsm_send_marked(s, selected);
}

static void m_unmark(id self, SEL _cmd)
{
    (void)self;
    (void)_cmd;
    if (active) fix_session(active);
}

static NSRange m_selected(id self, SEL _cmd)
{
    (void)self;
    (void)_cmd;
    return NSMakeRange(active ? (NSUInteger)CFStringGetLength(active->text) : 0, 0);
}

static NSRange m_marked(id self, SEL _cmd)
{
    (void)self;
    (void)_cmd;
    if (!active || !active->session) return NSMakeRange(NSNotFound, 0);
    return NSMakeRange(0, (NSUInteger)CFStringGetLength(active->text));
}

static BOOL m_has_marked(id self, SEL _cmd)
{
    (void)self;
    (void)_cmd;
    return active && active->session;
}

static NSAttributedString *m_substring(id self, SEL _cmd, NSRange range, NSRangePointer actual)
{
    (void)self;
    (void)_cmd;
    if (!active) return nil;
    NSString *s = (NSString *)active->text;
    NSRange r = NSIntersectionRange(range, NSMakeRange(0, [s length]));
    if (actual) *actual = r;
    return [[[NSAttributedString alloc] initWithString:[s substringWithRange:r]] autorelease];
}

static NSArray *m_valid(id self, SEL _cmd)
{
    (void)self;
    (void)_cmd;
    return @[];
}

static NSRect m_first_rect(id self, SEL _cmd, NSRange range, NSRangePointer actual)
{
    (void)_cmd;
    if (actual) *actual = range;
    NSRect r = NSZeroRect;
    uint32_t e = carbon_event_create(kEventClassTextInput, kEventTextInputOffsetToPos, nil);
    int32_t offset = (int32_t)range.location * 2;
    carbon_event_set_param(e, kEventParamTextInputSendTextOffset, typeSInt32, 4, &offset);
    if (active) carbon_event_set_param(e, kEventParamTextInputSendRefCon, typeSInt32, 4, &active->refcon);
    if (carbon_send(e, carbon_user_focus_target(), 0) == noErr) {
        int16_t q[2] = {0, 0}, lh = 16;
        carbon_event_get_param(e, kEventParamTextInputReplyPoint, typeQDPoint, 4, q);
        carbon_event_get_param(e, kEventParamTextInputReplyLineHeight, typeSInt16, 2, &lh);
        NSPoint p = carbon_global_to_screen(q[1], q[0]);
        r = NSMakeRect(p.x, p.y, 1, lh);
    } else {
        NSWindow *win = [(NSView *)self window];
        r = win ? [win frame] : NSZeroRect;
        r.size.height = 0;
    }
    carbon_event_release(e);
    return r;
}

static NSUInteger m_index(id self, SEL _cmd, NSPoint point)
{
    (void)self;
    (void)_cmd;
    double h = 0, v = 0;
    carbon_screen_to_global(point, &h, &v);
    uint32_t e = carbon_event_create(kEventClassTextInput, kEventTextInputPosToOffset, nil);
    int16_t q[2] = {(int16_t)v, (int16_t)h};
    carbon_event_set_param(e, kEventParamTextInputSendCurrentPoint, typeQDPoint, 4, q);
    NSUInteger index = NSNotFound;
    if (carbon_send(e, carbon_user_focus_target(), 0) == noErr) {
        int32_t off = 0;
        if (carbon_event_get_param(e, kEventParamTextInputReplyTextOffset, typeSInt32, 4, &off)) index = (NSUInteger)(off / 2);
    }
    carbon_event_release(e);
    return index;
}

static void m_command(id self, SEL _cmd, SEL selector)
{
    (void)self;
    (void)_cmd;
    (void)selector;
    key_consumed = 0;
}

static void adopt_text_input_client(void)
{
    Class cls = NSClassFromString(@"S32CarbonView");
    if (!cls || class_conformsToProtocol(cls, @protocol(NSTextInputClient))) return;
    class_addMethod(cls, @selector(insertText:replacementRange:), (IMP)m_insert, "v@:@{_NSRange=QQ}");
    class_addMethod(cls, @selector(setMarkedText:selectedRange:replacementRange:), (IMP)m_set_marked,
                    "v@:@{_NSRange=QQ}{_NSRange=QQ}");
    class_addMethod(cls, @selector(unmarkText), (IMP)m_unmark, "v@:");
    class_addMethod(cls, @selector(selectedRange), (IMP)m_selected, "{_NSRange=QQ}@:");
    class_addMethod(cls, @selector(markedRange), (IMP)m_marked, "{_NSRange=QQ}@:");
    class_addMethod(cls, @selector(hasMarkedText), (IMP)m_has_marked, "c@:");
    class_addMethod(cls, @selector(attributedSubstringForProposedRange:actualRange:), (IMP)m_substring,
                    "@@:{_NSRange=QQ}^{_NSRange=QQ}");
    class_addMethod(cls, @selector(validAttributesForMarkedText), (IMP)m_valid, "@@:");
    class_addMethod(cls, @selector(firstRectForCharacterRange:actualRange:), (IMP)m_first_rect,
                    "{CGRect={CGPoint=dd}{CGSize=dd}}@:{_NSRange=QQ}^{_NSRange=QQ}");
    class_addMethod(cls, @selector(characterIndexForPoint:), (IMP)m_index, "Q@:{CGPoint=dd}");
    class_addMethod(cls, @selector(doCommandBySelector:), (IMP)m_command, "v@::");
    class_addProtocol(cls, @protocol(NSTextInputClient));
}

static const struct bridge_def defs[] = {
    TIS_CONSTANTS(TIS_DEF)
    BFN("_NewTSMDocument", b_NewTSMDocument),
    BFN("_DeleteTSMDocument", b_DeleteTSMDocument),
    BFN("_ActivateTSMDocument", b_ActivateTSMDocument),
    BFN("_DeactivateTSMDocument", b_DeactivateTSMDocument),
    BFN("_FixTSMDocument", b_FixTSMDocument),
    BFN("_TSMGetActiveDocument", b_TSMGetActiveDocument),
    BFN("_TSMSetDocumentProperty", b_TSMSetDocumentProperty),
    BFN("_TSMGetDocumentProperty", b_TSMGetDocumentProperty),
    BFN("_TSMRemoveDocumentProperty", b_TSMRemoveDocumentProperty),
    BFN("_UseInputWindow", b_UseInputWindow),
    BFN("_SendTextInputEvent", b_SendTextInputEvent),
    BFN("_TSMSetInlineInputRegion", b_TSMSetInlineInputRegion),
    BFN("_IsTSMTEDialog", b_IsTSMTEDialog),
    BFN("_GetTSMTEDialogDocumentID", b_GetTSMTEDialogDocumentID),
    BFN("_GetTSMTEDialogTSMTERecHandle", b_GetTSMTEDialogTSMTERecHandle),
    BFN("_SetTSMTEDialogDocumentID", b_SetTSMTEDialogDocumentID),
    BFN("_SetTSMTEDialogTSMTERecHandle", b_SetTSMTEDialogTSMTERecHandle),
    BFN("_GetTextAndEncodingFromCFString", b_GetTextAndEncodingFromCFString),
    BFN("_OpenTextService", b_OpenTextService),
    BFN("_CloseTextService", b_CloseTextService),
    BFN("_SendAEFromTSMComponent", b_SendAEFromTSMComponent),
    BFN("_GetDefaultInputMethod", b_GetDefaultInputMethod),
    BFN("_GetDefaultInputMethodOfClass", b_GetDefaultInputMethodOfClass),
    BFN("_SetDefaultInputMethod", b_SetDefaultInputMethod),
    BFN("_SetDefaultInputMethodOfClass", b_SetDefaultInputMethodOfClass),
    BFN("_SelectTextService", b_TSNotFound),
    BFN("_DeselectTextService", b_TSNotFound),
    BFN("_IsTextServiceSelected", b_False),
    BFN("_TSMCopyInputMethodEnabledInputModes", b_TSMCopyInputMethodEnabledInputModes),
    BFN("_TSMSelectInputMode", b_TSNotFound),
    BFN("_TISEnableInputSource", b_TISEnableInputSource),
    BFN("_TISDisableInputSource", b_ParamErr),
    BFN("_TISRegisterInputSource", b_ParamErr),
    BFN("_TISSetInputMethodKeyboardLayoutOverride", b_ParamErr),
    BFN("_NewTSMTEPreUpdateUPP", bridge_upp_new),
    BFN("_NewTSMTEPostUpdateUPP", bridge_upp_new),
    BFN("_DisposeTSMTEPreUpdateUPP", bridge_upp_dispose),
    BFN("_DisposeTSMTEPostUpdateUPP", bridge_upp_dispose),
    BFN("_InvokeTSMTEPreUpdateUPP", bridge_upp_invoke2),
    BFN("_InvokeTSMTEPostUpdateUPP", bridge_upp_invoke7),
    BFN("_GetServiceList", b_GetServiceList),
    BFN("_GetTextServiceLanguage", b_GetTextServiceLanguage),
    BFN("_SetTextServiceLanguage", b_SetTextServiceLanguage),
    BFN("_TSMInputModePaletteLoadButtons", b_Nothing),
    BFN("_TSMInputModePaletteUpdateButtons", b_Nothing),
    BFN("_TISInputSourceGetTypeID", b_TISInputSourceGetTypeID),
    BFN("_TISGetInputSourceProperty", b_TISGetInputSourceProperty),
    BFN("_TISCreateInputSourceList", b_TISCreateInputSourceList),
    BFN("_TISCreateASCIICapableInputSourceList", b_TISCreateASCIICapableInputSourceList),
    BFN("_TISCopyCurrentKeyboardInputSource", b_TISCopyCurrentKeyboardInputSource),
    BFN("_TISCopyCurrentKeyboardLayoutInputSource", b_TISCopyCurrentKeyboardLayoutInputSource),
    BFN("_TISCopyCurrentASCIICapableKeyboardInputSource", b_TISCopyCurrentASCIICapableKeyboardInputSource),
    BFN("_TISCopyCurrentASCIICapableKeyboardLayoutInputSource", b_TISCopyCurrentASCIICapableKeyboardLayoutInputSource),
    BFN("_TISCopyInputSourceForLanguage", b_TISCopyInputSourceForLanguage),
    BFN("_TISCopyInputMethodKeyboardLayoutOverride", b_TISCopyInputMethodKeyboardLayoutOverride),
    BFN("_TISSelectInputSource", b_TISSelectInputSource),
    BFN("_TISDeselectInputSource", b_TISDeselectInputSource),
};

void bridge_carbon_tsm_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
    ensure_callbacks();
    dlg_set_tsm_hook(tsm_dialog_created);
    te_set_click_hook(te_click_fix);
}
