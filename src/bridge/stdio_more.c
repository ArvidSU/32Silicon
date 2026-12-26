#include "bridge.h"
#include "format.h"
#include "../log.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static FILE *F(struct gcall *c, unsigned i) { return bridge_host_file(A(c, i)); }

BRIDGE(b_flockfile)
{
    FILE *f = F(c, 0);
    if (f) flockfile(f);
}
BRIDGE(b_funlockfile)
{
    FILE *f = F(c, 0);
    if (f) funlockfile(f);
}
BRIDGE(b_ftrylockfile)
{
    FILE *f = F(c, 0);
    R32(c, f ? (uint32_t)ftrylockfile(f) : (uint32_t)-1);
}
BRIDGE(b_fpurge)
{
    FILE *f = F(c, 0);
    R32(c, f ? (uint32_t)fpurge(f) : (uint32_t)EOF);
}
BRIDGE(b_getchar_unlocked) { R32(c, (uint32_t)getchar_unlocked()); }
BRIDGE(b_getw)
{
    FILE *f = F(c, 0);
    R32(c, f ? (uint32_t)getw(f) : (uint32_t)EOF);
}
BRIDGE(b_putw)
{
    FILE *f = F(c, 1);
    R32(c, f ? (uint32_t)putw((int)A(c, 0), f) : (uint32_t)EOF);
}
BRIDGE(b_setbuffer)
{
    FILE *f = F(c, 0);
    if (f) setbuffer(f, AP(c, 1), (int)A(c, 2));
}

BRIDGE(b_gets)
{
    uint32_t buffer = A(c, 0), at = buffer;
    int ch, any = 0;
    while ((ch = getc(stdin)) != EOF && ch != '\n') {
        gw8(at++, (uint8_t)ch);
        any = 1;
    }
    if (ch == EOF && !any) {
        R32(c, 0);
        return;
    }
    gw8(at, 0);
    R32(c, buffer);
}

struct line_buffer {
    FILE *file;
    uint32_t guest;
    size_t capacity;
};

static struct line_buffer lines[64];
static pthread_mutex_t lines_lock = PTHREAD_MUTEX_INITIALIZER;

BRIDGE(b_fgetln)
{
    FILE *f = F(c, 0);
    size_t length = 0;
    char *line = f ? fgetln(f, &length) : NULL;
    if (!line) {
        if (A(c, 1)) gw32(A(c, 1), 0);
        R32(c, 0);
        return;
    }
    pthread_mutex_lock(&lines_lock);
    struct line_buffer *slot = NULL;
    for (int k = 0; k < 64 && !slot; ++k)
        if (lines[k].file == f) slot = &lines[k];
    for (int k = 0; k < 64 && !slot; ++k)
        if (!lines[k].file) slot = &lines[k];
    if (!slot) slot = &lines[0];
    if (slot->file != f || slot->capacity < length + 1) {
        if (slot->guest) gfree(slot->guest);
        slot->capacity = length + 1 > 256 ? length + 1 : 256;
        slot->guest = gmalloc(slot->capacity);
        slot->file = f;
    }
    memcpy(g2h(slot->guest), line, length);
    gw8(slot->guest + (uint32_t)length, 0);
    uint32_t result = slot->guest;
    pthread_mutex_unlock(&lines_lock);
    if (A(c, 1)) gw32(A(c, 1), (uint32_t)length);
    R32(c, result);
}

BRIDGE(b_fgetwc)
{
    FILE *f = F(c, 0);
    R32(c, f ? (uint32_t)fgetwc(f) : (uint32_t)WEOF);
}
BRIDGE(b_fputwc)
{
    FILE *f = F(c, 1);
    R32(c, f ? (uint32_t)fputwc((wchar_t)A(c, 0), f) : (uint32_t)WEOF);
}
BRIDGE(b_ungetwc)
{
    FILE *f = F(c, 1);
    R32(c, f ? (uint32_t)ungetwc((wint_t)A(c, 0), f) : (uint32_t)WEOF);
}
BRIDGE(b_getwchar) { R32(c, (uint32_t)getwchar()); }
BRIDGE(b_putwchar) { R32(c, (uint32_t)putwchar((wchar_t)A(c, 0))); }
BRIDGE(b_fwide)
{
    FILE *f = F(c, 0);
    R32(c, f ? (uint32_t)fwide(f, (int)A(c, 1)) : 0);
}
BRIDGE(b_fgetws)
{
    FILE *f = F(c, 2);
    wchar_t *r = f && A(c, 0) ? fgetws(AP(c, 0), (int)A(c, 1), f) : NULL;
    R32(c, r ? A(c, 0) : 0);
}

static int wide_print(FILE *f, uint32_t format, uint32_t va_address)
{
    if (!f || !format) {
        errno = EINVAL;
        return -1;
    }
    struct s32_buffer fmt, text;
    s32_buffer_init(&fmt);
    s32_buffer_init(&text);
    s32_wide_to_utf8(format, s32_wide_length(format), &fmt);
    s32_buffer_append(&fmt, "", 1);
    struct gva va = {va_address};
    s32_format(&text, fmt.data, &va);
    uint32_t *wide = calloc(text.length + 1, sizeof(uint32_t));
    size_t count = s32_utf8_decode((const unsigned char *)text.data, text.length, wide, text.length);
    int result = (int)count;
    for (size_t k = 0; k < count; ++k) {
        if (fputwc((wchar_t)wide[k], f) == WEOF) {
            result = -1;
            break;
        }
    }
    free(wide);
    s32_buffer_free(&fmt);
    s32_buffer_free(&text);
    return result;
}

BRIDGE(b_fwprintf) { R32(c, (uint32_t)wide_print(F(c, 0), A(c, 1), c->sp + 12)); }
BRIDGE(b_vfwprintf) { R32(c, (uint32_t)wide_print(F(c, 0), A(c, 1), A(c, 2))); }
BRIDGE(b_wprintf) { R32(c, (uint32_t)wide_print(stdout, A(c, 0), c->sp + 8)); }
BRIDGE(b_vwprintf) { R32(c, (uint32_t)wide_print(stdout, A(c, 0), A(c, 1))); }

static int wide_scan(FILE *f, uint32_t format, uint32_t va_address)
{
    struct gva va = {va_address};
    return f && format ? s32_scan_wide(0, f, format, &va) : EOF;
}

BRIDGE(b_fwscanf) { R32(c, (uint32_t)wide_scan(F(c, 0), A(c, 1), c->sp + 12)); }
BRIDGE(b_vfwscanf) { R32(c, (uint32_t)wide_scan(F(c, 0), A(c, 1), A(c, 2))); }
BRIDGE(b_wscanf) { R32(c, (uint32_t)wide_scan(stdin, A(c, 0), c->sp + 8)); }
BRIDGE(b_vwscanf) { R32(c, (uint32_t)wide_scan(stdin, A(c, 0), A(c, 1))); }

BRIDGE(b_vscanf)
{
    struct gva va = {A(c, 1)};
    R32(c, (uint32_t)s32_scan_file(stdin, AS(c, 0), &va));
}

BRIDGE(b_svfscanf)
{
    FILE *f = F(c, 0);
    struct gva va = {A(c, 2)};
    R32(c, f ? (uint32_t)s32_scan_file(f, AS(c, 1), &va) : (uint32_t)EOF);
}

struct cookie {
    uint32_t cookie, read, write, seek, close;
    uint32_t scratch;
    int scratch_size;
};

static uint32_t scratch(struct cookie *k, int size)
{
    if (size > k->scratch_size) {
        if (k->scratch) gfree(k->scratch);
        k->scratch = gmalloc((size_t)size);
        k->scratch_size = size;
    }
    return k->scratch;
}

static int cookie_read(void *opaque, char *buffer, int size)
{
    struct cookie *k = opaque;
    uint32_t g = scratch(k, size);
    uint32_t args[3] = {k->cookie, g, (uint32_t)size};
    int n = (int)(uint32_t)cpu_call(k->read, args, 3);
    if (n > 0) memcpy(buffer, g2h(g), (size_t)(n < size ? n : size));
    return n;
}

static int cookie_write(void *opaque, const char *buffer, int size)
{
    struct cookie *k = opaque;
    uint32_t g = scratch(k, size);
    memcpy(g2h(g), buffer, (size_t)size);
    uint32_t args[3] = {k->cookie, g, (uint32_t)size};
    return (int)(uint32_t)cpu_call(k->write, args, 3);
}

static fpos_t cookie_seek(void *opaque, fpos_t offset, int whence)
{
    struct cookie *k = opaque;
    uint32_t args[4] = {k->cookie, (uint32_t)offset, (uint32_t)((uint64_t)offset >> 32), (uint32_t)whence};
    return (fpos_t)cpu_call(k->seek, args, 4);
}

static int cookie_close(void *opaque)
{
    struct cookie *k = opaque;
    int r = k->close ? (int)(uint32_t)cpu_call(k->close, &k->cookie, 1) : 0;
    if (k->scratch) gfree(k->scratch);
    free(k);
    return r;
}

BRIDGE(b_funopen)
{
    struct cookie *k = calloc(1, sizeof(*k));
    *k = (struct cookie){A(c, 0), A(c, 1), A(c, 2), A(c, 3), A(c, 4), 0, 0};
    FILE *f = funopen(k, k->read ? cookie_read : NULL, k->write ? cookie_write : NULL, k->seek ? cookie_seek : NULL,
                      cookie_close);
    if (!f) {
        guest_set_errno(errno);
        free(k);
        R32(c, 0);
        return;
    }
    R32(c, bridge_guest_file(f));
}

static uint32_t thread_copy(uint32_t *slot, const char *text)
{
    if (*slot) gfree(*slot);
    *slot = text ? gstrdup(text) : 0;
    return *slot;
}

BRIDGE(b_ctermid)
{
    static __thread uint32_t copy;
    if (A(c, 0)) {
        ctermid(AP(c, 0));
        R32(c, A(c, 0));
        return;
    }
    R32(c, thread_copy(&copy, ctermid(NULL)));
}

BRIDGE(b_ctermid_r)
{
    if (!A(c, 0)) {
        R32(c, 0);
        return;
    }
    R32(c, ctermid_r(AP(c, 0)) ? A(c, 0) : 0);
}

BRIDGE(b_ttyname)
{
    static __thread uint32_t copy;
    const char *name = ttyname((int)A(c, 0));
    if (!name) guest_set_errno(errno);
    R32(c, thread_copy(&copy, name));
}

BRIDGE(b_ptsname)
{
    static __thread uint32_t copy;
    const char *name = ptsname((int)A(c, 0));
    if (!name) guest_set_errno(errno);
    R32(c, thread_copy(&copy, name));
}

BRIDGE(b_getpass)
{
    static __thread uint32_t copy;
    const char *text = getpass(AS(c, 0) ? AS(c, 0) : "");
    R32(c, thread_copy(&copy, text));
}

BRIDGE(b_tempnam)
{
    char *name = tempnam(AS(c, 0), AS(c, 1));
    if (!name) {
        guest_set_errno(errno);
        R32(c, 0);
        return;
    }
    uint32_t copy = gstrdup(name);
    free(name);
    R32(c, copy);
}

BRIDGE(b_mktemp)
{
    if (!A(c, 0)) {
        R32(c, 0);
        return;
    }
    char *r = mktemp(AP(c, 0));
    if (!r) guest_set_errno(errno);
    R32(c, r ? A(c, 0) : 0);
}

static const struct bridge_def defs[] = {
    BFN("_flockfile", b_flockfile),
    BFN("_funlockfile", b_funlockfile),
    BFN("_ftrylockfile", b_ftrylockfile),
    BFN("_fpurge", b_fpurge),
    BFN("_getchar_unlocked", b_getchar_unlocked),
    BFN("_getw", b_getw),
    BFN("_putw", b_putw),
    BFN("_setbuffer", b_setbuffer),
    BFN("_gets", b_gets),
    BFN("_fgetln", b_fgetln),
    BFN("_fgetwc", b_fgetwc),
    BFN("_getwc", b_fgetwc),
    BFN("_fputwc", b_fputwc),
    BFN("_putwc", b_fputwc),
    BFN("_ungetwc", b_ungetwc),
    BFN("_getwchar", b_getwchar),
    BFN("_putwchar", b_putwchar),
    BFN("_fwide", b_fwide),
    BFN("_fgetws", b_fgetws),
    BFN("_fwprintf", b_fwprintf),
    BFN("_vfwprintf", b_vfwprintf),
    BFN("_wprintf", b_wprintf),
    BFN("_vwprintf", b_vwprintf),
    BFN("_fwscanf", b_fwscanf),
    BFN("_vfwscanf", b_vfwscanf),
    BFN("_wscanf", b_wscanf),
    BFN("_vwscanf", b_vwscanf),
    BFN("_vscanf", b_vscanf),
    BFN("___svfscanf", b_svfscanf),
    BFN("_funopen", b_funopen),
    BFN("_ctermid", b_ctermid),
    BFN("_ctermid_r", b_ctermid_r),
    BFN("_ttyname", b_ttyname),
    BFN("_ptsname", b_ptsname),
    BFN("_getpass", b_getpass),
    BFN("_tempnam", b_tempnam),
    BFN("_mktemp", b_mktemp),
};

void bridge_stdio_more_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
