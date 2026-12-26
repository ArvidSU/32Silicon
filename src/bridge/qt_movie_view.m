#import "carbon_controls.h"
#include "qt_movie.h"

#include <math.h>

enum {
    MV_VISIBLE = 1 << 0,
    MV_IDLE = 1 << 1,
    MV_FOCUS = 1 << 2,
    MV_EDIT = 1 << 3,
    MV_EDIT_HI = 1 << 4,
    MV_ALL = 0x1f,
    MV_STANDARD = MV_VISIBLE | MV_IDLE | MV_FOCUS,
    MV_BAR = 16,
    MV_MIN_BAR_WIDTH = 160,
    MV_PART = 1,
    MV_KIND = 'moov',
    MV_EVENT_CLASS = 'moov',
    MV_OPTIMAL_CHANGED = 1,
    MC_DO_ACTION = 0x0009,
    MC_SET_VISIBLE = 0x000e,
    MC_SET_PORT = 0x000c,
    MC_SET_BOUNDS = 0x0011,
    MC_DRAW = 0x0018,
    MC_IDLE = 0x001a,
    MC_KEY = 0x001b,
    MC_CLICK = 0x001c,
    MC_ENABLE_EDITING = 0x001d,
    MC_COPY = 0x001f,
    MC_CUT = 0x0020,
    MC_PASTE = 0x0021,
    MC_CLEAR = 0x0022,
    MC_UNDO = 0x0023,
    MC_INFO = 0x0025,
    MC_ACTION_PLAY = 8,
    MC_ACTION_SET_KEYS = 32,
    MC_ACTION_PREROLL_PLAY = 55,
    MC_TOP_LEFT = 1 << 0,
    MC_NOT_VISIBLE = 1 << 3,
    MC_INFO_UNDO = 1 << 0,
    MC_INFO_CUT = 1 << 1,
    MC_INFO_COPY = 1 << 2,
    MC_INFO_PASTE = 1 << 3,
    MC_INFO_CLEAR = 1 << 4,
    OPT_HIDE = 1 << 0,
    OPT_TOP_LEFT = 1 << 1,
    OPT_EDIT = 1 << 2,
    OPT_EDIT_HI = 1 << 3,
    OPT_KEYS = 1 << 4,
    OPT_MANUAL = 1 << 5,
    TAG_CONTROLLER = 'mc  ',
    TAG_MOVIE = 'moov',
    TAG_MANUAL = 'manu',
};

struct mview {
    uint32_t movie, mc, attributes;
    int own_movie;
    CFRunLoopTimerRef timer;
    int size[2];
};

static struct mview *mv_of(struct hiobject *v) { return ctl_view(v) ? ctl_view(v)->kd : NULL; }

static struct hiobject *movie_view(uint32_t ref)
{
    struct hiobject *v = ref ? ctl_live(ref) : NULL;
    return v && ctl_is_kind(v, MV_KIND) && mv_of(v) ? v : NULL;
}

static uint32_t guest(const char *name, const uint32_t *args, unsigned n) { return qt_toolbox(name, args, n); }

static int32_t mc_call(uint32_t mc, int16_t selector, const uint32_t *args, unsigned n)
{
    return mc ? qt_component_call(mc, selector, args, n) : badComponentInstance;
}

static int bar_shown(struct mview *d) { return d->movie && (d->attributes & MV_VISIBLE); }

static void natural_size(uint32_t movie, int *w, int *h)
{
    struct qt_movie *m = qt_movie_of(movie);
    int32_t n[4] = {0, 0, 0, 0};
    if (m) qt_movie_natural_bounds(m, n);
    *w = (n[2] - n[0]) >> 16;
    *h = (n[3] - n[1]) >> 16;
}

static void optimal_of(struct hiobject *v, float out[4])
{
    struct cview *cv = ctl_view(v);
    struct mview *d = mv_of(v);
    int w, h;
    natural_size(d->movie, &w, &h);
    out[0] = (float)cv->frame.origin.x;
    out[1] = (float)cv->frame.origin.y;
    out[2] = (float)w;
    out[3] = (float)h;
    if (!bar_shown(d)) return;
    double wide = fmax(fmax(w, MV_MIN_BAR_WIDTH), cv->frame.size.width);
    out[2] = (float)wide;
    out[3] = (float)((w > 0 ? floor(h * wide / w) : 0) + MV_BAR);
}

static void check_optimal(struct hiobject *v)
{
    struct mview *d = mv_of(v);
    int size[2];
    natural_size(d->movie, &size[0], &size[1]);
    if (!memcmp(size, d->size, sizeof(size))) return;
    memcpy(d->size, size, sizeof(size));
    float now[4];
    optimal_of(v, now);
    uint32_t event = carbon_event_create(MV_EVENT_CLASS, MV_OPTIMAL_CHANGED, nil);
    carbon_event_set_param(event, kEventParamDirectObject, typeControlRef, 4, &v->ref);
    carbon_event_set_param(event, kEventParamControlOptimalBounds, typeHIRect, 16, now);
    hiobject_retain(v);
    carbon_send(event, v->target, 0);
    hiobject_release(v);
    carbon_event_release(event);
}

static void controller_rect(struct hiobject *v, int16_t out[4])
{
    struct cview *cv = ctl_view(v);
    struct cwindow *w = ctl_window(v);
    CGRect r = cv->frame;
    if (w) {
        CGRect window = ctl_window_rect(v);
        CGPoint origin = ctl_window_to_port(w, window.origin);
        r = CGRectMake(origin.x, origin.y, window.size.width, window.size.height);
    }
    ctl_rect_to_qd(r, out);
}

static void sync_controller(struct hiobject *v)
{
    struct mview *d = mv_of(v);
    if (!d->mc) return;
    struct cwindow *w = ctl_window(v);
    if (w) {
        uint32_t port = w->port;
        mc_call(d->mc, MC_SET_PORT, &port, 1);
    }
    uint32_t visible = (d->attributes & MV_VISIBLE) != 0;
    mc_call(d->mc, MC_SET_VISIBLE, &visible, 1);
    int16_t r[4];
    controller_rect(v, r);
    uint32_t rect = gmemdup(r, 8);
    if (rect) mc_call(d->mc, MC_SET_BOUNDS, &rect, 1);
    gfree(rect);
    uint32_t keys[2] = {MC_ACTION_SET_KEYS, (d->attributes & MV_FOCUS) != 0};
    mc_call(d->mc, MC_DO_ACTION, keys, 2);
    uint32_t editing = (d->attributes & MV_EDIT) != 0;
    mc_call(d->mc, MC_ENABLE_EDITING, &editing, 1);
}

static void idle_tick(CFRunLoopTimerRef timer, void *info);

static void stop_idling(struct mview *d)
{
    if (!d->timer) return;
    CFRunLoopTimerInvalidate(d->timer);
    CFRelease(d->timer);
    d->timer = NULL;
}

static double idle_interval(void)
{
    uint32_t cell = gcalloc(1, 4);
    double seconds = 0.1;
    uint32_t args[2] = {cell, 1000};
    if (cell && !(int32_t)guest("_QTGetTimeUntilNextTask", args, 2)) seconds = (int32_t)gr32(cell) / 1000.0;
    gfree(cell);
    return fmin(fmax(seconds, 0.01), 1.0);
}

static void schedule_idling(struct hiobject *v)
{
    struct mview *d = mv_of(v);
    int want = (d->attributes & MV_IDLE) && d->mc;
    if (!want) {
        stop_idling(d);
        return;
    }
    if (d->timer) return;
    CFRunLoopTimerContext context = {0, (void *)(uintptr_t)v->ref, NULL, NULL, NULL};
    d->timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + idle_interval(), 3600, 0, 0, idle_tick, &context);
    CFRunLoopAddTimer(CFRunLoopGetMain(), d->timer, kCFRunLoopCommonModes);
}

static void idle_tick(CFRunLoopTimerRef timer, void *info)
{
    struct hiobject *v = movie_view((uint32_t)(uintptr_t)info);
    struct mview *d = v ? mv_of(v) : NULL;
    if (!d || d->timer != timer || !d->mc) return;
    hiobject_retain(v);
    mc_call(d->mc, MC_IDLE, NULL, 0);
    if (ctl_view(v) && mv_of(v) == d) {
        struct qt_movie *m = qt_movie_of(d->movie);
        if (m && qt_timebase_rate(m->timebase)) ctl_mark(v, NULL, 1);
        check_optimal(v);
        if (d->timer == timer) CFRunLoopTimerSetNextFireDate(timer, CFAbsoluteTimeGetCurrent() + idle_interval());
    }
    hiobject_release(v);
}

static void drop_controller(struct mview *d)
{
    stop_idling(d);
    if (d->mc) qt_movie_controller_dispose(d->mc);
    d->mc = 0;
}

static void drop_movie(struct mview *d)
{
    drop_controller(d);
    if (d->own_movie) guest("_DisposeMovie", &d->movie, 1);
    d->movie = 0;
    d->own_movie = 0;
}

static void set_movie(struct hiobject *v, uint32_t movie)
{
    struct mview *d = mv_of(v);
    uint32_t inactive = 0;
    drop_movie(d);
    d->own_movie = !movie;
    d->movie = movie ? movie : guest("_NewMovie", &inactive, 1);
    int16_t r[4];
    controller_rect(v, r);
    d->mc = qt_movie_controller_new(d->movie, r, MC_TOP_LEFT | ((d->attributes & MV_VISIBLE) ? 0 : MC_NOT_VISIBLE));
    sync_controller(v);
    schedule_idling(v);
    ctl_mark(v, NULL, 1);
    check_optimal(v);
}

static void set_attributes(struct hiobject *v, uint32_t attributes)
{
    struct mview *d = mv_of(v);
    d->attributes = attributes & MV_ALL;
    sync_controller(v);
    schedule_idling(v);
    ctl_mark(v, NULL, 1);
    check_optimal(v);
}

static void mv_init(struct hiobject *v)
{
    struct cview *cv = ctl_view(v);
    struct mview *d = calloc(1, sizeof(*d));
    cv->kd = d;
    d->attributes = MV_STANDARD;
    set_movie(v, 0);
}

static void mv_dispose(struct hiobject *v)
{
    struct cview *cv = v->family;
    struct mview *d = cv ? cv->kd : NULL;
    if (!d) return;
    drop_movie(d);
    free(d);
    cv->kd = NULL;
}

static CGRect bar_rect(struct hiobject *v)
{
    CGRect b = ctl_bounds(v);
    double h = fmin(MV_BAR, b.size.height);
    return CGRectMake(b.origin.x, CGRectGetMaxY(b) - h, b.size.width, h);
}

static CGRect play_button(CGRect bar) { return CGRectMake(bar.origin.x, bar.origin.y, fmin(MV_BAR, bar.size.width), bar.size.height); }

static CGRect scrub_track(CGRect bar)
{
    double left = CGRectGetMaxX(play_button(bar)) + 4, right = CGRectGetMaxX(bar) - 4;
    return CGRectMake(left, CGRectGetMidY(bar) - 2, fmax(right - left, 0), 4);
}

static double played(struct qt_movie *m)
{
    int64_t duration = m ? qt_movie_duration(m) : 0;
    if (duration <= 0) return 0;
    return fmin(fmax((double)qt_timebase_value(m->timebase, m->scale) / (double)duration, 0), 1);
}

static void grey(CGContextRef cg, double level) { CGContextSetRGBFillColor(cg, level, level, level, 1); }

static void draw_bar(CGContextRef cg, CGRect bar, struct qt_movie *m)
{
    grey(cg, 0.82);
    CGContextFillRect(cg, bar);
    grey(cg, 0.55);
    CGContextFillRect(cg, CGRectMake(bar.origin.x, bar.origin.y, bar.size.width, 1));
    CGRect button = CGRectInset(play_button(bar), 4, 4), track = scrub_track(bar);
    grey(cg, 0.25);
    if (m && qt_timebase_rate(m->timebase)) {
        double w = button.size.width / 3;
        CGContextFillRect(cg, CGRectMake(button.origin.x, button.origin.y, w, button.size.height));
        CGContextFillRect(cg, CGRectMake(CGRectGetMaxX(button) - w, button.origin.y, w, button.size.height));
    } else {
        CGContextBeginPath(cg);
        CGContextMoveToPoint(cg, CGRectGetMinX(button), CGRectGetMinY(button));
        CGContextAddLineToPoint(cg, CGRectGetMinX(button), CGRectGetMaxY(button));
        CGContextAddLineToPoint(cg, CGRectGetMaxX(button), CGRectGetMidY(button));
        CGContextClosePath(cg);
        CGContextFillPath(cg);
    }
    if (track.size.width < 1) return;
    grey(cg, 0.6);
    CGContextFillRect(cg, track);
    double x = track.origin.x + track.size.width * played(m);
    grey(cg, 0.25);
    CGContextFillRect(cg, CGRectMake(fmin(fmax(x - 1.5, track.origin.x), CGRectGetMaxX(track) - 3), bar.origin.y + 3, 3,
                                     bar.size.height - 6));
}

static void draw_frame(CGContextRef cg, struct qt_movie *m, CGRect area)
{
    int w = (int)lround(area.size.width), h = (int)lround(area.size.height);
    struct qt_image img;
    if (w < 1 || h < 1 || qt_movie_frame(m, qt_timebase_value(m->timebase, m->scale), w, h, &img)) return;
    CGImageRef image = (CGImageRef)qt_image_cgimage(&img, 0);
    qt_image_free(&img);
    if (!image) return;
    CGContextSaveGState(cg);
    if (CGContextGetCTM(cg).d < 0) {
        CGContextTranslateCTM(cg, 0, CGRectGetMaxY(area) + CGRectGetMinY(area));
        CGContextScaleCTM(cg, 1, -1);
    }
    CGContextDrawImage(cg, area, image);
    CGContextRestoreGState(cg);
    CGImageRelease(image);
}

static void mv_draw(struct hiobject *v, CGContextRef cg, int16_t part)
{
    (void)part;
    struct mview *d = mv_of(v);
    if (!d || !d->movie) return;
    struct qt_movie *m = qt_movie_of(d->movie);
    struct cwindow *w = ctl_window(v);
    if (w && !ctl_compositing(v)) {
        uint32_t window = w->ref;
        mc_call(d->mc, MC_DRAW, &window, 1);
        return;
    }
    if (!m || !cg) return;
    CGRect b = ctl_bounds(v);
    if (bar_shown(d)) b.size.height = fmax(0, b.size.height - MV_BAR);
    draw_frame(cg, m, b);
    if (bar_shown(d)) draw_bar(cg, bar_rect(v), m);
}

static int16_t mv_hit(struct hiobject *v, CGPoint p)
{
    struct mview *d = mv_of(v);
    return d && d->movie && CGRectContainsPoint(ctl_bounds(v), p) ? MV_PART : kControlNoPart;
}

static void mv_changed(struct hiobject *v, int what)
{
    if (what == CHANGE_FRAME && mv_of(v)) sync_controller(v);
}

static int16_t mv_focus(struct hiobject *v, int16_t part, int everything)
{
    (void)everything;
    struct mview *d = mv_of(v);
    if (!d || part == kControlFocusNoPart || !(d->attributes & MV_FOCUS)) return kControlFocusNoPart;
    return MV_PART;
}

static void scrub(struct hiobject *v, double x)
{
    struct mview *d = mv_of(v);
    struct qt_movie *m = d ? qt_movie_of(d->movie) : NULL;
    CGRect track = scrub_track(bar_rect(v));
    if (!m || track.size.width < 1) return;
    double fraction = fmin(fmax((x - track.origin.x) / track.size.width, 0), 1);
    uint32_t args[2] = {d->movie, (uint32_t)llround((double)qt_movie_duration(m) * fraction)};
    guest("_SetMovieTimeValue", args, 2);
    ctl_mark(v, NULL, 1);
}

static CGPoint track_local(struct hiobject *v, const struct track_event *e)
{
    struct cwindow *w = ctl_window(v);
    return ctl_event_to_local(v, ctl_window_to_event(v, ctl_global_to_window(w, e->h, e->v)));
}

static void track_bar(struct hiobject *v, CGPoint p)
{
    struct mview *d = mv_of(v);
    struct qt_movie *m = qt_movie_of(d->movie);
    if (!m) return;
    if (CGRectContainsPoint(play_button(bar_rect(v)), p)) {
        if (qt_timebase_rate(m->timebase)) {
            uint32_t args[2] = {MC_ACTION_PLAY, 0};
            mc_call(d->mc, MC_DO_ACTION, args, 2);
        } else {
            if (qt_timebase_value(m->timebase, m->scale) >= qt_movie_duration(m)) qt_timebase_set_value(m->timebase, 0, m->scale);
            uint32_t args[2] = {MC_ACTION_PREROLL_PLAY, (uint32_t)(m->preferred_rate ? m->preferred_rate : 0x10000)};
            mc_call(d->mc, MC_DO_ACTION, args, 2);
        }
        ctl_mark(v, NULL, 1);
        return;
    }
    scrub(v, p.x);
    if (!ctl_window(v)) return;
    for (;;) {
        struct track_event e;
        int kind = carbon_track_next(1, -1, 0, 0, &e);
        if (!movie_view(v->ref)) return;
        scrub(v, track_local(v, &e).x);
        if (kind == TRACK_UP || kind == TRACK_RELEASED) return;
    }
}

static void put_part(uint32_t event, int16_t part)
{
    carbon_event_set_param(event, kEventParamControlPart, typeControlPartCode, 2, &part);
}

static int command_from(uint32_t event, uint32_t *command, uint32_t *menu, uint16_t *item, uint32_t *attributes)
{
    uint8_t bytes[14] = {0};
    if (!carbon_event_get_param(event, kEventParamDirectObject, typeHICommand, 14, bytes)) return 0;
    memcpy(attributes, bytes, 4);
    memcpy(command, bytes + 4, 4);
    memcpy(menu, bytes + 8, 4);
    memcpy(item, bytes + 12, 2);
    return 1;
}

static int editing_command(uint32_t command)
{
    return command == kHICommandUndo || command == kHICommandCut || command == kHICommandCopy || command == kHICommandPaste ||
           command == kHICommandClear || command == kHICommandSelectAll;
}

static void scrap_movie(uint32_t movie)
{
    if (!movie) return;
    uint32_t args[2] = {movie, 0};
    guest("_PutMovieOnScrap", args, 2);
    guest("_DisposeMovie", &movie, 1);
}

static int32_t edit_command(struct hiobject *v, uint32_t command)
{
    struct mview *d = mv_of(v);
    switch (command) {
    case kHICommandUndo: mc_call(d->mc, MC_UNDO, NULL, 0); break;
    case kHICommandCut: scrap_movie((uint32_t)mc_call(d->mc, MC_CUT, NULL, 0)); break;
    case kHICommandCopy: scrap_movie((uint32_t)mc_call(d->mc, MC_COPY, NULL, 0)); break;
    case kHICommandPaste: {
        uint32_t none = 0;
        mc_call(d->mc, MC_PASTE, &none, 1);
        break;
    }
    case kHICommandClear: mc_call(d->mc, MC_CLEAR, NULL, 0); break;
    case kHICommandSelectAll: {
        struct qt_movie *m = qt_movie_of(d->movie);
        uint32_t args[3] = {d->movie, 0, m ? (uint32_t)qt_movie_duration(m) : 0};
        guest("_SetMovieSelection", args, 3);
        break;
    }
    }
    ctl_mark(v, NULL, 1);
    return noErr;
}

static int32_t edit_status(struct hiobject *v, uint32_t command, uint32_t menu, uint16_t item, uint32_t attributes)
{
    struct mview *d = mv_of(v);
    uint32_t cell = gcalloc(1, 4);
    if (cell) mc_call(d->mc, MC_INFO, &cell, 1);
    uint32_t info = cell ? gr32(cell) : 0;
    gfree(cell);
    int on = command == kHICommandUndo    ? (info & MC_INFO_UNDO) != 0
           : command == kHICommandCut     ? (info & MC_INFO_CUT) != 0
           : command == kHICommandCopy    ? (info & MC_INFO_COPY) != 0
           : command == kHICommandPaste   ? (info & MC_INFO_PASTE) != 0
           : command == kHICommandClear   ? (info & MC_INFO_CLEAR) != 0
                                          : d->movie != 0;
    if ((attributes & kHICommandFromMenu) && menu) {
        uint32_t args[2] = {menu, item};
        guest(on ? "_EnableMenuItem" : "_DisableMenuItem", args, 2);
    }
    return noErr;
}

static int focused(struct hiobject *v)
{
    struct cwindow *w = ctl_window(v);
    return w && ctl_focus_of(w) == v;
}

static int32_t mv_handle(struct hiobject *v, uint32_t event, uint32_t kind)
{
    struct mview *d = mv_of(v);
    if (!d) return eventNotHandledErr;
    uint32_t cls = carbon_event_class(event);
    if (cls == kEventClassControl && kind == kEventControlGetOptimalBounds) {
        if (!d->movie) return eventNotHandledErr;
        float r[4];
        optimal_of(v, r);
        carbon_event_set_param(event, kEventParamControlOptimalBounds, typeHIRect, 16, r);
        int16_t baseline = 0;
        carbon_event_set_param(event, kEventParamControlOptimalBaselineOffset, typeSInt16, 2, &baseline);
        return noErr;
    }
    if (cls == kEventClassControl && kind == kEventControlTrack) {
        float f[2];
        if (!d->movie || !carbon_event_get_param(event, kEventParamMouseLocation, typeHIPoint, 8, f)) return eventNotHandledErr;
        CGPoint p = ctl_event_to_local(v, CGPointMake(f[0], f[1]));
        if (bar_shown(d) && CGRectContainsPoint(bar_rect(v), p)) {
            track_bar(v, p);
        } else {
            struct cwindow *w = ctl_window(v);
            uint32_t modifiers = 0;
            carbon_event_get_param(event, kEventParamKeyModifiers, typeUInt32, 4, &modifiers);
            CGPoint port = w ? ctl_window_to_port(w, ctl_local_to_window(v, p)) : p;
            uint32_t where = (uint32_t)(uint16_t)(int16_t)lround(port.y) | (uint32_t)(uint16_t)(int16_t)lround(port.x) << 16;
            uint32_t args[4] = {w ? w->ref : 0, where, (uint32_t)(carbon_event_time(event) * 60), modifiers};
            mc_call(d->mc, MC_CLICK, args, 4);
        }
        put_part(event, kControlNoPart);
        return noErr;
    }
    if (kind == KIND_HANDLE_KEY || (cls == kEventClassKeyboard && kind == kEventRawKeyDown)) {
        if (!d->mc || !(d->attributes & MV_FOCUS)) return eventNotHandledErr;
        uint8_t ch = 0;
        uint32_t modifiers = 0;
        carbon_event_get_param(event, kEventParamKeyMacCharCodes, typeChar, 1, &ch);
        carbon_event_get_param(event, kEventParamKeyModifiers, typeUInt32, 4, &modifiers);
        uint32_t args[2] = {(uint32_t)(int32_t)(int8_t)ch, modifiers};
        return mc_call(d->mc, MC_KEY, args, 2) ? noErr : eventNotHandledErr;
    }
    if (cls == kEventClassTextInput && kind == kEventTextInputUnicodeForKeyEvent) {
        if (!d->mc || !(d->attributes & MV_FOCUS)) return eventNotHandledErr;
        UniChar u[4] = {0};
        carbon_event_get_param(event, kEventParamTextInputSendText, typeUnicodeText, sizeof(u), u);
        uint32_t args[2] = {(uint32_t)(int32_t)(int8_t)(u[0] < 0x80 ? u[0] : 0), 0};
        return u[0] && mc_call(d->mc, MC_KEY, args, 2) ? noErr : eventNotHandledErr;
    }
    if (cls == kEventClassCommand && (kind == kEventCommandProcess || kind == kEventCommandUpdateStatus)) {
        uint32_t command = 0, menu = 0, attributes = 0;
        uint16_t item = 0;
        if (!command_from(event, &command, &menu, &item, &attributes) || !editing_command(command)) return eventNotHandledErr;
        if (!d->mc || (d->attributes & (MV_EDIT | MV_EDIT_HI)) != (MV_EDIT | MV_EDIT_HI) || !focused(v)) return eventNotHandledErr;
        return kind == kEventCommandProcess ? edit_command(v, command) : edit_status(v, command, menu, item, attributes);
    }
    return eventNotHandledErr;
}

static int32_t mv_data(struct hiobject *v, struct ctl_data_req *r)
{
    struct mview *d = mv_of(v);
    switch (r->tag) {
    case TAG_CONTROLLER:
        if (!r->get) return errDataNotSupported;
        return ctl_data_fixed(r, &d->mc, 4);
    case TAG_MOVIE:
        if (!r->get) return errDataNotSupported;
        return ctl_data_fixed(r, &d->movie, 4);
    case TAG_MANUAL: {
        uint8_t manual = !(d->attributes & MV_IDLE);
        int32_t status = ctl_data_fixed(r, &manual, 1);
        if (!r->get && status == noErr) set_attributes(v, manual ? d->attributes & ~(uint32_t)MV_IDLE : d->attributes | MV_IDLE);
        return status;
    }
    }
    return eventNotHandledErr;
}

static const struct ctl_kind movie_kind = {
    .code = MV_KIND,
    .class_id = "com.apple.quicktime.HIMovieView",
    .features = F_FOCUS | F_DATA,
    .init = mv_init,
    .dispose = mv_dispose,
    .draw = mv_draw,
    .hit = mv_hit,
    .data = mv_data,
    .focus = mv_focus,
    .changed = mv_changed,
    .handle = mv_handle,
};

#define VIEW_ARG(var, fail)                                                                                            \
    struct hiobject *var = movie_view(A(c, 0));                                                                        \
    if (!var) {                                                                                                        \
        R32(c, (uint32_t)(fail));                                                                                      \
        return;                                                                                                        \
    }

static int32_t not_a_movie_view(uint32_t ref) { return ref && ctl_live(ref) ? errDataNotSupported : paramErr; }

BRIDGE(b_HIMovieViewCreate)
{
    if (!A(c, 2) || (A(c, 0) && !qt_movie_of(A(c, 0)))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct hiobject *v = ctl_new(&movie_kind, NULL, 0);
    if (!v || !mv_of(v)) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    set_attributes(v, A(c, 1));
    set_movie(v, A(c, 0));
    gw32(A(c, 2), v->ref);
    R32(c, noErr);
}

BRIDGE(b_HIMovieViewGetMovie)
{
    VIEW_ARG(v, 0);
    R32(c, mv_of(v)->movie);
}

BRIDGE(b_HIMovieViewSetMovie)
{
    VIEW_ARG(v, not_a_movie_view(A(c, 0)));
    if (A(c, 1) && !qt_movie_of(A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    set_movie(v, A(c, 1));
    R32(c, noErr);
}

BRIDGE(b_HIMovieViewGetAttributes)
{
    VIEW_ARG(v, 0);
    R32(c, mv_of(v)->attributes);
}

BRIDGE(b_HIMovieViewChangeAttributes)
{
    VIEW_ARG(v, not_a_movie_view(A(c, 0)));
    set_attributes(v, (mv_of(v)->attributes & ~A(c, 2)) | A(c, 1));
    R32(c, noErr);
}

BRIDGE(b_HIMovieViewGetMovieController)
{
    VIEW_ARG(v, 0);
    R32(c, mv_of(v)->mc);
}

BRIDGE(b_HIMovieViewGetControllerBarSize)
{
    struct hiobject *v = movie_view(A(c, 0));
    float size[2] = {0, 0};
    if (v && bar_shown(mv_of(v))) {
        size[0] = (float)ctl_view(v)->frame.size.width;
        size[1] = MV_BAR;
    }
    uint32_t bits[2];
    memcpy(bits, size, 8);
    R64(c, (uint64_t)bits[1] << 32 | bits[0]);
}

BRIDGE(b_HIMovieViewPlay)
{
    VIEW_ARG(v, noErr);
    struct mview *d = mv_of(v);
    struct qt_movie *m = qt_movie_of(d->movie);
    if (m && qt_movie_duration(m) && !qt_timebase_rate(m->timebase)) {
        uint32_t args[2] = {MC_ACTION_PREROLL_PLAY, (uint32_t)(m->preferred_rate ? m->preferred_rate : 0x10000)};
        mc_call(d->mc, MC_DO_ACTION, args, 2);
        ctl_mark(v, NULL, 1);
    }
    R32(c, noErr);
}

BRIDGE(b_HIMovieViewPause)
{
    VIEW_ARG(v, noErr);
    struct mview *d = mv_of(v);
    struct qt_movie *m = qt_movie_of(d->movie);
    if (m && qt_timebase_rate(m->timebase)) {
        uint32_t args[2] = {MC_ACTION_PLAY, 0};
        mc_call(d->mc, MC_DO_ACTION, args, 2);
        ctl_mark(v, NULL, 1);
    }
    R32(c, noErr);
}

BRIDGE(b_CreateMovieControl)
{
    uint32_t window = A(c, 0), rect = A(c, 1), movie = A(c, 2), options = A(c, 3), out = A(c, 4);
    if (!window || !movie || !out || !qt_movie_of(movie)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!carbon_window(window)) {
        R32(c, (uint32_t)errInvalidWindowRef);
        return;
    }
    uint32_t attributes = 0;
    if (!(options & OPT_HIDE)) attributes |= MV_VISIBLE;
    if (!(options & OPT_MANUAL)) attributes |= MV_IDLE;
    if (options & (OPT_EDIT | OPT_EDIT_HI)) attributes |= MV_EDIT;
    if (options & OPT_EDIT_HI) attributes |= MV_EDIT_HI;
    if (options & OPT_KEYS) attributes |= MV_FOCUS;
    int w, h, b = (attributes & MV_VISIBLE) ? MV_BAR : 0;
    natural_size(movie, &w, &h);
    int16_t r[4] = {0, 0, (int16_t)(h + b), (int16_t)w};
    if (rect) {
        int16_t given[4];
        for (int k = 0; k < 4; ++k) given[k] = (int16_t)gr16(rect + 2 * (uint32_t)k);
        int gw = given[3] - given[1], gh = given[2] - given[0];
        if (gw <= 0 || gh <= 0) {
            r[0] = given[0];
            r[1] = given[1];
            r[2] = (int16_t)(given[0] + h + b);
            r[3] = (int16_t)(given[1] + w);
        } else {
            int cw = gw, ch = b;
            if (w > 0 && h > 0) {
                double s = fmin((double)gw / w, (double)(gh - b) / h);
                s = fmin(fmax(s, 0), 1);
                cw = (int)floor(w * s);
                ch = (int)floor(h * s) + b;
            }
            int left = given[1], top = given[0];
            if (!(options & OPT_TOP_LEFT)) {
                left += (int)floor((gw - cw) / 2.0);
                top += (int)floor((gh - ch) / 2.0);
            }
            r[0] = (int16_t)top;
            r[1] = (int16_t)left;
            r[2] = (int16_t)(top + ch);
            r[3] = (int16_t)(left + cw);
        }
    }
    uint32_t placed = gmemdup(r, 8);
    struct hiobject *v = NULL;
    int32_t status = placed ? ctl_create_and_place(window, placed, &movie_kind, NULL, &v) : memFullErr;
    gfree(placed);
    if (!v || !mv_of(v)) {
        R32(c, (uint32_t)(status ? status : memFullErr));
        return;
    }
    ctl_create_finish(v, window);
    set_attributes(v, attributes);
    set_movie(v, movie);
    gw32(out, v->ref);
    R32(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_HIMovieViewCreate", b_HIMovieViewCreate),
    BFN("_HIMovieViewGetMovie", b_HIMovieViewGetMovie),
    BFN("_HIMovieViewSetMovie", b_HIMovieViewSetMovie),
    BFN("_HIMovieViewGetAttributes", b_HIMovieViewGetAttributes),
    BFN("_HIMovieViewChangeAttributes", b_HIMovieViewChangeAttributes),
    BFN("_HIMovieViewGetMovieController", b_HIMovieViewGetMovieController),
    BFN("_HIMovieViewGetControllerBarSize", b_HIMovieViewGetControllerBarSize),
    BFN("_HIMovieViewPlay", b_HIMovieViewPlay),
    BFN("_HIMovieViewPause", b_HIMovieViewPause),
    BFN("_CreateMovieControl", b_CreateMovieControl),
};

void qt_movie_view_register(void)
{
    ctl_ensure();
    ctl_register_kind(&movie_kind);
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
