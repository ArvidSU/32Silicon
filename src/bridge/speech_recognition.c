#include <Carbon/Carbon.h>

#include "bridge.h"
#include "handles.h"
#include "../cpu/cpu.h"

#include <pthread.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { SR_MAGIC = 0x53525370, MAX_PROPS = 32, FILE_MAGIC = 0x5333324c, WORD_HOLDS_NOTHING = -5199 };

enum kind { K_SYSTEM, K_RECOGNIZER, K_MODEL, K_PATH, K_PHRASE, K_WORD };

struct prop {
    uint32_t selector, size;
    uint8_t bytes[256];
};

struct sro {
    uint32_t magic, handle;
    enum kind kind;
    int refs;
    struct sro *system;
    uint8_t *spelling;
    uint32_t spelling_size;
    uint32_t refcon;
    uint8_t optional, enabled, repeatable, rejectable;
    uint16_t rejection;
    struct sro **items;
    uint32_t count, cap;
    struct sro *model;
    int listening;
    struct prop props[MAX_PROPS];
    uint32_t nprops;
    struct sro *rejected;
    struct sro *all_next;
};

static struct sro *all;

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

static struct sro *obj(uint32_t h)
{
    struct sro *o = h && handle_is(h) ? handle_host(h) : NULL;
    return o && o->magic == SR_MAGIC && o->refs > 0 ? o : NULL;
}

static int is_lobj(const struct sro *o) { return o && o->kind >= K_MODEL; }
static int is_container(const struct sro *o) { return o && (o->kind == K_MODEL || o->kind == K_PATH || o->kind == K_PHRASE); }

static void set_prop(struct sro *o, uint32_t sel, const void *bytes, uint32_t size)
{
    if (size > 256) size = 256;
    struct prop *p = NULL;
    for (uint32_t k = 0; k < o->nprops && !p; ++k)
        if (o->props[k].selector == sel) p = &o->props[k];
    if (!p && o->nprops < MAX_PROPS) p = &o->props[o->nprops++];
    if (!p) return;
    p->selector = sel;
    p->size = size;
    memcpy(p->bytes, bytes, size);
}

static struct prop *get_prop(struct sro *o, uint32_t sel)
{
    for (uint32_t k = 0; k < o->nprops; ++k)
        if (o->props[k].selector == sel) return &o->props[k];
    return NULL;
}

static void set_u32(struct sro *o, uint32_t sel, uint32_t v) { set_prop(o, sel, &v, 4); }
static void set_u16(struct sro *o, uint32_t sel, uint16_t v) { set_prop(o, sel, &v, 2); }
static void set_u8(struct sro *o, uint32_t sel, uint8_t v) { set_prop(o, sel, &v, 1); }

static struct sro *make(enum kind kind, struct sro *system)
{
    struct sro *o = calloc(1, sizeof(*o));
    o->magic = SR_MAGIC;
    o->kind = kind;
    o->refs = 1;
    o->system = system;
    o->enabled = 1;
    o->rejection = kSRDefaultRejectionLevel;
    o->handle = handle_for_opaque(o);
    o->all_next = all;
    all = o;
    return o;
}

static void set_spelling(struct sro *o, const void *text, uint32_t n)
{
    free(o->spelling);
    o->spelling = malloc(n ? n : 1);
    if (n) memcpy(o->spelling, text, n);
    o->spelling_size = n;
}

static void add_item(struct sro *base, struct sro *item)
{
    if (base->count == base->cap) {
        base->cap = base->cap ? base->cap * 2 : 8;
        base->items = realloc(base->items, sizeof(*base->items) * base->cap);
    }
    base->items[base->count++] = item;
    ++item->refs;
}

static void release(struct sro *o);

static void clear_items(struct sro *o)
{
    for (uint32_t k = 0; k < o->count; ++k) release(o->items[k]);
    o->count = 0;
}

static void unlink_all(struct sro *o)
{
    for (struct sro **at = &all; *at; at = &(*at)->all_next)
        if (*at == o) {
            *at = o->all_next;
            return;
        }
}

static void release(struct sro *o)
{
    if (!o || o->magic != SR_MAGIC || --o->refs > 0) return;
    unlink_all(o);
    clear_items(o);
    free(o->items);
    free(o->spelling);
    if (o->model) release(o->model);
    if (o->rejected) release(o->rejected);
    handle_drop(o->handle);
    o->magic = 0;
    free(o);
}

static struct sro *new_word(struct sro *system, const uint8_t *text, uint32_t n)
{
    struct sro *w = make(K_WORD, system);
    set_spelling(w, text, n);
    return w;
}

static void add_words(struct sro *p, const uint8_t *text, uint32_t n)
{
    for (uint32_t k = 0; k < n;) {
        while (k < n && text[k] == ' ') ++k;
        uint32_t start = k;
        while (k < n && text[k] != ' ') ++k;
        if (k > start) {
            struct sro *w = new_word(p->system, text + start, k - start);
            add_item(p, w);
            release(w);
        }
    }
}

static void fill_phrase(struct sro *p, const uint8_t *text, uint32_t n)
{
    clear_items(p);
    add_words(p, text, n);
}

static struct sro *system_of(uint32_t h)
{
    struct sro *s = obj(h);
    return s && s->kind == K_SYSTEM ? s : NULL;
}

#define FAIL(c, v)                      \
    do {                                \
        pthread_mutex_unlock(&lock);    \
        R32(c, (uint32_t)(int32_t)(v)); \
        return;                         \
    } while (0)

#define DONE(c, v) FAIL(c, v)

BRIDGE(b_SROpenRecognitionSystem)
{
    pthread_mutex_lock(&lock);
    if (!A(c, 0)) FAIL(c, kSRBadParameter);
    if (A(c, 1) != kSRDefaultRecognitionSystemID) FAIL(c, kSRNotASpeechObject);
    struct sro *s = make(K_SYSTEM, NULL);
    s->system = s;
    set_u16(s, kSRFeedbackAndListeningModes, kSRNoFeedbackNoListenModes);
    set_u8(s, kSRCleanupOnClientExit, 1);
    s->rejected = new_word(s, (const uint8_t *)"???", 3);
    gw32(A(c, 0), s->handle);
    DONE(c, noErr);
}

BRIDGE(b_SRCloseRecognitionSystem)
{
    pthread_mutex_lock(&lock);
    struct sro *s = system_of(A(c, 0));
    if (!s) FAIL(c, kSRNotASpeechObject);
    for (struct sro *o = all; o; o = o->all_next)
        if (o->system == s && o->magic == SR_MAGIC) {
            o->magic = 0;
            handle_drop(o->handle);
        }
    DONE(c, noErr);
}

static uint32_t spelling_of(struct sro *o, uint8_t *out, uint32_t cap)
{
    if (o->kind == K_PATH || o->kind == K_PHRASE) {
        uint32_t n = 0;
        for (uint32_t k = 0; k < o->count; ++k) {
            if (k && n < cap) out[n] = ' ';
            if (k) ++n;
            n += spelling_of(o->items[k], n < cap ? out + n : out, n < cap ? cap - n : 0);
        }
        return n;
    }
    if (cap) memcpy(out, o->spelling, o->spelling_size < cap ? o->spelling_size : cap);
    return o->spelling_size;
}

static OSType type_of(struct sro *o)
{
    static const OSType t[] = {0, 0, kSRLanguageModelType, kSRPathType, kSRPhraseType, kSRWordType};
    return t[o->kind];
}

BRIDGE(b_SRGetProperty)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    uint32_t sel = A(c, 1), out = A(c, 2), lenp = A(c, 3);
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!lenp) FAIL(c, kSRBadParameter);
    uint32_t cap = gr32(lenp);
    uint8_t buf[4096];
    uint32_t n = 0;
    if (is_lobj(o)) {
        uint16_t level = o->rejection;
        uint32_t type = type_of(o);
        switch (sel) {
        case kSRSpelling: n = spelling_of(o, buf, sizeof(buf)); break;
        case kSRLMObjType: memcpy(buf, &type, 4), n = 4; break;
        case kSRRefCon: memcpy(buf, &o->refcon, 4), n = 4; break;
        case kSROptional: buf[0] = o->optional, n = 1; break;
        case kSREnabled: buf[0] = o->enabled, n = 1; break;
        case kSRRepeatable: buf[0] = o->repeatable, n = 1; break;
        case kSRRejectable: buf[0] = o->rejectable, n = 1; break;
        case kSRRejectionLevel: memcpy(buf, &level, 2), n = 2; break;
        default: gw32(lenp, 0); FAIL(c, kSRCantGetProperty);
        }
    } else if (o->kind == K_SYSTEM && sel == kSRRejectedWord) {
        ++o->rejected->refs;
        memcpy(buf, &o->rejected->handle, 4);
        n = 4;
    } else {
        struct prop *p = get_prop(o, sel);
        if (!p && o->kind == K_RECOGNIZER) FAIL(c, noErr);
        if (!p) {
            gw32(lenp, 0);
            FAIL(c, kSRCantGetProperty);
        }
        n = p->size;
        memcpy(buf, p->bytes, n);
    }
    if (n > sizeof(buf)) n = sizeof(buf);
    gw32(lenp, n > cap ? 0 : n);
    if (n > cap) FAIL(c, kSRBufferTooSmall);
    if (n && out) memcpy(g2h(out), buf, n);
    DONE(c, noErr);
}

static int known_recognizer_prop(uint32_t sel)
{
    switch (sel) {
    case kSRNotificationParam: case kSRCallBackParam: case kSRAutoFinishingParam: case kSRForegroundOnly:
    case kSRBlockBackground: case kSRBlockModally: case kSRWantsResultTextDrawn: case kSRWantsAutoFBGestures:
    case kSRReadAudioFSSpec: case kSRReadAudioURL: case kSRCancelOnSoundOut: case kSRSpeedVsAccuracyParam:
    case kSRListenKeyMode: case kSRListenKeyCombo: case kSRListenKeyName: case kSRKeyWord: case kSRKeyExpected:
        return 1;
    }
    return 0;
}

BRIDGE(b_SRSetProperty)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    uint32_t sel = A(c, 1), in = A(c, 2), n = A(c, 3);
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (n && !in) FAIL(c, kSRBadParameter);
    const uint8_t *p = in ? g2h(in) : NULL;
    if (is_lobj(o)) {
        switch (sel) {
        case kSRRefCon:
            if (n < 4) FAIL(c, kSRBadParameter);
            o->refcon = gr32(in);
            break;
        case kSROptional: o->optional = n && p[0]; break;
        case kSREnabled: o->enabled = n && p[0]; break;
        case kSRRepeatable: o->repeatable = n && p[0]; break;
        case kSRRejectable: o->rejectable = n && p[0]; break;
        case kSRRejectionLevel: {
            uint16_t v = n >= 2 ? gr16(in) : 0;
            if (v > 100) FAIL(c, kSRParamOutOfRange);
            o->rejection = v;
            break;
        }
        case kSRSpelling:
            if (o->kind != K_WORD) FAIL(c, kSRCantSetProperty);
            set_spelling(o, p, n);
            break;
        default: FAIL(c, kSRCantSetProperty);
        }
        DONE(c, noErr);
    }
    if (o->kind == K_SYSTEM) {
        if (sel == kSRRejectedWord) {
            struct sro *word = n >= 4 ? obj(gr32(in)) : NULL;
            if (!is_lobj(word)) FAIL(c, kSRNotASpeechObject);
            ++word->refs;
            release(o->rejected);
            o->rejected = word;
            DONE(c, noErr);
        }
        if (sel != kSRFeedbackAndListeningModes && sel != kSRCleanupOnClientExit) FAIL(c, kSRCantSetProperty);
    } else {
        if (sel == kSRSoundInVolume || sel == kSRSearchStatusParam) FAIL(c, kSRCantSetProperty);
        if (!known_recognizer_prop(sel)) FAIL(c, kSRBadSelector);
        if (sel == kSRSpeedVsAccuracyParam && n >= 2 && gr16(in) > 100) FAIL(c, kSRParamOutOfRange);
    }
    set_prop(o, sel, p, n);
    DONE(c, noErr);
}

BRIDGE(b_SRReleaseObject)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (o->kind == K_SYSTEM) FAIL(c, kSRBadParameter);
    release(o);
    DONE(c, noErr);
}

BRIDGE(b_SRGetReference)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!A(c, 1)) FAIL(c, kSRBadParameter);
    ++o->refs;
    gw32(A(c, 1), o->handle);
    DONE(c, noErr);
}

BRIDGE(b_SRNewRecognizer)
{
    pthread_mutex_lock(&lock);
    struct sro *s = system_of(A(c, 0));
    if (!s) FAIL(c, kSRNotARecSystem);
    if (!A(c, 1)) FAIL(c, kSRBadParameter);
    uint32_t source = A(c, 2);
    if (source != kSRDefaultSpeechSource && source != kSRLiveDesktopSpeechSource && source != kSRCanned22kHzSpeechSource)
        FAIL(c, kSRComponentNotFound);
    struct sro *r = make(K_RECOGNIZER, s);
    set_u32(r, kSRNotificationParam, kSRNotifyRecognitionDone);
    uint32_t none[2] = {0, 0};
    set_prop(r, kSRCallBackParam, none, 8);
    set_u32(r, kSRSearchStatusParam, kSRIdleRecognizer);
    set_u32(r, kSRAutoFinishingParam, 14);
    set_u8(r, kSRForegroundOnly, 1);
    set_u8(r, kSRBlockBackground, 0);
    set_u8(r, kSRBlockModally, 0);
    set_u8(r, kSRWantsResultTextDrawn, 1);
    set_u8(r, kSRWantsAutoFBGestures, 1);
    set_u16(r, kSRSoundInVolume, 0);
    set_u8(r, kSRCancelOnSoundOut, 1);
    set_u16(r, kSRSpeedVsAccuracyParam, 20);
    set_u16(r, kSRListenKeyMode, kSRUsePushToTalk);
    set_u16(r, kSRListenKeyCombo, 0x35);
    set_prop(r, kSRListenKeyName, "Esc", 3);
    set_prop(r, kSRKeyWord, "Computer", 8);
    set_u8(r, kSRKeyExpected, 1);
    gw32(A(c, 1), r->handle);
    DONE(c, noErr);
}

static struct sro *recognizer_of(uint32_t h)
{
    struct sro *r = obj(h);
    return r && r->kind == K_RECOGNIZER ? r : NULL;
}

BRIDGE(b_SRStartListening)
{
    pthread_mutex_lock(&lock);
    struct sro *r = recognizer_of(A(c, 0));
    if (!r) FAIL(c, kSRNotASpeechObject);
    if (r->listening) FAIL(c, kSRAlreadyListening);
    r->listening = 1;
    DONE(c, noErr);
}

BRIDGE(b_SRStopListening)
{
    pthread_mutex_lock(&lock);
    struct sro *r = recognizer_of(A(c, 0));
    if (!r) FAIL(c, kSRNotASpeechObject);
    if (!r->listening) FAIL(c, kSRNotListeningState);
    r->listening = 0;
    DONE(c, noErr);
}

BRIDGE(b_SRSetLanguageModel)
{
    pthread_mutex_lock(&lock);
    struct sro *r = recognizer_of(A(c, 0)), *m = obj(A(c, 1));
    if (!r || (A(c, 1) && (!m || m->kind != K_MODEL))) FAIL(c, kSRNotASpeechObject);
    if (m) ++m->refs;
    if (r->model) release(r->model);
    r->model = m;
    DONE(c, noErr);
}

BRIDGE(b_SRGetLanguageModel)
{
    pthread_mutex_lock(&lock);
    struct sro *r = recognizer_of(A(c, 0));
    if (!r) FAIL(c, kSRNotASpeechObject);
    if (!A(c, 1)) FAIL(c, kSRBadParameter);
    if (!r->model) FAIL(c, kSRNoClientLanguageModel);
    ++r->model->refs;
    gw32(A(c, 1), r->model->handle);
    DONE(c, noErr);
}

BRIDGE(b_SRPendingRecognition)
{
    pthread_mutex_lock(&lock);
    if (!recognizer_of(A(c, 0))) FAIL(c, kSRNotASpeechObject);
    DONE(c, noErr);
}

BRIDGE(b_SRIdle) { R32(c, noErr); }

static void new_lobj(struct gcall *c, enum kind kind, int has_text)
{
    pthread_mutex_lock(&lock);
    struct sro *s = system_of(A(c, 0));
    if (!s) FAIL(c, kSRNotARecSystem);
    if (!A(c, 1)) FAIL(c, kSRBadParameter);
    int32_t n = has_text ? (int32_t)A(c, 3) : 0;
    if (n < 0 || (n && !A(c, 2))) FAIL(c, kSRBadParameter);
    struct sro *o = make(kind, s);
    const uint8_t *text = n ? g2h(A(c, 2)) : (const uint8_t *)"";
    if (kind == K_PHRASE) fill_phrase(o, text, (uint32_t)n);
    else set_spelling(o, text, (uint32_t)n);
    gw32(A(c, 1), o->handle);
    DONE(c, noErr);
}

BRIDGE(b_SRNewLanguageModel) { new_lobj(c, K_MODEL, 1); }
BRIDGE(b_SRNewPath) { new_lobj(c, K_PATH, 0); }
BRIDGE(b_SRNewPhrase) { new_lobj(c, K_PHRASE, 1); }
BRIDGE(b_SRNewWord) { new_lobj(c, K_WORD, 1); }

static int can_hold(const struct sro *base, const struct sro *item)
{
    if (base->kind == K_PHRASE) return item->kind == K_WORD;
    if (base->kind == K_PATH) return item->kind == K_WORD || item->kind == K_PHRASE || item->kind == K_MODEL;
    return base->kind == K_MODEL && is_lobj(item);
}

static int contains(const struct sro *o, const struct sro *what)
{
    if (o == what) return 1;
    for (uint32_t k = 0; k < o->count; ++k)
        if (contains(o->items[k], what)) return 1;
    return 0;
}

BRIDGE(b_SRAddLanguageObject)
{
    pthread_mutex_lock(&lock);
    struct sro *base = obj(A(c, 0)), *item = obj(A(c, 1));
    if (!base || !item) FAIL(c, kSRNotASpeechObject);
    if (base->kind == K_WORD) FAIL(c, WORD_HOLDS_NOTHING);
    if (!can_hold(base, item)) FAIL(c, kSRCantAdd);
    if (contains(item, base)) FAIL(c, kSRExpansionTooDeep);
    add_item(base, item);
    DONE(c, noErr);
}

BRIDGE(b_SRAddText)
{
    pthread_mutex_lock(&lock);
    struct sro *base = obj(A(c, 0));
    int32_t n = (int32_t)A(c, 2);
    if (!base) FAIL(c, kSRNotASpeechObject);
    if (base->kind == K_WORD) FAIL(c, WORD_HOLDS_NOTHING);
    if (!is_container(base)) FAIL(c, kSRCantAdd);
    if (n < 0 || (n && !A(c, 1))) FAIL(c, kSRBadParameter);
    const uint8_t *text = n ? g2h(A(c, 1)) : (const uint8_t *)"";
    if (base->kind == K_PHRASE) {
        add_words(base, text, (uint32_t)n);
        DONE(c, noErr);
    }
    struct sro *o = make(K_PHRASE, base->system);
    fill_phrase(o, text, (uint32_t)n);
    o->refcon = A(c, 3);
    add_item(base, o);
    release(o);
    DONE(c, noErr);
}

BRIDGE(b_SRRemoveLanguageObject)
{
    pthread_mutex_lock(&lock);
    struct sro *base = obj(A(c, 0)), *item = obj(A(c, 1));
    if (!base || !item) FAIL(c, kSRNotASpeechObject);
    if (!is_container(base)) FAIL(c, kSRHasNoSubItems);
    for (uint32_t k = 0; k < base->count; ++k) {
        if (base->items[k] != item) continue;
        memmove(base->items + k, base->items + k + 1, sizeof(*base->items) * (base->count - k - 1));
        --base->count;
        release(item);
        DONE(c, noErr);
    }
    DONE(c, kSRSubItemNotFound);
}

BRIDGE(b_SREmptyLanguageObject)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!is_lobj(o)) FAIL(c, kSRBadParameter);
    clear_items(o);
    if (o->kind == K_WORD) set_spelling(o, "", 0);
    DONE(c, noErr);
}

BRIDGE(b_SRChangeLanguageObject)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    int32_t n = (int32_t)A(c, 2);
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!is_lobj(o) || n < 0 || (n && !A(c, 1))) FAIL(c, kSRBadParameter);
    const uint8_t *text = n ? g2h(A(c, 1)) : (const uint8_t *)"";
    if (o->kind == K_PHRASE) fill_phrase(o, text, (uint32_t)n);
    else if (o->kind == K_WORD) set_spelling(o, text, (uint32_t)n);
    else {
        clear_items(o);
        struct sro *p = make(K_PHRASE, o->system);
        fill_phrase(p, text, (uint32_t)n);
        add_item(o, p);
        release(p);
    }
    DONE(c, noErr);
}

BRIDGE(b_SRCountItems)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!A(c, 1)) FAIL(c, kSRBadParameter);
    if (!is_container(o)) FAIL(c, kSRHasNoSubItems);
    gw32(A(c, 1), o->count);
    DONE(c, noErr);
}

BRIDGE(b_SRGetIndexedItem)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!A(c, 1)) FAIL(c, kSRBadParameter);
    if (!is_container(o)) FAIL(c, kSRHasNoSubItems);
    int32_t k = (int32_t)A(c, 2);
    if (k < 0 || (uint32_t)k >= o->count) FAIL(c, kSRParamOutOfRange);
    ++o->items[k]->refs;
    gw32(A(c, 1), o->items[k]->handle);
    DONE(c, noErr);
}

BRIDGE(b_SRSetIndexedItem)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0)), *item = obj(A(c, 1));
    if (!o || !item) FAIL(c, kSRNotASpeechObject);
    if (!is_container(o)) FAIL(c, kSRHasNoSubItems);
    int32_t k = (int32_t)A(c, 2);
    if (k < 0 || (uint32_t)k >= o->count) FAIL(c, kSRParamOutOfRange);
    if (!can_hold(o, item)) FAIL(c, kSRCantAdd);
    if (contains(item, o)) FAIL(c, kSRExpansionTooDeep);
    ++item->refs;
    release(o->items[k]);
    o->items[k] = item;
    DONE(c, noErr);
}

BRIDGE(b_SRRemoveIndexedItem)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!is_container(o)) FAIL(c, kSRHasNoSubItems);
    int32_t k = (int32_t)A(c, 1);
    if (k < 0 || (uint32_t)k >= o->count) FAIL(c, kSRParamOutOfRange);
    struct sro *item = o->items[k];
    memmove(o->items + k, o->items + k + 1, sizeof(*o->items) * (o->count - (uint32_t)k - 1));
    --o->count;
    release(item);
    DONE(c, noErr);
}

struct buf {
    uint8_t *p;
    uint32_t n, cap;
};

static void put(struct buf *b, const void *data, uint32_t n)
{
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2 + 64;
        b->p = realloc(b->p, b->cap);
    }
    memcpy(b->p + b->n, data, n);
    b->n += n;
}

static void put32(struct buf *b, uint32_t v)
{
    uint8_t be[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    put(b, be, 4);
}

static void serialize(struct buf *b, const struct sro *o)
{
    put32(b, (uint32_t)o->kind);
    put32(b, o->refcon);
    put32(b, (uint32_t)o->optional | (uint32_t)o->enabled << 8 | (uint32_t)o->repeatable << 16 | (uint32_t)o->rejectable << 24);
    put32(b, o->rejection);
    put32(b, o->spelling_size);
    put(b, o->spelling, o->spelling_size);
    put32(b, o->count);
    for (uint32_t k = 0; k < o->count; ++k) serialize(b, o->items[k]);
}

static uint32_t get32(const uint8_t *p, uint32_t size, uint32_t *at, int *ok)
{
    if (*at + 4 > size) {
        *ok = 0;
        return 0;
    }
    uint32_t v = (uint32_t)p[*at] << 24 | (uint32_t)p[*at + 1] << 16 | (uint32_t)p[*at + 2] << 8 | p[*at + 3];
    *at += 4;
    return v;
}

static struct sro *deserialize(struct sro *system, const uint8_t *p, uint32_t size, uint32_t *at, int depth, int *ok)
{
    uint32_t kind = get32(p, size, at, ok), refcon = get32(p, size, at, ok), flags = get32(p, size, at, ok);
    uint32_t level = get32(p, size, at, ok), n = get32(p, size, at, ok);
    if (!*ok || kind < K_MODEL || kind > K_WORD || depth > 64 || *at + n > size || level > 100) {
        *ok = 0;
        return NULL;
    }
    struct sro *o = make((enum kind)kind, system);
    o->refcon = refcon;
    o->optional = flags & 1;
    o->enabled = (flags >> 8) & 1;
    o->repeatable = (flags >> 16) & 1;
    o->rejectable = (flags >> 24) & 1;
    o->rejection = (uint16_t)level;
    set_spelling(o, p + *at, n);
    *at += n;
    uint32_t count = get32(p, size, at, ok);
    for (uint32_t k = 0; *ok && k < count; ++k) {
        struct sro *item = deserialize(system, p, size, at, depth + 1, ok);
        if (item && can_hold(o, item)) add_item(o, item);
        else *ok = 0;
        if (item) release(item);
    }
    if (!*ok) {
        release(o);
        return NULL;
    }
    return o;
}

static struct buf flatten(const struct sro *o)
{
    struct buf b = {0};
    put32(&b, FILE_MAGIC);
    put32(&b, 1);
    serialize(&b, o);
    return b;
}

static struct sro *unflatten(struct sro *system, const uint8_t *p, uint32_t size, uint32_t *used)
{
    uint32_t at = 0;
    int ok = 1;
    if (get32(p, size, &at, &ok) != FILE_MAGIC || get32(p, size, &at, &ok) != 1 || !ok) return NULL;
    struct sro *o = deserialize(system, p, size, &at, 0, &ok);
    if (used) *used = at;
    return ok ? o : NULL;
}

BRIDGE(b_SRPutLanguageObjectIntoHandle)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!is_lobj(o) || !A(c, 1)) FAIL(c, kSRBadParameter);
    struct buf b = flatten(o);
    int32_t err = s32_handle_resize(A(c, 1), b.n);
    if (!err) memcpy(g2h(gr32(A(c, 1))), b.p, b.n);
    free(b.p);
    DONE(c, err ? kSROutOfMemory : noErr);
}

BRIDGE(b_SRNewLanguageObjectFromHandle)
{
    pthread_mutex_lock(&lock);
    struct sro *s = system_of(A(c, 0));
    if (!s) FAIL(c, kSRNotARecSystem);
    if (!A(c, 1) || !A(c, 2) || !gr32(A(c, 2))) FAIL(c, kSRBadParameter);
    struct sro *o = unflatten(s, g2h(gr32(A(c, 2))), s32_handle_size(A(c, 2)), NULL);
    if (!o) FAIL(c, kSRCantReadLanguageObject);
    gw32(A(c, 1), o->handle);
    DONE(c, noErr);
}

static int32_t file_io(const char *name, int16_t ref, uint32_t buffer, uint32_t *count)
{
    uint32_t n = gcalloc(1, 4);
    gw32(n, *count);
    uint32_t args[3] = {(uint32_t)ref, n, buffer};
    uint32_t fn = bridge_lookup(name);
    int32_t err = fn ? (int32_t)(int16_t)cpu_call(fn, args, 3) : paramErr;
    *count = gr32(n);
    gfree(n);
    return err;
}

BRIDGE(b_SRPutLanguageObjectIntoDataFile)
{
    pthread_mutex_lock(&lock);
    struct sro *o = obj(A(c, 0));
    if (!o) FAIL(c, kSRNotASpeechObject);
    if (!is_lobj(o)) FAIL(c, kSRBadParameter);
    struct buf b = flatten(o);
    uint32_t g = gmalloc(b.n);
    memcpy(g2h(g), b.p, b.n);
    uint32_t n = b.n;
    int32_t err = file_io("_FSWrite", (int16_t)A(c, 1), g, &n);
    gfree(g);
    free(b.p);
    DONE(c, err);
}

BRIDGE(b_SRNewLanguageObjectFromDataFile)
{
    pthread_mutex_lock(&lock);
    struct sro *s = system_of(A(c, 0));
    if (!s) FAIL(c, kSRNotARecSystem);
    if (!A(c, 1)) FAIL(c, kSRBadParameter);
    int16_t ref = (int16_t)A(c, 2);
    uint32_t mark = gcalloc(1, 4);
    uint32_t pos_args[2] = {(uint32_t)ref, mark};
    uint32_t getpos = bridge_lookup("_GetFPos");
    int32_t err = getpos ? (int32_t)(int16_t)cpu_call(getpos, pos_args, 2) : paramErr;
    uint32_t start = gr32(mark);
    gfree(mark);
    if (err) FAIL(c, err);
    uint32_t cap = 1 << 20, g = gmalloc(cap), n = cap;
    err = file_io("_FSRead", ref, g, &n);
    if (err && err != eofErr) {
        gfree(g);
        FAIL(c, err);
    }
    uint32_t used = 0;
    struct sro *o = unflatten(s, g2h(g), n, &used);
    gfree(g);
    uint32_t setpos = bridge_lookup("_SetFPos");
    uint32_t set_args[3] = {(uint32_t)ref, fsFromStart, start + (o ? used : 0)};
    if (setpos) cpu_call(setpos, set_args, 3);
    if (!o) FAIL(c, kSRCantReadLanguageObject);
    gw32(A(c, 1), o->handle);
    DONE(c, noErr);
}

static void feedback(struct gcall *c)
{
    pthread_mutex_lock(&lock);
    struct sro *r = recognizer_of(A(c, 0));
    if (!r) FAIL(c, kSRNotASpeechObject);
    DONE(c, kSRFeedbackNotAvail);
}

BRIDGE(b_SRFeedback) { feedback(c); }

BRIDGE(b_SRStopSpeech)
{
    pthread_mutex_lock(&lock);
    if (!recognizer_of(A(c, 0))) FAIL(c, kSRNotASpeechObject);
    DONE(c, kSRFeedbackNotAvail);
}

BRIDGE(b_SRSpeechBusy) { R32(c, 0); }

BRIDGE(b_SRProcess) { feedback(c); }

static const struct bridge_def defs[] = {
    BFN("_SROpenRecognitionSystem", b_SROpenRecognitionSystem),
    BFN("_SRCloseRecognitionSystem", b_SRCloseRecognitionSystem),
    BFN("_SRSetProperty", b_SRSetProperty),
    BFN("_SRGetProperty", b_SRGetProperty),
    BFN("_SRReleaseObject", b_SRReleaseObject),
    BFN("_SRGetReference", b_SRGetReference),
    BFN("_SRNewRecognizer", b_SRNewRecognizer),
    BFN("_SRStartListening", b_SRStartListening),
    BFN("_SRStopListening", b_SRStopListening),
    BFN("_SRSetLanguageModel", b_SRSetLanguageModel),
    BFN("_SRGetLanguageModel", b_SRGetLanguageModel),
    BFN("_SRContinueRecognition", b_SRPendingRecognition),
    BFN("_SRCancelRecognition", b_SRPendingRecognition),
    BFN("_SRIdle", b_SRIdle),
    BFN("_SRNewLanguageModel", b_SRNewLanguageModel),
    BFN("_SRNewPath", b_SRNewPath),
    BFN("_SRNewPhrase", b_SRNewPhrase),
    BFN("_SRNewWord", b_SRNewWord),
    BFN("_SRPutLanguageObjectIntoHandle", b_SRPutLanguageObjectIntoHandle),
    BFN("_SRPutLanguageObjectIntoDataFile", b_SRPutLanguageObjectIntoDataFile),
    BFN("_SRNewLanguageObjectFromHandle", b_SRNewLanguageObjectFromHandle),
    BFN("_SRNewLanguageObjectFromDataFile", b_SRNewLanguageObjectFromDataFile),
    BFN("_SREmptyLanguageObject", b_SREmptyLanguageObject),
    BFN("_SRChangeLanguageObject", b_SRChangeLanguageObject),
    BFN("_SRAddLanguageObject", b_SRAddLanguageObject),
    BFN("_SRAddText", b_SRAddText),
    BFN("_SRRemoveLanguageObject", b_SRRemoveLanguageObject),
    BFN("_SRCountItems", b_SRCountItems),
    BFN("_SRGetIndexedItem", b_SRGetIndexedItem),
    BFN("_SRSetIndexedItem", b_SRSetIndexedItem),
    BFN("_SRRemoveIndexedItem", b_SRRemoveIndexedItem),
    BFN("_SRDrawText", b_SRFeedback),
    BFN("_SRDrawRecognizedText", b_SRFeedback),
    BFN("_SRSpeakText", b_SRFeedback),
    BFN("_SRSpeakAndDrawText", b_SRFeedback),
    BFN("_SRStopSpeech", b_SRStopSpeech),
    BFN("_SRSpeechBusy", b_SRSpeechBusy),
    BFN("_SRProcessBegin", b_SRProcess),
    BFN("_SRProcessEnd", b_SRProcess),
    BFN("_NewSRCallBackUPP", bridge_upp_new),
    BFN("_DisposeSRCallBackUPP", bridge_upp_dispose),
    BFN("_InvokeSRCallBackUPP", bridge_upp_invoke1),
};

void speech_recognition_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
