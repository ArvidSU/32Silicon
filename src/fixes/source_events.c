#include "fixes.h"
#include "../bridge/bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"
#include "../loader/loader.h"
#include "../log.h"

#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <string.h>

/* Valve's Source games on the Mac whose own client.dylib and server.dylib are older than the bin folder they share with
   the engine, such as Half-Life 2: Lost Coast.

   CThreadEvent grew by one word, a counter that CThreadEvent::Set adds to. The older libraries make room for the old
   size, in their read/write locks and in the thread that saves achievements, and libtier0 works with the new one. In a
   lock the counter falls on the number of writers, so after the first Set the lock looks taken and the game waits for
   ever while loading. In the thread the last fields land in the buffer for the name of the game's folder.

   The fix gives each of these objects a twin of the new size. Calls to libtier0 get the twin, and the old event holds
   its address. The three functions of the lock that use both sizes are written out here. The thread's twin has a table
   of virtual functions that leads back to the old object. */

enum {
    OLD_EVENT = 0x54,
    NEW_EVENT = 0x58,
    TWIN_MARK = NEW_EVENT,
    TWIN_OWNER = NEW_EVENT + 4,
    TWIN_SIZE = NEW_EVENT + 8,
    MARK = 0x65766e74,
    CAN_WRITE = 0x40,
    CAN_READ = CAN_WRITE + OLD_EVENT,
    WRITERS = CAN_READ + OLD_EVENT,
    READERS = WRITERS + 4,
    WAITING_READERS = WRITERS + 8,
    THREAD_SIZE = 0x200,
    THREAD_SLOTS = 8,
    STUB = 32,
};

static struct {
    uint32_t event_create, event_set, event_reset, event_wait, event_destroy, mutex_lock, mutex_unlock;
} tier0;

static uint32_t call(uint32_t function, uint32_t a, uint32_t b)
{
    const uint32_t args[] = {a, b};
    return (uint32_t)cpu_call(function, args, 2);
}

static uint32_t twin_of(uint32_t event)
{
    uint32_t twin = gr32(event);
    int ours = gmem_is_mapped(twin, TWIN_SIZE) && gr32(twin + TWIN_MARK) == MARK && gr32(twin + TWIN_OWNER) == event;
    return ours ? twin : event;
}

BRIDGE(b_event_create)
{
    uint32_t event = A(c, 0), twin = gcalloc(1, TWIN_SIZE);
    call(tier0.event_create, twin, A(c, 1));
    gw32(twin + TWIN_MARK, MARK);
    gw32(twin + TWIN_OWNER, event);
    gw32(event, twin);
}

BRIDGE(b_event_set) { R32(c, call(tier0.event_set, twin_of(A(c, 0)), 0)); }
BRIDGE(b_event_reset) { R32(c, call(tier0.event_reset, twin_of(A(c, 0)), 0)); }
BRIDGE(b_event_wait) { R32(c, call(tier0.event_wait, twin_of(A(c, 0)), A(c, 1))); }

BRIDGE(b_event_destroy)
{
    uint32_t event = A(c, 0), twin = twin_of(event);
    call(tier0.event_destroy, twin, 0);
    if (twin == event) return;
    gw32(event, 0);
    gfree(twin);
}

BRIDGE(b_wait_for_read)
{
    uint32_t lock = A(c, 0);
    gw32(lock + WAITING_READERS, gr32(lock + WAITING_READERS) + 1);
    do {
        call(tier0.mutex_unlock, lock, 0);
        call(tier0.event_wait, twin_of(lock + CAN_READ), UINT32_MAX);
        call(tier0.mutex_lock, lock, 0);
    } while (gr32(lock + WRITERS));
    gw32(lock + WAITING_READERS, gr32(lock + WAITING_READERS) - 1);
}

BRIDGE(b_lock_for_write)
{
    uint32_t lock = A(c, 0);
    call(tier0.mutex_lock, lock, 0);
    uint32_t writers = gr32(lock + WRITERS), taken = writers | gr32(lock + READERS);
    gw32(lock + WRITERS, writers + 1);
    call(tier0.event_reset, twin_of(lock + CAN_READ), 0);
    call(tier0.mutex_unlock, lock, 0);
    if (taken) call(tier0.event_wait, twin_of(lock + CAN_WRITE), UINT32_MAX);
}

BRIDGE(b_unlock_write)
{
    uint32_t lock = A(c, 0);
    call(tier0.mutex_lock, lock, 0);
    uint32_t writers = gr32(lock + WRITERS) - 1;
    gw32(lock + WRITERS, writers);
    if (writers) call(tier0.event_set, twin_of(lock + CAN_WRITE), 0);
    else if (gr32(lock + WAITING_READERS)) call(tier0.event_set, twin_of(lock + CAN_READ), 0);
    call(tier0.mutex_unlock, lock, 0);
}

static const struct {
    const char *symbol;
    bridge_fn function;
} replacements[] = {
    {"__ZN12CThreadEventC1Eb", b_event_create},
    {"__ZN12CThreadEventC2Eb", b_event_create},
    {"__ZN12CThreadEvent3SetEv", b_event_set},
    {"__ZN12CThreadEvent5ResetEv", b_event_reset},
    {"__ZN17CThreadSyncObject4WaitEj", b_event_wait},
    {"__ZN17CThreadSyncObjectD1Ev", b_event_destroy},
    {"__ZN17CThreadSyncObjectD2Ev", b_event_destroy},
    {"__ZN13CThreadRWLock11WaitForReadEv", b_wait_for_read},
    {"__ZN13CThreadRWLock12LockForWriteEv", b_lock_for_write},
    {"__ZN13CThreadRWLock11UnlockWriteEv", b_unlock_write},
};

struct twins {
    uint32_t thread, twin, table, create, code, used;
};

static uint32_t stub(struct twins *t, uint32_t from, uint32_t to, uint32_t function)
{
    /* cmpl $from, 4(%esp); jne 1f; movl $to, 4(%esp); 1: jmp function */
    uint8_t code[] = {0x81, 0x7c, 0x24, 0x04, 0, 0, 0, 0, 0x75, 0x08, 0xc7, 0x44, 0x24, 0x04, 0, 0, 0, 0, 0xe9, 0, 0, 0, 0};
    uint32_t at = t->code + STUB * t->used++, relative = function - (at + sizeof(code));
    memcpy(code + 4, &from, 4);
    memcpy(code + 14, &to, 4);
    memcpy(code + 19, &relative, 4);
    memcpy(g2h(at), code, sizeof(code));
    return at;
}

static struct twins threads[2];

static void create_thread(const struct twins *t)
{
    call(t->create, t->twin, 0);
    gw32(t->twin, t->table);
}

BRIDGE(b_create_thread_0) { create_thread(&threads[0]); }
BRIDGE(b_create_thread_1) { create_thread(&threads[1]); }

static int prepare_thread(struct gimage *image, struct twins *t, const struct gimage *library)
{
    uint32_t table = loader_local_symbol(image, "__ZTV22CAchievementSaveThread") + 8;
    t->thread = loader_local_symbol(image, "__ZL23g_AchievementSaveThread");
    t->create = loader_lookup_global("__ZN13CWorkerThreadC2Ev");
    if (!t->thread || table == 8 || !t->create) return 0;
    t->code = gmem_map(0, 0x1000, GPROT_RWX, 0);
    t->twin = gcalloc(1, THREAD_SIZE);
    t->table = gcalloc(THREAD_SLOTS, 4);
    if (!t->code || !t->twin || !t->table) return 0;
    for (uint32_t k = 0; k < THREAD_SLOTS; ++k) {
        uint32_t function = gr32(table + 4 * k);
        int inherited = loader_image_at(function) == library;
        gw32(t->table + 4 * k, inherited ? function : stub(t, t->twin, t->thread, function));
        if (!inherited) continue;
        uint32_t entry = stub(t, t->thread, t->twin, function);
        fixes_patch(table + 4 * k, &entry, 4);
    }
    return 1;
}

static uint32_t replacement(const char *name, struct twins *t)
{
    for (unsigned k = 0; k < sizeof(replacements) / sizeof(replacements[0]); ++k)
        if (!strcmp(name, replacements[k].symbol)) return bridge_callback(replacements[k].function, name);
    if (!t) return 0;
    if (!strncmp(name, "__ZN13CWorkerThreadC", 20))
        return bridge_callback(t == threads ? b_create_thread_0 : b_create_thread_1, name);
    if (strncmp(name, "__ZN7CThread", 12) && strncmp(name, "__ZN13CWorkerThread", 19)) return 0;
    uint32_t function = loader_lookup_global(name);
    return function ? stub(t, t->thread, t->twin, function) : 0;
}

static void redirect_imports(struct gimage *image, struct twins *t)
{
    const uint32_t *indirect = (const void *)(image->file + image->dysymtab->indirectsymoff);
    const struct nlist *symbols = (const void *)(image->file + image->symtab->symoff);
    const char *names = (const char *)image->file + image->symtab->stroff;
    for (unsigned k = 0; k < image->nsections; ++k) {
        const struct gsection *s = &image->sections[k];
        uint32_t type = s->flags & SECTION_TYPE;
        if (type != S_LAZY_SYMBOL_POINTERS && type != S_NON_LAZY_SYMBOL_POINTERS) continue;
        for (uint32_t n = 0; n < s->size / 4 && s->reserved1 + n < image->dysymtab->nindirectsyms; ++n) {
            uint32_t index = indirect[s->reserved1 + n];
            if (index >= image->symtab->nsyms || symbols[index].n_un.n_strx >= image->symtab->strsize) continue;
            uint32_t function = replacement(names + symbols[index].n_un.n_strx, t);
            if (function) fixes_patch(s->addr + 4 * n, &function, 4);
        }
    }
}

/* The distance between the two events of the lock a new symbol table makes. */
static uint32_t event_size(struct gimage *image)
{
    uint32_t create = loader_local_symbol(image, "__ZN10CUtlSymbol10InitializeEv");
    if (!create || !gmem_is_mapped(create, 0x100)) return 0;
    const uint8_t *code = g2h(create);
    for (unsigned k = 0, first = 0; k < 0xf0; ++k) {
        static const uint8_t pass_ebx[] = {0x89, 0x1c, 0x24, 0xc7, 0x44, 0x24, 0x04, 0, 0, 0, 0, 0xe8};
        static const uint8_t pass_eax[] = {0x89, 0x04, 0x24, 0xc7, 0x44, 0x24, 0x04, 1, 0, 0, 0, 0xe8};
        if (code[k] != 0x8d) continue;
        if (code[k + 1] == 0x5e && !memcmp(code + k + 3, pass_ebx, sizeof(pass_ebx))) first = code[k + 2];
        if (code[k + 1] == 0x86 && first && !memcmp(code + k + 6, pass_eax, sizeof(pass_eax)))
            return gr32(create + k + 2) - first;
    }
    return 0;
}

static void apply(struct gimage *image)
{
    static unsigned count;
    if (!image->symtab || !image->dysymtab || count == 2 || event_size(image) != OLD_EVENT) return;
    uint32_t lock_for_write = loader_lookup_global("__ZN13CThreadRWLock12LockForWriteEv");
    if (!lock_for_write || gr32(lock_for_write + 0x27) != CAN_WRITE + NEW_EVENT) return;
    tier0.event_create = loader_lookup_global("__ZN12CThreadEventC1Eb");
    tier0.event_set = loader_lookup_global("__ZN12CThreadEvent3SetEv");
    tier0.event_reset = loader_lookup_global("__ZN12CThreadEvent5ResetEv");
    tier0.event_wait = loader_lookup_global("__ZN17CThreadSyncObject4WaitEj");
    tier0.event_destroy = loader_lookup_global("__ZN17CThreadSyncObjectD2Ev");
    tier0.mutex_lock = bridge_lookup("_pthread_mutex_lock");
    tier0.mutex_unlock = bridge_lookup("_pthread_mutex_unlock");
    if (!tier0.event_create || !tier0.event_set || !tier0.event_reset || !tier0.event_wait || !tier0.event_destroy ||
        !tier0.mutex_lock || !tier0.mutex_unlock) return;
    struct twins *t = &threads[count++];
    redirect_imports(image, prepare_thread(image, t, loader_image_at(lock_for_write)) ? t : NULL);
    if (t->code) {
        gmem_protect(t->code, 0x1000, GPROT_R | GPROT_X);
        cpu_flush_code(t->code, 0x1000);
    }
    s32_debug("game fix: events of the new size for the older %s", image->path);
}

const struct game_fix fix_source_events_server = {"Source games with older libraries", "server.dylib", apply};
const struct game_fix fix_source_events_client = {"Source games with older libraries", "client.dylib", apply};
