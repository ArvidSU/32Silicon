#include "bridge.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <ttyent.h>
#include <unistd.h>
#include <util.h>
#include <utmpx.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { G_UTMPX_SIZE = 628, G_LAST_SIZE = 296, G_NAME = 8, G_LINE = 8, G_HOST = 16 };

struct lastlogx *getlastlogx(uid_t uid, struct lastlogx *out);
struct lastlogx *getlastlogxbyname(const char *user, struct lastlogx *out);
struct utmpx *getutxent_wtmp(void);
void setutxent_wtmp(int descending);
void endutxent_wtmp(void);
int utmpxname(const char *path);
int wtmpxname(const char *path);
void logwtmp(const char *line, const char *name, const char *host);

static struct utmpx entry_in(uint32_t guest)
{
    struct utmpx u;
    memset(&u, 0, sizeof(u));
    memcpy(u.ut_user, g2h(guest), 256);
    memcpy(u.ut_id, g2h(guest + 256), 4);
    memcpy(u.ut_line, g2h(guest + 260), 32);
    u.ut_pid = (pid_t)gr32(guest + 292);
    u.ut_type = (short)gr16(guest + 296);
    u.ut_tv.tv_sec = (int32_t)gr32(guest + 300);
    u.ut_tv.tv_usec = (int32_t)gr32(guest + 304);
    memcpy(u.ut_host, g2h(guest + 308), 256);
    return u;
}

static void entry_fill(uint32_t guest, const struct utmpx *u)
{
    memset(g2h(guest), 0, G_UTMPX_SIZE);
    memcpy(g2h(guest), u->ut_user, 256);
    memcpy(g2h(guest + 256), u->ut_id, 4);
    memcpy(g2h(guest + 260), u->ut_line, 32);
    gw32(guest + 292, (uint32_t)u->ut_pid);
    gw16(guest + 296, (uint16_t)u->ut_type);
    gw32(guest + 300, (uint32_t)u->ut_tv.tv_sec);
    gw32(guest + 304, (uint32_t)u->ut_tv.tv_usec);
    memcpy(g2h(guest + 308), u->ut_host, 256);
}

static void entry_out(struct gcall *c, const struct utmpx *u)
{
    static uint32_t cell;
    if (!u) {
        guest_set_errno(errno);
        R32(c, 0);
        return;
    }
    if (!cell) cell = gcalloc(1, G_UTMPX_SIZE);
    entry_fill(cell, u);
    R32(c, cell);
}

BRIDGE(b_setutxent) { (void)c; setutxent(); }
BRIDGE(b_endutxent) { (void)c; endutxent(); }
BRIDGE(b_getutxent) { entry_out(c, getutxent()); }
BRIDGE(b_getutxid) { struct utmpx u = entry_in(A(c, 0)); entry_out(c, getutxid(&u)); }
BRIDGE(b_getutxline) { struct utmpx u = entry_in(A(c, 0)); entry_out(c, getutxline(&u)); }
BRIDGE(b_pututxline) { struct utmpx u = entry_in(A(c, 0)); entry_out(c, pututxline(&u)); }
BRIDGE(b_setutxent_wtmp) { setutxent_wtmp((int)A(c, 0)); }
BRIDGE(b_endutxent_wtmp) { (void)c; endutxent_wtmp(); }
BRIDGE(b_getutxent_wtmp) { entry_out(c, getutxent_wtmp()); }

static int named_right(const char *path) { return !path || (*path && path[strlen(path) - 1] == 'x'); }
BRIDGE(b_utmpxname) { R32(c, named_right(AP(c, 0)) ? (uint32_t)utmpxname(AP(c, 0)) : 0); }
BRIDGE(b_wtmpxname) { R32(c, named_right(AP(c, 0)) ? (uint32_t)wtmpxname(AP(c, 0)) : 0); }

static void last_out(struct gcall *c, const struct lastlogx *last)
{
    if (!last) {
        R32(c, 0);
        return;
    }
    uint32_t out = A(c, 1) ? A(c, 1) : gcalloc(1, G_LAST_SIZE);
    gw32(out, (uint32_t)last->ll_tv.tv_sec);
    gw32(out + 4, (uint32_t)last->ll_tv.tv_usec);
    memcpy(g2h(out + 8), last->ll_line, 32);
    memcpy(g2h(out + 40), last->ll_host, 256);
    R32(c, out);
}

BRIDGE(b_getlastlogx) { struct lastlogx last; last_out(c, getlastlogx(A(c, 0), &last)); }
BRIDGE(b_getlastlogxbyname) { struct lastlogx last; last_out(c, getlastlogxbyname(AS(c, 0), &last)); }

/* struct utmp: ut_line 0, ut_name 8, ut_host 16, ut_time 32 */

static struct utmpx old_in(uint32_t old)
{
    struct utmpx u;
    memset(&u, 0, sizeof(u));
    memcpy(u.ut_line, g2h(old), G_LINE);
    memcpy(u.ut_user, g2h(old + 8), G_NAME);
    memcpy(u.ut_host, g2h(old + 16), G_HOST);
    u.ut_tv.tv_sec = (int32_t)gr32(old + 32);
    u.ut_type = USER_PROCESS;
    u.ut_pid = getpid();
    return u;
}

BRIDGE(b_getutmp)
{
    struct utmpx u = entry_in(A(c, 0));
    uint32_t old = A(c, 1);
    memcpy(g2h(old), u.ut_line, G_LINE);
    memcpy(g2h(old + 8), u.ut_user, G_NAME);
    memcpy(g2h(old + 16), u.ut_host, G_HOST);
    gw32(old + 32, (uint32_t)u.ut_tv.tv_sec);
}

BRIDGE(b_getutmpx) { struct utmpx u = old_in(A(c, 0)); entry_fill(A(c, 1), &u); }

BRIDGE(b_login)
{
    struct utmpx u = old_in(A(c, 0));
    size_t length = strnlen(u.ut_line, sizeof(u.ut_line)), from = length > 4 ? length - 4 : 0;
    memcpy(u.ut_id, u.ut_line + from, length - from);
    pututxline(&u);
}

BRIDGE(b_logout)
{
    struct utmpx wanted, *found;
    memset(&wanted, 0, sizeof(wanted));
    strlcpy(wanted.ut_line, AS(c, 0), sizeof(wanted.ut_line));
    setutxent();
    found = getutxline(&wanted);
    if (found) {
        struct utmpx u = *found;
        u.ut_type = DEAD_PROCESS;
        gettimeofday(&u.ut_tv, NULL);
        found = pututxline(&u);
    }
    endutxent();
    R32(c, found != NULL);
}

BRIDGE(b_logwtmp) { logwtmp(AS(c, 0), AS(c, 1), AS(c, 2)); }

static uint32_t terminal_text(const char *text) { return text ? gstrdup(text) : 0; }

static void terminal_out(struct gcall *c, const struct ttyent *t)
{
    static uint32_t cell;
    if (!t) {
        R32(c, 0);
        return;
    }
    if (!cell) cell = gcalloc(8, 4);
    for (uint32_t k = 0; k < 8; ++k)
        if (k != 3 && gr32(cell + 4 * k)) gfree(gr32(cell + 4 * k));
    gw32(cell, terminal_text(t->ty_name));
    gw32(cell + 4, terminal_text(t->ty_getty));
    gw32(cell + 8, terminal_text(t->ty_type));
    gw32(cell + 12, (uint32_t)t->ty_status);
    gw32(cell + 16, terminal_text(t->ty_window));
    gw32(cell + 20, terminal_text(t->ty_onerror));
    gw32(cell + 24, terminal_text(t->ty_onoption));
    gw32(cell + 28, terminal_text(t->ty_comment));
    R32(c, cell);
}

BRIDGE(b_getttyent) { terminal_out(c, getttyent()); }
BRIDGE(b_getttynam) { terminal_out(c, getttynam(AS(c, 0))); }
BRIDGE(b_setttyent) { R32(c, (uint32_t)setttyent()); }
BRIDGE(b_endttyent) { R32(c, (uint32_t)endttyent()); }

BRIDGE(b_opendev)
{
    static uint32_t cell;
    char *path = NULL;
    int fd = opendev(gp(A(c, 0)), (int)A(c, 1), (int)A(c, 2), &path);
    if (fd < 0) guest_set_errno(errno);
    if (A(c, 3) && path) {
        if (cell) gfree(cell);
        cell = gstrdup(path);
        gw32(A(c, 3), cell);
    }
    R32(c, (uint32_t)fd);
}

/* macOS has no /etc/disktab */
BRIDGE(b_getdiskbyname) { R32(c, 0); }

static const struct bridge_def defs[] = {
#define D(name) BFN("_" #name, b_##name)
    D(setutxent), D(endutxent), D(getutxent), D(getutxid), D(getutxline), D(pututxline), D(setutxent_wtmp), D(endutxent_wtmp),
    D(getutxent_wtmp), D(utmpxname), D(wtmpxname), D(getlastlogx), D(getlastlogxbyname), D(getutmp), D(getutmpx), D(login), D(logout),
    D(logwtmp), D(getttyent), D(getttynam), D(setttyent), D(endttyent), D(opendev), D(getdiskbyname),
};

void bridge_login_records_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
