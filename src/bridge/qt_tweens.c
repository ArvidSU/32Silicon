#include "qt_rest.h"

#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <unistd.h>

enum {
    kTweenerInitializeSelect = 0x0001,
    kTweenerDoTweenSelect = 0x0002,
    kTweenerResetSelect = 0x0003,
    kTweenTypeQDRegion = 6,
    kTweenTypeGraphicsModeWithRGBColor = 9,
    kTweenTypeSpin = QT_FOURCC('s', 'p', 'i', 'n'),
    kTweenTypePolygon = QT_FOURCC('p', 'o', 'l', 'y'),
    elOptionsIncludeNoneInList = 1,
    movieExecuteWiredActionDontExecute = 1,
    kActionMovieSetVolume = 1024,
    kActionMovieSetRate = 1025,
    kActionMovieSetLoopingFlags = 1026,
    kActionMovieGoToTime = 1027,
    kActionMovieGoToBeginning = 1029,
    kActionMovieGoToEnd = 1030,
    kActionMovieStepForward = 1031,
    kActionMovieStepBackward = 1032,
    qtActionNotHandledErr = -2157,
    mcActionPlay = 8,
    mcActionGoToTime = 12,
    mcActionSetVolume = 14,
    mcActionStep = 18,
    mcActionSetLooping = 21,
    mcActionSetLoopIsPalindrome = 23,
    mcActionPrerollAndPlay = 55,
};

static const uint32_t twen = QT_FOURCC('t', 'w', 'e', 'n');

static uint32_t find_child(uint32_t container, uint32_t parent, uint32_t type, int index)
{
    uint32_t args[5] = {container, parent, type, (uint32_t)index, 0};
    return qt_toolbox("_QTFindChildByIndex", args, 5);
}

static int count_children(uint32_t container, uint32_t parent, uint32_t type)
{
    uint32_t args[3] = {container, parent, type};
    return (int16_t)qt_toolbox("_QTCountChildrenOfType", args, 3);
}

static const uint8_t *atom_data(uint32_t container, uint32_t atom, uint32_t *size)
{
    *size = 0;
    if (!atom) return NULL;
    uint32_t cell = gcalloc(1, 8);
    uint32_t args[4] = {container, atom, cell, cell + 4};
    int32_t err = (int16_t)qt_toolbox("_QTGetAtomDataPtr", args, 4);
    uint32_t ptr = gr32(cell + 4);
    *size = gr32(cell);
    gfree(cell);
    return err || !ptr ? NULL : g2h(ptr);
}

static int child_u32(uint32_t container, uint32_t parent, uint32_t type, uint32_t *out)
{
    uint32_t size;
    const uint8_t *p = atom_data(container, find_child(container, parent, type, 1), &size);
    if (!p || size < 4) return 0;
    *out = qt_be32(p);
    return 1;
}

static const char *field_format(uint32_t type)
{
    static const char *formats[] = {NULL, "s", "l", "l", "ss", "ssss", "ssss", "lllllllll", "SSS", "mSSS", "f", "d", "ll"};
    return type < sizeof(formats) / sizeof(formats[0]) ? formats[type] : NULL;
}

static int field_bytes(char f) { return f == 's' || f == 'S' ? 2 : f == 'd' ? 8 : 4; }

static int format_size(const char *f)
{
    int n = 0;
    for (; *f; ++f) n += field_bytes(*f);
    return n;
}

static void parse(const char *f, const uint8_t *p, double *out)
{
    for (; *f; ++f, ++out) {
        switch (*f) {
        case 's':
            *out = (int16_t)qt_be16(p);
            break;
        case 'S':
            *out = qt_be16(p);
            break;
        case 'f': {
            uint32_t v = qt_be32(p);
            float x;
            memcpy(&x, &v, 4);
            *out = x;
            break;
        }
        case 'd': {
            uint64_t v = ((uint64_t)qt_be32(p) << 32) | qt_be32(p + 4);
            double x;
            memcpy(&x, &v, 8);
            *out = x;
            break;
        }
        default:
            *out = (int32_t)qt_be32(p);
        }
        p += field_bytes(*f);
    }
}

static void emit(const char *f, const double *a, const double *b, double t, uint8_t *out)
{
    for (; *f; ++f, ++a, ++b) {
        double v = *f == 'm' ? *a : *a + (*b - *a) * t;
        switch (*f) {
        case 's': {
            long r = lround(v);
            int16_t x = (int16_t)(r < -32768 ? -32768 : r > 32767 ? 32767 : r);
            memcpy(out, &x, 2);
            break;
        }
        case 'S': {
            long r = lround(v);
            uint16_t x = (uint16_t)(r < 0 ? 0 : r > 65535 ? 65535 : r);
            memcpy(out, &x, 2);
            break;
        }
        case 'f': {
            float x = (float)v;
            memcpy(out, &x, 4);
            break;
        }
        case 'd':
            memcpy(out, &v, 8);
            break;
        default: {
            int32_t x = (int32_t)llround(v);
            memcpy(out, &x, 4);
        }
        }
        out += field_bytes(*f);
    }
}

struct tweener {
    uint32_t type;
    double a[9], b[9], from[9];
};

static void put_matrix(const double m[9], uint8_t *out)
{
    for (int k = 0; k < 9; ++k) {
        int32_t v = (int32_t)llround(m[k] * (k % 3 == 2 ? 1073741824.0 : 65536.0));
        memcpy(out + 4 * k, &v, 4);
    }
}

static int shape_matrix(const double from[9], const double to[9], double m[9])
{
    double a[8][9];
    for (int k = 0; k < 4; ++k) {
        const double x = from[1 + 2 * k], y = from[2 + 2 * k], u = to[1 + 2 * k], v = to[2 + 2 * k];
        const double first[9] = {x, y, 1, 0, 0, 0, -x * u, -y * u, u}, second[9] = {0, 0, 0, x, y, 1, -x * v, -y * v, v};
        memcpy(a[2 * k], first, sizeof(first));
        memcpy(a[2 * k + 1], second, sizeof(second));
    }
    for (int k = 0; k < 8; ++k) {
        int best = k;
        for (int r = k + 1; r < 8; ++r)
            if (fabs(a[r][k]) > fabs(a[best][k])) best = r;
        if (fabs(a[best][k]) < 1e-12) return 0;
        for (int j = 0; j < 9; ++j) {
            double keep = a[k][j];
            a[k][j] = a[best][j];
            a[best][j] = keep;
        }
        for (int r = 0; r < 8; ++r) {
            const double times = r == k ? 0 : a[r][k] / a[k][k];
            for (int j = k; times != 0 && j < 9; ++j) a[r][j] -= times * a[k][j];
        }
    }
    static const int place[8] = {0, 3, 6, 1, 4, 7, 2, 5};
    for (int k = 0; k < 8; ++k) m[place[k]] = a[k][8] / a[k][k];
    m[8] = 1;
    return 1;
}

static int32_t tweener_init(struct qt_instance *self, uint32_t container, uint32_t data_atom)
{
    uint32_t desc[5];
    qt_instance_description(self, desc);
    const int spin = desc[1] == kTweenTypeSpin, polygon = desc[1] == kTweenTypePolygon;
    const char *f = spin ? "l" : polygon ? "lllllllll" : field_format(desc[1]);
    uint32_t size;
    const uint8_t *p = atom_data(container, data_atom, &size);
    if (!f || !p) return paramErr;
    if (polygon && size < 108) return paramErr;
    struct tweener *t = calloc(1, sizeof(*t));
    t->type = desc[1];
    if (t->type == kTweenTypeQDRegion) {
        uint32_t first = size >= 10 ? qt_be16(p) : 0;
        if (first < 10) first = 10;
        if (size < first + 10) {
            free(t);
            return paramErr;
        }
        parse(f, p + 2, t->a);
        parse(f, p + first + 2, t->b);
    } else {
        uint32_t n = (uint32_t)format_size(f);
        if (size < 2 * n) {
            free(t);
            return paramErr;
        }
        if (polygon) parse(f, p, t->from);
        if (polygon) p += n;
        parse(f, p, t->a);
        parse(f, p + n, t->b);
    }
    free(self->state);
    self->state = t;
    return noErr;
}

static int32_t tweener_do(struct qt_instance *self, uint32_t tr)
{
    struct tweener *t = self->state;
    if (!t || !tr) return paramErr;
    double fraction = (int32_t)gr32(tr) >= 1 ? (int32_t)gr32(tr + 32) / 1073741824.0 : (int32_t)gr32(tr + 16) / 65536.0;
    const char *f = field_format(t->type);
    uint8_t value[64];
    uint32_t size;
    if (t->type == kTweenTypeQDRegion) {
        int16_t record = 10;
        memcpy(value, &record, 2);
        emit(f, t->a, t->b, fraction, value + 2);
        size = 10;
    } else if (t->type == kTweenTypeSpin) {
        const double turn = 2 * M_PI * (t->a[0] + t->b[0] * fraction) / 65536;
        const double m[9] = {cos(turn), sin(turn), 0, -sin(turn), cos(turn), 0, 0, 0, 1};
        put_matrix(m, value);
        size = 36;
    } else if (t->type == kTweenTypePolygon) {
        double from[9], to[9], m[9];
        for (int k = 0; k < 9; ++k) {
            from[k] = t->from[k] / 65536;
            to[k] = (t->a[k] + (t->b[k] - t->a[k]) * fraction) / 65536;
        }
        if (!shape_matrix(from, to, m)) return paramErr;
        put_matrix(m, value);
        size = 36;
    } else {
        emit(f, t->a, t->b, fraction, value);
        size = (uint32_t)format_size(f);
    }
    uint32_t proc = gr32(tr + 20);
    if (!proc) return noErr;
    uint32_t data = gmemdup(value, size);
    uint32_t args[8] = {tr, data, size, 1, 0, 0, 0, 0};
    int32_t err = (int32_t)cpu_call(proc, args, 8);
    gfree(data);
    return err;
}

static int32_t tweener_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    switch (selector) {
    case kComponentOpenSelect:
    case kComponentTargetSelect:
        return noErr;
    case kComponentCloseSelect:
        free(self->state);
        self->state = NULL;
        return noErr;
    case kComponentVersionSelect:
        return 0x00010000;
    case kComponentCanDoSelect:
        if (!words) return 0;
        switch ((int16_t)args[0]) {
        case kComponentOpenSelect:
        case kComponentCloseSelect:
        case kComponentCanDoSelect:
        case kComponentVersionSelect:
        case kTweenerInitializeSelect:
        case kTweenerDoTweenSelect:
        case kTweenerResetSelect:
            return 1;
        }
        return 0;
    case kTweenerInitializeSelect:
        return words >= 3 ? tweener_init(self, args[0], args[2]) : paramErr;
    case kTweenerDoTweenSelect:
        return words >= 1 ? tweener_do(self, args[0]) : paramErr;
    case kTweenerResetSelect:
        return noErr;
    }
    return badComponentSelector;
}

void qt_tweens_init(void)
{
    static const char *names[] = {"Short Tweener", "Long Tweener", "Fixed Tweener", "Point Tweener",
                                  "Rect Tweener", "Region Tweener", "Matrix Tweener", "RGB Color Tweener",
                                  "Graphics Mode Tweener", "Float Tweener", "Double Tweener", "Fixed Point Tweener"};
    for (uint32_t k = 1; k <= 12; ++k)
        qt_register_builtin(twen, k, QT_FOURCC('a', 'p', 'p', 'l'), 0, names[k - 1], names[k - 1], tweener_component);
    qt_register_builtin(twen, kTweenTypeSpin, QT_FOURCC('a', 'p', 'p', 'l'), 0, "Spin Tweener", "Spin Tweener", tweener_component);
    qt_register_builtin(twen, kTweenTypePolygon, QT_FOURCC('a', 'p', 'p', 'l'), 0, "Polygon Tweener", "Polygon Tweener", tweener_component);
}

struct tween {
    struct qt_object o;
    uint32_t instance, container, tween_atom, data_atom, type;
    int32_t start, duration;
    uint32_t proc, refcon;
    uint8_t *value;
    uint32_t size;
    int got;
};

static void destroy_tween(void *self)
{
    struct tween *t = self;
    if (t->instance) {
        qt_component_call(t->instance, kTweenerResetSelect, NULL, 0);
        qt_close_component(t->instance);
    }
    free(t->value);
}

static struct tween *tween_of(uint32_t h) { return qt_object_of(h, QT_KIND_TWEEN); }

BRIDGE(b_QTNewTween)
{
    uint32_t out = A(c, 0), container = A(c, 1), atom = A(c, 2);
    int32_t max_time = (int32_t)A(c, 3);
    qt_clear32(out);
    uint32_t type;
    if (!out || !container || !atom || !child_u32(container, atom, QT_FOURCC('t', 'w', 'n', 't'), &type)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t component = qt_find_component(0, twen, type, 0), instance = 0;
    if (!component || qt_open_component(component, &instance) || !instance) {
        R32(c, (uint32_t)cantOpenHandler);
        return;
    }
    uint32_t data_atom = find_child(container, atom, QT_FOURCC('d', 'a', 't', 'a'), 1);
    uint32_t args[3] = {container, atom, data_atom};
    int32_t err = qt_component_call(instance, kTweenerInitializeSelect, args, 3);
    if (err) {
        qt_close_component(instance);
        R32(c, (uint32_t)err);
        return;
    }
    struct tween *t = qt_object_new(sizeof(*t), QT_KIND_TWEEN, destroy_tween);
    t->instance = instance;
    t->container = container;
    t->tween_atom = atom;
    t->data_atom = data_atom;
    t->type = type;
    uint32_t v;
    t->start = child_u32(container, atom, QT_FOURCC('t', 'w', 's', 't'), &v) ? (int32_t)v : 0;
    t->duration = max_time;
    if (!max_time && child_u32(container, atom, QT_FOURCC('t', 'w', 'd', 'u'), &v)) t->duration = (int32_t)v;
    gw32(out, t->o.handle);
    R32(c, noErr);
}

BRIDGE(b_s32_qt_tween_data)
{
    uint32_t tr = A(c, 0), data = A(c, 1), size = A(c, 2);
    struct tween *t = tr ? tween_of(gr32(tr + 24)) : NULL;
    if (!t) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    free(t->value);
    t->value = malloc(size ? size : 1);
    if (size) memcpy(t->value, g2h(data), size);
    t->size = size;
    t->got = 1;
    int32_t err = noErr;
    if (t->proc) {
        uint32_t args[8] = {tr, data, size, A(c, 3), A(c, 4), A(c, 5), A(c, 6), t->refcon};
        err = (int32_t)cpu_call(t->proc, args, 8);
    }
    R32(c, (uint32_t)err);
}

static int32_t do_tween(struct tween *t, int32_t at, uint32_t proc, uint32_t refcon)
{
    double fraction;
    if (t->duration > 0) fraction = (double)(at - t->start) / t->duration;
    else fraction = at >= t->start ? 1 : 0;
    if (fraction < 0) fraction = 0;
    if (fraction > 1) fraction = 1;
    uint32_t tr = gcalloc(1, 36);
    gw32(tr, 1);
    gw32(tr + 4, t->container);
    gw32(tr + 8, t->tween_atom);
    gw32(tr + 12, t->data_atom);
    gw32(tr + 16, (uint32_t)(int32_t)lround(fraction * 65536.0));
    gw32(tr + 20, bridge_lookup("_s32_qt_tween_data"));
    gw32(tr + 24, t->o.handle);
    gw32(tr + 32, (uint32_t)(int32_t)llround(fraction * 1073741824.0));
    t->proc = proc;
    t->refcon = refcon;
    t->got = 0;
    uint32_t args[1] = {tr};
    int32_t err = qt_component_call(t->instance, kTweenerDoTweenSelect, args, 1);
    gfree(tr);
    t->proc = 0;
    if (!err && !t->got) err = paramErr;
    return err;
}

BRIDGE(b_QTDoTween)
{
    struct tween *t = tween_of(A(c, 0));
    uint32_t result = A(c, 2), size_out = A(c, 3);
    int32_t err = t ? do_tween(t, (int32_t)A(c, 1), A(c, 4), A(c, 5)) : paramErr;
    if (!err && result) err = qt_handle_set(result, t->value, t->size);
    if (size_out) gw32(size_out, err ? 0 : t->size);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTDoTweenPtr)
{
    struct tween *t = tween_of(A(c, 0));
    uint32_t ptr = A(c, 2), size = A(c, 3);
    if (!t || !ptr) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (t->type == kTweenTypeQDRegion) {
        R32(c, (uint32_t)codecUnimpErr);
        return;
    }
    int32_t err = do_tween(t, (int32_t)A(c, 1), 0, 0);
    if (!err && size >= t->size) memcpy(g2h(ptr), t->value, t->size);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTDisposeTween)
{
    struct tween *t = tween_of(A(c, 0));
    if (t) qt_object_free(t);
    R32(c, t ? noErr : (uint32_t)paramErr);
}

static int32_t effects_list(uint32_t out, uint32_t options)
{
    qt_clear32(out);
    if (!out) return paramErr;
    uint32_t cell = gcalloc(1, 4);
    int32_t err = (int16_t)qt_toolbox("_QTNewAtomContainer", &cell, 1);
    uint32_t list = gr32(cell);
    gfree(cell);
    if (err) return err;
    if (options & elOptionsIncludeNoneInList) {
        uint32_t name = gmemdup("None", 5), type = gcalloc(1, 4);
        uint32_t a[8] = {list, 0, QT_FOURCC('n', 'a', 'm', 'e'), 1, 0, 5, name, 0};
        err = (int16_t)qt_toolbox("_QTInsertChild", a, 8);
        uint32_t b[8] = {list, 0, QT_FOURCC('t', 'y', 'p', 'e'), 1, 0, 4, type, 0};
        if (!err) err = (int16_t)qt_toolbox("_QTInsertChild", b, 8);
        gfree(name);
        gfree(type);
    }
    if (err) {
        qt_toolbox("_QTDisposeAtomContainer", &list, 1);
        return err;
    }
    gw32(out, list);
    return noErr;
}

BRIDGE(b_QTGetEffectsList) { R32(c, (uint32_t)effects_list(A(c, 0), A(c, 3))); }
BRIDGE(b_QTGetEffectsListExtended) { R32(c, (uint32_t)effects_list(A(c, 0), A(c, 3))); }

BRIDGE(b_QTGetEffectSpeed)
{
    qt_clear32(A(c, 1));
    R32(c, (uint32_t)noCodecErr);
}

BRIDGE(b_QTCreateStandardParameterDialog)
{
    qt_clear32(A(c, 3));
    R32(c, (uint32_t)noCodecErr);
}

BRIDGE(b_QTIsStandardParameterDialogEvent) { R32(c, (uint32_t)featureUnsupported); }
BRIDGE(b_QTParamErr) { R32(c, (uint32_t)paramErr); }

struct wired {
    uint32_t movie, proc, refcon;
    struct wired *next;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct wired *wired;

void qt_wired_movie_gone(struct qt_movie *m)
{
    pthread_mutex_lock(&lock);
    for (struct wired **p = &wired; *p;) {
        if ((*p)->movie == m->handle) {
            struct wired *dead = *p;
            *p = dead->next;
            free(dead);
        } else {
            p = &(*p)->next;
        }
    }
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_AddMovieExecuteWiredActionsProc)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    if (!m || !A(c, 1)) {
        R32(c, (uint32_t)(m ? paramErr : invalidMovie));
        return;
    }
    struct wired *w = calloc(1, sizeof(*w));
    *w = (struct wired){m->handle, A(c, 1), A(c, 2), NULL};
    pthread_mutex_lock(&lock);
    struct wired **p = &wired;
    while (*p) p = &(*p)->next;
    *p = w;
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_RemoveMovieExecuteWiredActionsProc)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    int32_t err = m ? paramErr : invalidMovie;
    pthread_mutex_lock(&lock);
    for (struct wired **p = &wired; m && *p; p = &(*p)->next) {
        if ((*p)->movie == m->handle && (*p)->proc == A(c, 1) && (*p)->refcon == A(c, 2)) {
            struct wired *dead = *p;
            *p = dead->next;
            free(dead);
            err = noErr;
            break;
        }
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

static int by_id(const void *a, const void *b)
{
    const uint32_t *x = a, *y = b;
    return (int32_t)x[0] < (int32_t)y[0] ? -1 : (int32_t)x[0] > (int32_t)y[0];
}

static const uint8_t *first_parameter(uint32_t container, uint32_t action, uint32_t *size)
{
    int n = count_children(container, action, QT_FOURCC('p', 'a', 'r', 'm'));
    *size = 0;
    if (n <= 0) return NULL;
    uint32_t (*params)[2] = calloc((size_t)n, sizeof(*params));
    uint32_t cell = gcalloc(1, 4);
    for (int k = 0; k < n; ++k) {
        uint32_t args[5] = {container, action, QT_FOURCC('p', 'a', 'r', 'm'), (uint32_t)(k + 1), cell};
        params[k][1] = qt_toolbox("_QTFindChildByIndex", args, 5);
        params[k][0] = gr32(cell);
    }
    gfree(cell);
    qsort(params, (size_t)n, sizeof(*params), by_id);
    const uint8_t *p = atom_data(container, params[0][1], size);
    free(params);
    return p;
}

static void go_to_time(uint32_t movie, int64_t value)
{
    struct qt_movie *m = qt_movie_of(movie);
    uint32_t record = gcalloc(1, 16);
    gw64(record, (uint64_t)value);
    gw32(record + 8, (uint32_t)m->scale);
    qt_movie_controller_do(movie, mcActionGoToTime, record);
    gfree(record);
}

static void perform(uint32_t movie, uint32_t container, uint32_t action)
{
    uint32_t which;
    if (!child_u32(container, action, QT_FOURCC('w', 'h', 'i', 'c'), &which)) return;
    uint32_t size;
    const uint8_t *p = first_parameter(container, action, &size);
    switch ((int32_t)which) {
    case kActionMovieSetVolume:
        if (p && size >= 2) qt_movie_controller_do(movie, mcActionSetVolume, (uint32_t)(int16_t)qt_be16(p));
        break;
    case kActionMovieSetRate:
        if (p && size >= 4) qt_movie_controller_do(movie, mcActionPrerollAndPlay, qt_be32(p));
        break;
    case kActionMovieSetLoopingFlags:
        if (!p || size < 4) return;
        qt_movie_controller_do(movie, mcActionSetLooping, qt_be32(p) & 1);
        qt_movie_controller_do(movie, mcActionSetLoopIsPalindrome, qt_be32(p) >> 1 & 1);
        break;
    case kActionMovieGoToTime:
        if (p && size >= 4) go_to_time(movie, (int32_t)qt_be32(p));
        break;
    case kActionMovieGoToBeginning:
    case kActionMovieGoToEnd:
        qt_movie_controller_do(movie, mcActionPlay, 0);
        go_to_time(movie, which == kActionMovieGoToEnd ? qt_movie_duration(qt_movie_of(movie)) : 0);
        break;
    case kActionMovieStepForward:
    case kActionMovieStepBackward:
        qt_movie_controller_do(movie, mcActionStep, which == kActionMovieStepForward ? 1 : (uint32_t)-1);
        break;
    }
}

BRIDGE(b_MovieExecuteWiredActions)
{
    uint32_t movie = A(c, 0), flags = A(c, 1), actions = A(c, 2);
    struct qt_movie *m = qt_movie_of(movie);
    if (!m) {
        R32(c, (uint32_t)invalidMovie);
        return;
    }
    if (!actions) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int n = 0;
    for (struct wired *w = wired; w; w = w->next) n += w->movie == m->handle;
    struct wired *copy = calloc((size_t)n + 1, sizeof(*copy));
    n = 0;
    for (struct wired *w = wired; w; w = w->next)
        if (w->movie == m->handle) copy[n++] = *w;
    pthread_mutex_unlock(&lock);
    int32_t result = qtActionNotHandledErr, dont = flags & movieExecuteWiredActionDontExecute;
    for (int k = 0; k < n; ++k) {
        uint32_t args[4] = {movie, copy[k].refcon, flags, actions};
        int32_t err = (int16_t)cpu_call(copy[k].proc, args, 4);
        if (result) result = err;
        if (!err) flags |= movieExecuteWiredActionDontExecute;
    }
    free(copy);
    if (!(flags & movieExecuteWiredActionDontExecute) && qt_movie_controller_do(movie, 0, 0)) {
        int count = count_children(actions, 0, QT_FOURCC('a', 'c', 't', 'n'));
        for (int k = 1; k <= count; ++k) {
            uint32_t action = find_child(actions, 0, QT_FOURCC('a', 'c', 't', 'n'), k);
            if (action) perform(movie, actions, action);
        }
        result = noErr;
    }
    R32(c, (uint32_t)(dont ? qtActionNotHandledErr : result));
}

struct qtml_mutex {
    struct qt_object o;
    pthread_mutex_t m;
};

static void destroy_mutex(void *self) { pthread_mutex_destroy(&((struct qtml_mutex *)self)->m); }
static struct qtml_mutex *mutex_of(uint32_t h) { return qt_object_of(h, QT_KIND_MUTEX); }

BRIDGE(b_QTMLCreateMutex)
{
    struct qtml_mutex *mu = qt_object_new(sizeof(*mu), QT_KIND_MUTEX, destroy_mutex);
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&mu->m, &attr);
    pthread_mutexattr_destroy(&attr);
    R32(c, mu->o.handle);
}

BRIDGE(b_QTMLDestroyMutex)
{
    struct qtml_mutex *mu = mutex_of(A(c, 0));
    if (mu) qt_object_free(mu);
}

BRIDGE(b_QTMLGrabMutex)
{
    struct qtml_mutex *mu = mutex_of(A(c, 0));
    if (mu) pthread_mutex_lock(&mu->m);
}

BRIDGE(b_QTMLReturnMutex)
{
    struct qtml_mutex *mu = mutex_of(A(c, 0));
    if (mu) pthread_mutex_unlock(&mu->m);
}

BRIDGE(b_QTMLTryGrabMutex)
{
    struct qtml_mutex *mu = mutex_of(A(c, 0));
    R32(c, mu && !pthread_mutex_trylock(&mu->m));
}

BRIDGE(b_QTMLYieldCPU) { sched_yield(); }

BRIDGE(b_QTMLYieldCPUTime)
{
    int32_t ms = (int32_t)A(c, 0);
    if (ms > 0) usleep((useconds_t)ms * 1000);
    else sched_yield();
}

static const struct bridge_def defs[] = {
    BFN("_QTNewTween", b_QTNewTween),
    BFN("_QTDoTween", b_QTDoTween),
    BFN("_QTDoTweenPtr", b_QTDoTweenPtr),
    BFN("_QTDisposeTween", b_QTDisposeTween),
    BFN("_s32_qt_tween_data", b_s32_qt_tween_data),
    BFN("_QTGetEffectsList", b_QTGetEffectsList),
    BFN("_QTGetEffectsListExtended", b_QTGetEffectsListExtended),
    BFN("_QTGetEffectSpeed", b_QTGetEffectSpeed),
    BFN("_QTCreateStandardParameterDialog", b_QTCreateStandardParameterDialog),
    BFN("_QTIsStandardParameterDialogEvent", b_QTIsStandardParameterDialogEvent),
    BFN("_QTDismissStandardParameterDialog", b_QTParamErr),
    BFN("_QTStandardParameterDialogDoAction", b_QTParamErr),
    BFN("_AddMovieExecuteWiredActionsProc", b_AddMovieExecuteWiredActionsProc),
    BFN("_RemoveMovieExecuteWiredActionsProc", b_RemoveMovieExecuteWiredActionsProc),
    BFN("_MovieExecuteWiredActions", b_MovieExecuteWiredActions),
    BFN("_QTMLCreateMutex", b_QTMLCreateMutex),
    BFN("_QTMLDestroyMutex", b_QTMLDestroyMutex),
    BFN("_QTMLGrabMutex", b_QTMLGrabMutex),
    BFN("_QTMLReturnMutex", b_QTMLReturnMutex),
    BFN("_QTMLTryGrabMutex", b_QTMLTryGrabMutex),
    BFN("_QTMLYieldCPU", b_QTMLYieldCPU),
    BFN("_QTMLYieldCPUTime", b_QTMLYieldCPUTime),
};

void qt_tweens_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
