#import <AppKit/AppKit.h>

#include "panels.h"
#include "window.h"
#include "../log.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static struct panel_waiter *waiters;

static char *expand(const char *path, size_t n)
{
    const char *home = getenv("HOME");
    char *out;
    if (n >= 2 && path[0] == '~' && path[1] == '/') {
        size_t h = home ? strlen(home) : 0;
        out = malloc(h + n);
        memcpy(out, home ? home : "", h);
        memcpy(out + h, path + 1, n - 1);
        out[h + n - 1] = 0;
        return out;
    }
    out = malloc(n + 1);
    memcpy(out, path, n);
    out[n] = 0;
    return out;
}

static int component(const char **p, long *out)
{
    char *end = NULL;
    while (**p == ' ') ++*p;
    long v = strtol(*p, &end, 0);
    if (end == *p || v < 0 || v > 65535) return 0;
    *p = end;
    *out = v;
    return 1;
}

int panel_parse(const char *text, struct panel_answer *out)
{
    memset(out, 0, sizeof(*out));
    out->text = strdup(text);
    static const struct {
        const char *word;
        int kind;
    } words[] = {{"cancel", PANEL_CANCEL}, {"ok", PANEL_OK}, {"save", PANEL_SAVE}, {"dontsave", PANEL_DONTSAVE},
                 {"discard", PANEL_DISCARD}, {"review", PANEL_REVIEW}};
    for (size_t k = 0; k < sizeof(words) / sizeof(words[0]); ++k) {
        if (!strcmp(text, words[k].word)) return out->kind = words[k].kind;
    }
    if (!strncmp(text, "color:", 6)) {
        const char *p = text + 6;
        long v[3];
        for (int k = 0; k < 3; ++k) {
            if (!component(&p, &v[k]) || (k < 2 && *p++ != ',')) return out->kind = PANEL_UNKNOWN;
        }
        while (*p == ' ') ++p;
        if (*p) return out->kind = PANEL_UNKNOWN;
        for (int k = 0; k < 3; ++k) out->rgb[k] = (uint16_t)v[k];
        return out->kind = PANEL_COLOR;
    }
    if (text[0] != '/' && strncmp(text, "~/", 2)) return out->kind = PANEL_UNKNOWN;
    for (const char *p = text; *p;) {
        size_t n = strcspn(p, "|");
        if (n && (p[0] == '/' || (n >= 2 && !strncmp(p, "~/", 2)))) {
            out->paths = realloc(out->paths, sizeof(char *) * (size_t)(out->count + 1));
            out->paths[out->count++] = expand(p, n);
        } else if (n) {
            panel_free(out);
            out->text = strdup(text);
            return out->kind = PANEL_UNKNOWN;
        }
        p += n;
        if (*p == '|') ++p;
    }
    return out->kind = out->count ? PANEL_PATHS : PANEL_UNKNOWN;
}

void panel_free(struct panel_answer *a)
{
    for (int k = 0; k < a->count; ++k) free(a->paths[k]);
    free(a->paths);
    free(a->text);
    memset(a, 0, sizeof(*a));
}

void panel_unfit(const char *kind, const struct panel_answer *a)
{
    s32_warn("panel: the answer \"%s\" does not fit %s; cancelling it", a->text ? a->text : "", kind);
}

int panel_take(const char *kind, struct panel_answer *out)
{
    memset(out, 0, sizeof(*out));
    for (;;) {
        const char *text = getenv("S32_PANEL_ANSWERS");
        if (!text || !*text) return 0;
        size_t n = strcspn(text, ";");
        char *first = strndup(text, n);
        const char *rest = text[n] ? text + n + 1 : "";
        if (*rest) {
            char *copy = strdup(rest);
            setenv("S32_PANEL_ANSWERS", copy, 1);
            free(copy);
        } else {
            unsetenv("S32_PANEL_ANSWERS");
        }
        if (!*first) {
            free(first);
            continue;
        }
        panel_parse(first, out);
        s32_debug("panel: %s answered with %s", kind, first);
        free(first);
        return 1;
    }
}

void panel_waiter_add(struct panel_waiter *w)
{
    w->done = 0;
    w->next = waiters;
    waiters = w;
}

void panel_waiter_remove(struct panel_waiter *w)
{
    for (struct panel_waiter **p = &waiters; *p; p = &(*p)->next) {
        if (*p == w) {
            *p = w->next;
            break;
        }
    }
    w->next = NULL;
}

int panel_script_pending(void) { return s32_input_script_pending("panel"); }

static void run_loop_pump(double wait) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, wait, true); }

int panel_next(const char *kind, struct panel_answer *out, void (*pump)(double wait))
{
    if (panel_take(kind, out)) return 1;
    if (!s32_headless() || !panel_script_pending()) return 0;
    struct panel_waiter w;
    memset(&w, 0, sizeof(w));
    w.kind = kind;
    panel_waiter_add(&w);
    s32_debug("panel: %s waits for the input script", kind);
    while (!w.done && panel_script_pending()) {
        (pump ? pump : run_loop_pump)(0.05);
        if (!w.done) s32_input_script_poll();
    }
    panel_waiter_remove(&w);
    if (!w.done) return 0;
    *out = w.answer;
    return 1;
}

static int end_host_panel(const struct panel_answer *a)
{
    for (NSWindow *window in [NSApp orderedWindows]) {
        if (![window isKindOfClass:[NSSavePanel class]] || ![window isVisible]) continue;
        NSSavePanel *panel = (NSSavePanel *)window;
        if (a->kind == PANEL_CANCEL) {
            [panel cancel:nil];
        } else if (a->kind == PANEL_OK) {
            [panel ok:nil];
        } else if (a->kind == PANEL_PATHS && ![panel isKindOfClass:[NSOpenPanel class]]) {
            NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:a->paths[0]]];
            [panel setDirectoryURL:[url URLByDeletingLastPathComponent]];
            [panel setNameFieldStringValue:[url lastPathComponent]];
            [panel ok:nil];
        } else {
            panel_unfit(object_getClassName(panel), a);
            [panel cancel:nil];
        }
        return 1;
    }
    return 0;
}

int s32_panel_script(const char *text)
{
    struct panel_answer a;
    panel_parse(text, &a);
    struct panel_waiter *w = waiters;
    if (w) {
        panel_waiter_remove(w);
        s32_debug("panel: %s answered by the input script with %s", w->kind, text);
        w->answer = a;
        w->done = 1;
        if (w->answered) w->answered(w);
        return 1;
    }
    int ended = !s32_headless() && NSApp && end_host_panel(&a);
    if (!ended) s32_warn("input script: no panel is running for panel:%s", text);
    panel_free(&a);
    return ended;
}
