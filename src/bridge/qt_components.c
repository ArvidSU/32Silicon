#include "qt_internal.h"
#include "carbon_files.h"
#include "icon_internal.h"
#include "../loader/loader.h"
#include "../log.h"

#include <CoreFoundation/CoreFoundation.h>
#include <limits.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/stat.h>

enum {
    COMPONENT_MAGIC = 0x7174636d,
    INSTANCE_MAGIC = 0x71746369,
    cmpWantsRegisterMessage = (int32_t)(1u << 31),
    componentWantsUnregister = 1 << 1,
    registerComponentNoDuplicates = 2,
    registerComponentAfterExisting = 4,
    platformIA32NativeEntryPoint = 6,
};

struct qt_component {
    uint32_t magic;
    uint32_t handle;
    uint32_t desc[5];
    uint8_t name[256];
    uint8_t info[256];
    uint32_t icon;
    int16_t icon_family;
    uint32_t routine;
    qt_component_fn fn;
    uint32_t refcon;
    int instances;
    int captured;
    int registered;
    int builtin;
    int wants_register;
    int wants_unregister;
    int16_t res_file;
    struct qt_component *next;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct qt_component *components;
static int32_t list_seed = 1;
static int searched;
static uint32_t zero_description;

static _Thread_local int32_t last_error, sticky_error;

static uint32_t error_proc, error_refcon;
static _Thread_local int in_error_proc;

void qt_set_error_proc(uint32_t proc, uint32_t refcon)
{
    error_proc = proc;
    error_refcon = refcon;
}

void qt_set_error(int32_t error)
{
    last_error = error;
    if (error && !sticky_error) sticky_error = error;
    uint32_t proc = error_proc;
    if (error && proc && !in_error_proc && gthread_current()) {
        in_error_proc = 1;
        uint32_t args[2] = {(uint32_t)(int32_t)(int16_t)error, error_refcon};
        cpu_call(proc, args, 2);
        in_error_proc = 0;
        last_error = error;
    }
}

int32_t qt_last_error(void) { return last_error; }

int qt_component_is_guest(uint32_t handle)
{
    struct qt_component *k = handle ? handle_host(handle) : NULL;
    if (!k || k->magic != COMPONENT_MAGIC) {
        struct qt_instance *i = qt_instance_of(handle);
        k = i ? i->component : NULL;
    }
    return k && k->routine && !k->fn;
}

static struct qt_component *component_record(uint32_t handle)
{
    struct qt_component *k = handle ? handle_host(handle) : NULL;
    return k && k->magic == COMPONENT_MAGIC ? k : NULL;
}

struct qt_instance *qt_instance_of(uint32_t handle)
{
    struct qt_instance *i = handle ? handle_host(handle) : NULL;
    return i && i->magic == INSTANCE_MAGIC ? i : NULL;
}

int qt_instance_is(uint32_t handle, qt_component_fn fn)
{
    struct qt_instance *i = qt_instance_of(handle);
    return i && i->component && i->component->fn == fn;
}

void qt_instance_description(const struct qt_instance *i, uint32_t desc[5])
{
    memcpy(desc, i->component->desc, 20);
}

static struct qt_component *component_of(uint32_t handle)
{
    struct qt_component *k = component_record(handle);
    if (k) return k;
    struct qt_instance *i = qt_instance_of(handle);
    return i ? i->component : NULL;
}

static int matches(const struct qt_component *k, const uint32_t looking[5])
{
    if (!k->registered || k->captured) return 0;
    if (looking[0] && looking[0] != k->desc[0]) return 0;
    if (looking[1] && looking[1] != k->desc[1]) return 0;
    if (looking[2] && looking[2] != k->desc[2]) return 0;
    return (k->desc[3] & looking[4]) == (looking[3] & looking[4]);
}

static int audio_type(uint32_t type)
{
    return !type || type == QT_FOURCC('a', 'u', 'n', 't') || (type >> 16) == 0x6175 || type == QT_FOURCC('a', 'd', 'e', 'c')
        || type == QT_FOURCC('a', 'e', 'n', 'c') || type == QT_FOURCC('a', 'c', 'd', 'c');
}

static void pascal_copy(uint8_t out[256], uint32_t handle)
{
    out[0] = 0;
    const uint8_t *p = qt_handle_data(handle);
    uint32_t size = s32_handle_size(handle);
    if (!p || !size) return;
    uint32_t length = p[0] < size ? p[0] : size - 1;
    out[0] = (uint8_t)length;
    memcpy(out + 1, p + 1, length);
}

static void pascal_from_c(uint8_t out[256], const char *text)
{
    size_t length = text ? strlen(text) : 0;
    if (length > 255) length = 255;
    out[0] = (uint8_t)length;
    if (length) memcpy(out + 1, text, length);
}

static void insert_component(struct qt_component *k, int after_existing)
{
    pthread_mutex_lock(&lock);
    struct qt_component **at = &components;
    if (k->builtin || after_existing) {
        while (*at && (k->builtin || !(*at)->builtin)) at = &(*at)->next;
    }
    k->next = *at;
    *at = k;
    ++list_seed;
    pthread_mutex_unlock(&lock);
}

static struct qt_component *new_component(const uint32_t desc[5])
{
    struct qt_component *k = calloc(1, sizeof(*k));
    k->magic = COMPONENT_MAGIC;
    memcpy(k->desc, desc, sizeof(k->desc));
    k->registered = 1;
    k->res_file = -1;
    k->handle = handle_for_opaque(k);
    return k;
}

static uint64_t call_routine(uint32_t routine, int16_t selector, const uint32_t *args, unsigned words, uint32_t storage,
                             uint32_t instance)
{
    uint32_t block = gcalloc(1, 8 + 4 * words);
    gw8(block + 1, (uint8_t)(selector == kComponentCanDoSelect ? 2 : 4 * words));
    gw16(block + 2, (uint16_t)selector);
    for (unsigned k = 0; k < words; ++k) gw32(block + 4 + 4 * k, args[words - 1 - k]);
    gw32(block + 4 + 4 * words, instance);
    uint32_t call[2] = {block, storage};
    uint64_t result = cpu_call(routine, call, 2);
    gfree(block);
    return result;
}

static int32_t dispatch(struct qt_instance *i, int16_t selector, const uint32_t *args, unsigned words)
{
    struct qt_component *k = i->component;
    if (selector == kComponentTargetSelect && words) i->target = args[0];
    if (k->fn) return k->fn(i, selector, args, words);
    return (int32_t)call_routine(k->routine, selector, args, words, i->storage, i->handle);
}

static void init_builtins(void);
static int builtins_state;
static pthread_mutex_t builtins_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

static void ensure_builtins(void)
{
    if (__atomic_load_n(&builtins_state, __ATOMIC_ACQUIRE) == 2) return;
    pthread_mutex_lock(&builtins_lock);
    if (!builtins_state) {
        builtins_state = 1;
        init_builtins();
        __atomic_store_n(&builtins_state, 2, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&builtins_lock);
}

void qt_ensure_builtins(void) { ensure_builtins(); }

uint32_t qt_register_builtin(uint32_t type, uint32_t subtype, uint32_t manufacturer, uint32_t flags, const char *name,
                             const char *info, qt_component_fn fn)
{
    uint32_t desc[5] = {type, subtype, manufacturer, flags, 0};
    struct qt_component *k = new_component(desc);
    k->fn = fn;
    k->builtin = 1;
    pascal_from_c(k->name, name);
    pascal_from_c(k->info, info);
    insert_component(k, 1);
    return k->handle;
}

static uint32_t find_next(uint32_t previous, const uint32_t looking[5], uint32_t looking_address)
{
    ensure_builtins();
    struct qt_component *start = components;
    int ours = 1;
    if (previous) {
        struct qt_component *p = component_of(previous);
        if (p) {
            start = p->next;
        } else if (s32_au_kind(previous)) {
            ours = 0;
        } else {
            return 0;
        }
    }
    if (ours) {
        pthread_mutex_lock(&lock);
        for (struct qt_component *k = start; k; k = k->next) {
            if (matches(k, looking)) {
                pthread_mutex_unlock(&lock);
                return k->handle;
            }
        }
        pthread_mutex_unlock(&lock);
        previous = 0;
    }
    if (!audio_type(looking[0])) return 0;
    if (!looking_address) {
        if (!zero_description) zero_description = bridge_data_alloc(20);
        looking_address = zero_description;
    }
    return s32_au_find_next(previous, looking_address);
}

uint32_t qt_find_component(uint32_t previous, uint32_t type, uint32_t subtype, uint32_t manufacturer)
{
    uint32_t looking[5] = {type, subtype, manufacturer, 0, 0};
    if (!audio_type(type)) return find_next(previous, looking, 0);
    uint32_t address = gcalloc(1, 20);
    memcpy(g2h(address), looking, 20);
    uint32_t found = find_next(previous, looking, address);
    gfree(address);
    return found;
}

static void destroy_instance(struct qt_instance *i)
{
    pthread_mutex_lock(&lock);
    if (i->component->instances > 0) --i->component->instances;
    pthread_mutex_unlock(&lock);
    handle_drop(i->handle);
    i->magic = 0;
    free(i);
}

int32_t qt_open_component(uint32_t component, uint32_t *out)
{
    *out = 0;
    ensure_builtins();
    struct qt_component *k = component_of(component);
    if (!k) {
        int kind = s32_au_kind(component);
        if (kind == 2) component = s32_au_instance_component(component);
        if (kind) return s32_au_open(component, out);
        return invalidComponentID;
    }
    if (!k->registered) return invalidComponentID;
    struct qt_instance *i = calloc(1, sizeof(*i));
    i->magic = INSTANCE_MAGIC;
    i->component = k;
    i->handle = handle_for_opaque(i);
    pthread_mutex_lock(&lock);
    ++k->instances;
    pthread_mutex_unlock(&lock);
    uint32_t self = i->handle;
    int32_t result = dispatch(i, kComponentOpenSelect, &self, 1);
    if (result) {
        dispatch(i, kComponentCloseSelect, &self, 1);
        destroy_instance(i);
        return result;
    }
    *out = self;
    return noErr;
}

int32_t qt_close_component(uint32_t instance)
{
    struct qt_instance *i = qt_instance_of(instance);
    if (!i) return s32_au_kind(instance) == 2 ? s32_au_close(instance) : instance ? badComponentInstance : invalidComponentID;
    uint32_t self = instance;
    int32_t result = dispatch(i, kComponentCloseSelect, &self, 1);
    destroy_instance(i);
    return result;
}

int qt_component_description(uint32_t component, uint32_t desc[5])
{
    struct qt_component *k = component_of(component);
    if (k) memcpy(desc, k->desc, 20);
    return k != NULL;
}

static void send_register(struct qt_component *k)
{
    uint32_t instance;
    k->wants_register = 0;
    if (qt_open_component(k->handle, &instance)) return;
    int32_t refused = dispatch(qt_instance_of(instance), kComponentRegisterSelect, NULL, 0);
    qt_close_component(instance);
    if (refused && !k->instances) k->registered = 0;
}

static void announce_components(void)
{
    if (searched || !gthread_current()) return;
    searched = 1;
    for (struct qt_component *k = components; k; k = k->next)
        if (k->wants_register && k->registered) send_register(k);
}

uint32_t qt_open_default(uint32_t type, uint32_t subtype)
{
    uint32_t component = qt_find_component(0, type, subtype, 0), instance = 0;
    if (component) qt_open_component(component, &instance);
    return instance;
}

int32_t qt_component_call(uint32_t instance, int16_t selector, const uint32_t *args, unsigned words)
{
    struct qt_instance *i = qt_instance_of(instance);
    if (!i) return s32_au_kind(instance) == 2 ? badComponentSelector : badComponentInstance;
    return dispatch(i, selector, args, words);
}

struct function_upp {
    uint32_t proc;
    uint32_t info;
};

static struct function_upp *upps;
static unsigned upp_count, upp_capacity;

static uint32_t upp_info(uint32_t proc, int *known)
{
    pthread_mutex_lock(&lock);
    for (unsigned k = 0; k < upp_count; ++k) {
        if (upps[k].proc == proc) {
            uint32_t info = upps[k].info;
            pthread_mutex_unlock(&lock);
            if (known) *known = 1;
            return info;
        }
    }
    pthread_mutex_unlock(&lock);
    if (known) *known = 0;
    return 0;
}

int qt_upp_known(uint32_t upp)
{
    int known = 0;
    upp_info(upp, &known);
    return known;
}

static unsigned procinfo_params(uint32_t info)
{
    unsigned n = 0;
    for (uint32_t p = info >> 6; p & 3; p >>= 2) ++n;
    return n;
}

static int32_t call_function(uint32_t storage, int with_storage, uint32_t params, uint32_t proc, uint32_t info)
{
    unsigned slots = (gr8(params + 1) + 3u) / 4;
    unsigned n = slots;
    if (info) {
        n = procinfo_params(info);
        if (with_storage && n) --n;
    }
    uint32_t args[64];
    unsigned count = 0;
    if (with_storage) args[count++] = storage;
    for (unsigned k = 0; k < n && count < 64; ++k) args[count++] = gr32(params + 4 + 4 * (n - 1 - k));
    return (int32_t)cpu_call(proc, args, count);
}

BRIDGE(b_NewComponentFunctionUPP)
{
    uint32_t proc = A(c, 0), info = A(c, 1);
    pthread_mutex_lock(&lock);
    unsigned k = 0;
    while (k < upp_count && upps[k].proc != proc) ++k;
    if (k == upp_count) {
        if (upp_count == upp_capacity) {
            upp_capacity = upp_capacity ? upp_capacity * 2 : 64;
            upps = realloc(upps, upp_capacity * sizeof(*upps));
        }
        ++upp_count;
    }
    upps[k].proc = proc;
    upps[k].info = info;
    pthread_mutex_unlock(&lock);
    R32(c, proc);
}

BRIDGE(b_Identity) { R32(c, A(c, 0)); }
BRIDGE(b_Nothing) { (void)c; }

BRIDGE(b_CallComponentFunction)
{
    R32(c, (uint32_t)call_function(0, 0, A(c, 0), A(c, 1), upp_info(A(c, 1), NULL)));
}

BRIDGE(b_CallComponentFunctionWithStorage)
{
    R32(c, (uint32_t)call_function(A(c, 0), 1, A(c, 1), A(c, 2), upp_info(A(c, 2), NULL)));
}

BRIDGE(b_CallComponentFunctionWithStorageProcInfo)
{
    R32(c, (uint32_t)call_function(A(c, 0), 1, A(c, 1), A(c, 2), A(c, 3)));
}

static int32_t delegate(uint32_t params, uint32_t target)
{
    struct qt_instance *i = qt_instance_of(target);
    if (!i) return badComponentInstance;
    if (!i->component->fn) {
        uint32_t call[2] = {params, i->storage};
        return (int32_t)cpu_call(i->component->routine, call, 2);
    }
    unsigned words = (gr8(params + 1) + 3u) / 4;
    uint32_t args[64];
    for (unsigned k = 0; k < words && k < 64; ++k) args[k] = gr32(params + 4 + 4 * (words - 1 - k));
    return i->component->fn(i, (int16_t)gr16(params + 2), args, words < 64 ? words : 64);
}

BRIDGE(b_DelegateComponentCall) { R32(c, (uint32_t)delegate(A(c, 0), A(c, 1))); }

BRIDGE(b_CallComponentDispatch)
{
    uint32_t params = A(c, 0);
    R32(c, (uint32_t)delegate(params, gr32(params + 4 + ((gr8(params + 1) + 3u) & ~3u))));
}

BRIDGE(b_RegisterComponent)
{
    ensure_builtins();
    uint32_t desc[5] = {0};
    if (A(c, 0)) memcpy(desc, AP(c, 0), sizeof(desc));
    desc[4] = 0;
    int16_t global = (int16_t)A(c, 2);
    if (global & registerComponentNoDuplicates) {
        uint32_t looking[5] = {desc[0], desc[1], desc[2], 0, 0};
        if (find_next(0, looking, 0)) {
            R32(c, 0);
            return;
        }
    }
    struct qt_component *k = new_component(desc);
    k->routine = A(c, 1);
    pascal_copy(k->name, A(c, 3));
    pascal_copy(k->info, A(c, 4));
    k->icon = A(c, 5);
    insert_component(k, global & registerComponentAfterExisting);
    k->wants_register = !searched && (desc[3] & (uint32_t)cmpWantsRegisterMessage);
    R32(c, k->handle);
}

static uint32_t resource_handle(uint32_t type, int16_t id)
{
    uint32_t get = bridge_lookup("_GetResource");
    if (!get) return 0;
    uint32_t args[2] = {type, (uint32_t)(int32_t)id};
    return (uint32_t)cpu_call(get, args, 2);
}

static uint32_t guest_call_string(const char *function, uint32_t first, const char *text)
{
    uint32_t fn = bridge_lookup(function);
    if (!fn) return 0;
    uint32_t string = gstrdup(text);
    uint32_t args[2] = {first, string};
    uint32_t result = first ? (uint32_t)cpu_call(fn, args, 2) : (uint32_t)cpu_call(fn, args + 1, 1);
    gfree(string);
    return result;
}

static uint32_t entry_point(uint32_t image, const char *entry)
{
    uint32_t routine = image ? guest_call_string("_dlsym", image, entry) : 0;
    if (!routine) {
        char symbol[256];
        snprintf(symbol, sizeof(symbol), "_%s", entry);
        routine = loader_lookup_global(symbol);
    }
    return routine;
}

static int wanted_component(const uint32_t desc[5], const uint32_t *wanted, uint32_t count)
{
    if (!wanted || !count) return 1;
    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t *w = wanted + 5 * k;
        if (w[0] && w[0] != desc[0]) continue;
        if (w[1] && w[1] != desc[1]) continue;
        if (w[2] && w[2] != desc[2]) continue;
        if ((desc[3] & w[4]) == (w[3] & w[4])) return 1;
    }
    return 0;
}

static uint32_t register_thng(const uint8_t *r, uint32_t size, int16_t global, int16_t res_file, uint32_t image,
                              const uint32_t *wanted, uint32_t wanted_count)
{
    if (size < 44) return 0;
    uint32_t desc[5];
    for (int k = 0; k < 5; ++k) desc[k] = qt_be32(r + 4 * k);
    desc[4] = 0;
    uint32_t routine = 0;
    if (size >= 58) {
        uint32_t count = qt_be32(r + 54);
        for (uint32_t k = 0; k < count && 58 + 12 * (k + 1) <= size; ++k) {
            const uint8_t *p = r + 58 + 12 * k;
            if ((int16_t)qt_be16(p + 10) != platformIA32NativeEntryPoint) continue;
            uint32_t code = resource_handle(qt_be32(p + 4), (int16_t)qt_be16(p + 8));
            const char *entry = qt_handle_data(code);
            if (!entry) continue;
            char name[256];
            snprintf(name, sizeof(name), "%.*s", (int)strnlen(entry, s32_handle_size(code)), entry);
            routine = entry_point(image, name);
            desc[3] = qt_be32(p);
            if (routine) break;
        }
    }
    if (!routine || !wanted_component(desc, wanted, wanted_count)) return 0;
    struct qt_component *k = new_component(desc);
    k->routine = routine;
    k->res_file = res_file;
    uint32_t name = resource_handle(qt_be32(r + 26), (int16_t)qt_be16(r + 30));
    uint32_t info = resource_handle(qt_be32(r + 32), (int16_t)qt_be16(r + 36));
    pascal_copy(k->name, name);
    pascal_copy(k->info, info);
    if (size >= 54) k->icon_family = (int16_t)qt_be16(r + 52);
    insert_component(k, global & registerComponentAfterExisting);
    if (size >= 52) k->wants_unregister = (qt_be32(r + 48) & componentWantsUnregister) != 0;
    if (desc[3] & (uint32_t)cmpWantsRegisterMessage) send_register(k);
    return k->registered ? k->handle : 0;
}

BRIDGE(b_RegisterComponentResource)
{
    ensure_builtins();
    R32(c, register_thng(qt_handle_data(A(c, 0)), s32_handle_size(A(c, 0)), (int16_t)A(c, 1), -1, 0, NULL, 0));
}

static int32_t register_resource_file(int16_t refnum, int16_t global, uint32_t image, const uint32_t *wanted,
                                      uint32_t wanted_count)
{
    uint32_t use = bridge_lookup("_UseResFile"), current = bridge_lookup("_CurResFile");
    uint32_t count1 = bridge_lookup("_Count1Resources"), get1 = bridge_lookup("_Get1IndResource");
    if (!use || !current || !count1 || !get1) return resFNotFound;
    int16_t saved = (int16_t)cpu_call(current, NULL, 0);
    uint32_t arg = (uint32_t)(int32_t)refnum;
    cpu_call(use, &arg, 1);
    uint32_t type = QT_FOURCC('t', 'h', 'n', 'g');
    int16_t n = (int16_t)cpu_call(count1, &type, 1);
    int32_t registered = 0;
    for (int16_t k = 1; k <= n; ++k) {
        uint32_t args[2] = {type, (uint32_t)k};
        uint32_t h = (uint32_t)cpu_call(get1, args, 2);
        if (h && register_thng(qt_handle_data(h), s32_handle_size(h), global, refnum, image, wanted, wanted_count))
            ++registered;
    }
    arg = (uint32_t)(int32_t)saved;
    cpu_call(use, &arg, 1);
    return registered;
}

BRIDGE(b_RegisterComponentResourceFile)
{
    ensure_builtins();
    R32(c, (uint32_t)register_resource_file((int16_t)A(c, 0), (int16_t)A(c, 1), 0, NULL, 0));
}

static int bundle_parts(const char *path, char *executable, size_t executable_size, char *resources,
                        size_t resources_size)
{
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), true);
    CFBundleRef bundle = url ? CFBundleCreate(NULL, url) : NULL;
    CFURLRef exe = bundle ? CFBundleCopyExecutableURL(bundle) : NULL;
    int ok = exe && CFURLGetFileSystemRepresentation(exe, true, (UInt8 *)executable, (CFIndex)executable_size);
    if (exe) CFRelease(exe);
    if (bundle) CFRelease(bundle);
    if (url) CFRelease(url);
    char name[PATH_MAX];
    if (!ok) {
        strlcpy(name, s32_base_name(path), sizeof(name));
        char *dot = strrchr(name, '.');
        if (dot) *dot = '\0';
        snprintf(executable, executable_size, "%s/Contents/MacOS/%s", path, name);
    }
    strlcpy(name, s32_base_name(executable), sizeof(name));
    snprintf(resources, resources_size, "%s/Contents/Resources/%s.rsrc", path, name);
    return access(executable, R_OK) == 0;
}

static int16_t open_resource_file(const char *path, int data_fork)
{
    uint32_t ref = gcalloc(1, 80);
    s32_fsref_store(ref, path);
    int16_t refnum = -1;
    if (!data_fork) {
        uint32_t open = bridge_lookup("_FSOpenResFile");
        uint32_t args[2] = {ref, 1};
        if (open) refnum = (int16_t)cpu_call(open, args, 2);
    }
    if (refnum < 0) {
        uint32_t open = bridge_lookup("_FSOpenResourceFile"), out = gcalloc(1, 4);
        uint32_t args[5] = {ref, 0, 0, 1, out};
        if (open && !(int16_t)cpu_call(open, args, 5)) refnum = (int16_t)gr16(out);
        gfree(out);
    }
    gfree(ref);
    return refnum;
}

static int32_t register_file(const char *path, int16_t global, uint32_t wanted_address, uint32_t wanted_count)
{
    ensure_builtins();
    struct stat st;
    if (!path || stat(path, &st)) return fnfErr;
    uint32_t image = 0;
    int16_t refnum;
    if (S_ISDIR(st.st_mode)) {
        char executable[PATH_MAX], resources[PATH_MAX];
        if (bundle_parts(path, executable, sizeof(executable), resources, sizeof(resources)))
            image = guest_call_string("_dlopen", 0, executable);
        refnum = open_resource_file(resources, 1);
    } else {
        refnum = open_resource_file(path, 0);
    }
    if (refnum < 0) return S_ISDIR(st.st_mode) ? noErr : resFNotFound;
    uint32_t *wanted = NULL;
    if (wanted_address && wanted_count) {
        wanted = malloc(20 * (size_t)wanted_count);
        memcpy(wanted, g2h(wanted_address), 20 * (size_t)wanted_count);
    }
    int32_t registered = register_resource_file(refnum, global, image, wanted, wanted ? wanted_count : 0);
    free(wanted);
    return registered < 0 ? registered : noErr;
}

BRIDGE(b_RegisterComponentFileRef)
{
    R32(c, (uint32_t)register_file(A(c, 0) ? s32_fsref_path(A(c, 0)) : NULL, (int16_t)A(c, 1), 0, 0));
}

BRIDGE(b_RegisterComponentFileRefEntries)
{
    R32(c, (uint32_t)register_file(A(c, 0) ? s32_fsref_path(A(c, 0)) : NULL, (int16_t)A(c, 1), A(c, 2), A(c, 3)));
}

static int32_t register_spec(uint32_t spec, int16_t global, uint32_t wanted, uint32_t count)
{
    char path[PATH_MAX];
    int16_t err = s32_spec_path(spec, path, sizeof(path));
    if (err) return err == paramErr ? paramErr : fnfErr;
    return register_file(path, global, wanted, count);
}

BRIDGE(b_RegisterComponentFile) { R32(c, (uint32_t)register_spec(A(c, 0), (int16_t)A(c, 1), 0, 0)); }

BRIDGE(b_RegisterComponentFileEntries)
{
    R32(c, (uint32_t)register_spec(A(c, 0), (int16_t)A(c, 1), A(c, 2), A(c, 3)));
}

BRIDGE(b_ComponentSetTarget)
{
    uint32_t target = A(c, 1);
    R32(c, (uint32_t)qt_component_call(A(c, 0), kComponentTargetSelect, &target, 1));
}

int qt_component_icon_family(uint32_t component, int16_t *family, int16_t *res_file)
{
    struct qt_component *k = component_of(component);
    if (!k && !s32_au_kind(component)) return 0;
    *family = k && !k->fn ? k->icon_family : 0;
    *res_file = k ? k->res_file : -1;
    return 1;
}

BRIDGE(b_GetComponentIconSuite)
{
    int16_t family, res_file;
    if (!qt_component_icon_family(A(c, 0), &family, &res_file)) {
        R32(c, (uint32_t)invalidComponentID);
        return;
    }
    if (A(c, 1)) gw32(A(c, 1), family ? icon_suite_in_file(res_file, family) : 0);
    R32(c, noErr);
}

BRIDGE(b_UnregisterComponent)
{
    struct qt_component *k = component_record(A(c, 0));
    if (!k || !k->registered) {
        R32(c, (uint32_t)invalidComponentID);
        return;
    }
    if (k->instances) {
        R32(c, (uint32_t)validInstancesExist);
        return;
    }
    if (k->wants_unregister)
        call_routine(k->routine, kComponentUnregisterSelect, NULL, 0, 0, 0);
    pthread_mutex_lock(&lock);
    k->registered = 0;
    ++list_seed;
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_FindNextComponent)
{
    announce_components();
    uint32_t looking[5] = {0};
    if (A(c, 1)) memcpy(looking, AP(c, 1), sizeof(looking));
    R32(c, find_next(A(c, 0), looking, A(c, 1)));
}

BRIDGE(b_CountComponents)
{
    ensure_builtins();
    announce_components();
    uint32_t looking[5] = {0};
    if (A(c, 0)) memcpy(looking, AP(c, 0), sizeof(looking));
    uint32_t count = 0;
    pthread_mutex_lock(&lock);
    for (struct qt_component *k = components; k; k = k->next) count += (uint32_t)matches(k, looking);
    pthread_mutex_unlock(&lock);
    if (audio_type(looking[0])) {
        if (!zero_description) zero_description = bridge_data_alloc(20);
        count += s32_au_count(A(c, 0) ? A(c, 0) : zero_description);
    }
    R32(c, count);
}

static void pascal_to_handle(uint32_t handle, const uint8_t *p)
{
    if (handle) qt_handle_set(handle, p, (uint32_t)p[0] + 1);
}

BRIDGE(b_GetComponentInfo)
{
    struct qt_component *k = component_of(A(c, 0));
    if (!k) {
        R32(c, (uint32_t)(s32_au_kind(A(c, 0)) ? s32_au_info(A(c, 0), A(c, 1), A(c, 2), A(c, 3))
                                               : invalidComponentID));
        return;
    }
    if (A(c, 1)) memcpy(AP(c, 1), k->desc, 20);
    pascal_to_handle(A(c, 2), k->name);
    pascal_to_handle(A(c, 3), k->info);
    if (A(c, 4) && k->icon && qt_handle_data(k->icon)) {
        uint32_t size = s32_handle_size(k->icon);
        uint8_t *copy = malloc(size ? size : 1);
        memcpy(copy, qt_handle_data(k->icon), size);
        qt_handle_set(A(c, 4), copy, size);
        free(copy);
    }
    R32(c, noErr);
}

BRIDGE(b_OpenAComponent)
{
    uint32_t instance = 0;
    int32_t err = qt_open_component(A(c, 0), &instance);
    if (A(c, 1)) gw32(A(c, 1), instance);
    R32(c, (uint32_t)err);
}

BRIDGE(b_OpenComponent)
{
    uint32_t instance = 0;
    qt_open_component(A(c, 0), &instance);
    R32(c, instance);
}

BRIDGE(b_OpenDefaultComponent)
{
    announce_components();
    R32(c, qt_open_default(A(c, 0), A(c, 1)));
}

BRIDGE(b_OpenADefaultComponent)
{
    announce_components();
    uint32_t component = qt_find_component(0, A(c, 0), A(c, 1), 0), instance = 0;
    int32_t err = component ? qt_open_component(component, &instance) : invalidComponentID;
    if (A(c, 2)) gw32(A(c, 2), instance);
    R32(c, (uint32_t)err);
}

BRIDGE(b_CloseComponent) { R32(c, (uint32_t)qt_close_component(A(c, 0))); }

BRIDGE(b_GetComponentVersion)
{
    if (!qt_instance_of(A(c, 0)) && s32_au_kind(A(c, 0))) {
        R32(c, s32_au_version(A(c, 0)));
        return;
    }
    R32(c, (uint32_t)qt_component_call(A(c, 0), kComponentVersionSelect, NULL, 0));
}

BRIDGE(b_ComponentFunctionImplemented)
{
    if (!qt_instance_of(A(c, 0))) {
        R32(c, 0);
        return;
    }
    uint32_t selector = (uint32_t)(int32_t)(int16_t)A(c, 1);
    R32(c, (uint32_t)qt_component_call(A(c, 0), kComponentCanDoSelect, &selector, 1));
}

BRIDGE(b_GetComponentInstanceStorage)
{
    struct qt_instance *i = qt_instance_of(A(c, 0));
    R32(c, i ? i->storage : 0);
}

BRIDGE(b_SetComponentInstanceStorage)
{
    struct qt_instance *i = qt_instance_of(A(c, 0));
    if (i) i->storage = A(c, 1);
}

BRIDGE(b_GetComponentInstanceError)
{
    struct qt_instance *i = qt_instance_of(A(c, 0));
    R32(c, (uint32_t)(i ? i->error : badComponentInstance));
    if (i) i->error = noErr;
}

BRIDGE(b_SetComponentInstanceError)
{
    struct qt_instance *i = qt_instance_of(A(c, 0));
    if (i) i->error = (int32_t)(int16_t)A(c, 1);
}

BRIDGE(b_GetComponentRefcon)
{
    struct qt_component *k = component_of(A(c, 0));
    R32(c, k ? k->refcon : 0);
}

BRIDGE(b_SetComponentRefcon)
{
    struct qt_component *k = component_of(A(c, 0));
    if (k) k->refcon = A(c, 1);
}

BRIDGE(b_CountComponentInstances)
{
    struct qt_component *k = component_of(A(c, 0));
    R32(c, (uint32_t)(k ? k->instances : 0));
}

BRIDGE(b_SetDefaultComponent)
{
    struct qt_component *k = component_record(A(c, 0));
    if (!k) {
        R32(c, (uint32_t)invalidComponentID);
        return;
    }
    pthread_mutex_lock(&lock);
    for (struct qt_component **p = &components; *p; p = &(*p)->next) {
        if (*p == k) {
            *p = k->next;
            break;
        }
    }
    k->next = components;
    components = k;
    ++list_seed;
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_CaptureComponent)
{
    struct qt_component *k = component_record(A(c, 0));
    if (!k || k->captured) {
        R32(c, 0);
        return;
    }
    k->captured = 1;
    R32(c, k->handle);
}

BRIDGE(b_UncaptureComponent)
{
    struct qt_component *k = component_record(A(c, 0));
    if (!k || !k->captured) {
        R32(c, (uint32_t)(k ? componentNotCaptured : invalidComponentID));
        return;
    }
    k->captured = 0;
    R32(c, noErr);
}

BRIDGE(b_ResolveComponentAlias) { R32(c, 0); }
BRIDGE(b_GetComponentListModSeed) { R32(c, (uint32_t)list_seed); }
BRIDGE(b_GetComponentTypeModSeed) { R32(c, (uint32_t)list_seed); }

static uint32_t thread_mode;
BRIDGE(b_CSSetComponentsThreadMode) { thread_mode = A(c, 0); }
BRIDGE(b_CSGetComponentsThreadMode) { R32(c, thread_mode); }

BRIDGE(b_OpenComponentResFile)
{
    struct qt_component *k = component_of(A(c, 0));
    R32(c, (uint32_t)(int32_t)(k ? k->res_file : -1));
}

BRIDGE(b_OpenAComponentResFile)
{
    struct qt_component *k = component_of(A(c, 0));
    int16_t refnum = k ? k->res_file : -1;
    if (A(c, 1)) gw16(A(c, 1), (uint16_t)refnum);
    R32(c, (uint32_t)(!k ? invalidComponentID : refnum < 0 ? paramErr : noErr));
}

BRIDGE(b_CloseComponentResFile) { R32(c, noErr); }

BRIDGE(b_GetComponentPublicResource)
{
    if (A(c, 3)) gw32(A(c, 3), 0);
    R32(c, (uint32_t)-192);
}

struct typed_call {
    const char *name;
    int16_t selector;
    uint8_t words;
};

static const struct typed_call typed_calls[] = {
#define QT_CALL(name, selector, words, kind) {"_" #name, selector, words},
#define QT_UPP(name)
#define QT_UPP_DISPOSE(name)
#define QT_INVOKE(name, words)
#include "qt_selectors.h"
#undef QT_INVOKE
#undef QT_CALL
#undef QT_UPP
#undef QT_UPP_DISPOSE
};

enum { TYPED_COUNT = sizeof(typed_calls) / sizeof(typed_calls[0]) };

static const struct typed_call component_calls[] = {
    {"_CallComponentOpen", kComponentOpenSelect, 1},
    {"_CallComponentClose", kComponentCloseSelect, 1},
    {"_CallComponentCanDo", kComponentCanDoSelect, 1},
    {"_CallComponentVersion", kComponentVersionSelect, 0},
    {"_CallComponentRegister", kComponentRegisterSelect, 0},
    {"_CallComponentTarget", kComponentTargetSelect, 1},
    {"_CallComponentUnregister", kComponentUnregisterSelect, 0},
    {"_CallComponentGetMPWorkFunction", -8, 2},
    {"_CallComponentGetPublicResource", kComponentGetPublicResourceSelect, 3},
    {"_GetScriptLanguageSupport", 1, 1},
    {"_InitiateTextService", 2, 0},
    {"_TerminateTextService", 3, 0},
    {"_ActivateTextService", 4, 0},
    {"_DeactivateTextService", 5, 0},
    {"_TextServiceEventRef", 6, 1},
    {"_GetTextServiceMenu", 7, 1},
    {"_FixTextService", 9, 0},
    {"_HidePaletteWindows", 11, 0},
    {"_GetTextServiceProperty", 12, 2},
    {"_SetTextServiceProperty", 13, 2},
    {"_CopyTextServiceInputModeList", 15, 1},
    {"_InputModePaletteItemHit", 16, 2},
    {"_GetInputModePaletteMenu", 17, 2},
    {"_AudioUnitCarbonViewCreate", 0x301, 6},
    {"_AudioUnitCarbonViewSetEventListener", 0x302, 2},
};

static int16_t *typed_by_stub;

static int compare_typed(const void *key, const void *entry)
{
    return strcmp(key, ((const struct typed_call *)entry)->name);
}

static const struct typed_call *typed_entry(struct gcall *c)
{
    if (!typed_by_stub) {
        int16_t *table = calloc(STUB_CAPACITY, sizeof(*table));
        int16_t *expected = NULL;
        if (!__atomic_compare_exchange_n(&typed_by_stub, &expected, table, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            free(table);
    }
    int16_t index = __atomic_load_n(&typed_by_stub[c->id], __ATOMIC_RELAXED);
    if (index > 0) return &typed_calls[index - 1];
    if (index < 0) return &component_calls[-index - 1];
    const char *name = bridge_current_name(c);
    const struct typed_call *t = bsearch(name, typed_calls, TYPED_COUNT, sizeof(typed_calls[0]), compare_typed);
    if (t) {
        __atomic_store_n(&typed_by_stub[c->id], (int16_t)(t - typed_calls + 1), __ATOMIC_RELAXED);
        return t;
    }
    for (unsigned k = 0; k < sizeof(component_calls) / sizeof(component_calls[0]); ++k) {
        if (!strcmp(component_calls[k].name, name)) {
            __atomic_store_n(&typed_by_stub[c->id], (int16_t)-(int16_t)(k + 1), __ATOMIC_RELAXED);
            return &component_calls[k];
        }
    }
    return NULL;
}

BRIDGE(b_TypedCall)
{
    const struct typed_call *t = typed_entry(c);
    if (!t) {
        R32(c, (uint32_t)badComponentSelector);
        return;
    }
    if (t->selector == kComponentVersionSelect && !qt_instance_of(A(c, 0)) && s32_au_kind(A(c, 0))) {
        R32(c, s32_au_version(A(c, 0)));
        return;
    }
    uint32_t args[64];
    unsigned words = t->words < 64 ? t->words : 64;
    for (unsigned k = 0; k < words; ++k) args[k] = A(c, k + 1);
    if (t->selector == kComponentCanDoSelect && words) args[0] = (uint32_t)(int32_t)(int16_t)args[0];
    R32(c, (uint32_t)qt_component_call(A(c, 0), t->selector, args, words));
}

struct process_property {
    uint32_t cls;
    uint32_t id;
    uint32_t size;
    uint8_t *value;
    struct process_property *next;
};

static struct process_property *process_properties;

static struct process_property *find_property(uint32_t cls, uint32_t id)
{
    for (struct process_property *p = process_properties; p; p = p->next) {
        if (p->cls == cls && p->id == id) return p;
    }
    return NULL;
}

BRIDGE(b_QTSetProcessProperty)
{
    pthread_mutex_lock(&lock);
    struct process_property *p = find_property(A(c, 0), A(c, 1));
    if (!p) {
        p = calloc(1, sizeof(*p));
        p->cls = A(c, 0);
        p->id = A(c, 1);
        p->next = process_properties;
        process_properties = p;
    }
    free(p->value);
    p->size = A(c, 2);
    p->value = malloc(p->size ? p->size : 1);
    if (p->size && A(c, 3)) memcpy(p->value, AP(c, 3), p->size);
    pthread_mutex_unlock(&lock);
    qt_set_error(noErr);
    R32(c, noErr);
}

BRIDGE(b_QTGetProcessProperty)
{
    pthread_mutex_lock(&lock);
    struct process_property *p = find_property(A(c, 0), A(c, 1));
    int32_t err = kQTPropertyNotSupportedErr;
    if (p) {
        uint32_t size = A(c, 2) < p->size ? A(c, 2) : p->size;
        if (A(c, 3) && size) memcpy(AP(c, 3), p->value, size);
        if (A(c, 4)) gw32(A(c, 4), size);
        err = A(c, 2) < p->size ? kQTPropertyBadValueSizeErr : noErr;
    }
    pthread_mutex_unlock(&lock);
    qt_set_error(err);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTGetProcessPropertyInfo)
{
    pthread_mutex_lock(&lock);
    struct process_property *p = find_property(A(c, 0), A(c, 1));
    if (p) {
        if (A(c, 2)) gw32(A(c, 2), 0);
        if (A(c, 3)) gw32(A(c, 3), p->size);
        if (A(c, 4)) gw32(A(c, 4), 3);
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)(p ? noErr : kQTPropertyNotSupportedErr));
}

static int movies_entered;

static __thread int thread_entered;

BRIDGE(b_EnterMovies)
{
    ensure_builtins();
    announce_components();
    __atomic_fetch_add(&movies_entered, 1, __ATOMIC_RELAXED);
    ++thread_entered;
    qt_set_error(noErr);
    R32(c, noErr);
}

BRIDGE(b_ExitMovies)
{
    (void)c;
    __atomic_fetch_sub(&movies_entered, 1, __ATOMIC_RELAXED);
    qt_set_error(noErr);
}

BRIDGE(b_ExitMoviesOnThread)
{
    int32_t err = thread_entered > 0 ? noErr : movieToolboxUninitialized;
    if (!err) --thread_entered;
    qt_set_error(err);
    R32(c, (uint32_t)err);
}

BRIDGE(b_GetMoviesError)
{
    R32(c, (uint32_t)last_error);
    last_error = noErr;
}
BRIDGE(b_GetMoviesStickyError) { R32(c, (uint32_t)sticky_error); }
BRIDGE(b_ClearMoviesStickyError) { (void)c; sticky_error = noErr; }

static const struct bridge_def defs[] = {
    BFN("_NewComponentFunctionUPP", b_NewComponentFunctionUPP),
    BFN("_DisposeComponentFunctionUPP", b_Nothing),
    BFN("_NewComponentRoutineUPP", b_Identity),
    BFN("_DisposeComponentRoutineUPP", b_Nothing),
    BFN("_NewComponentMPWorkFunctionUPP", b_Identity),
    BFN("_DisposeComponentMPWorkFunctionUPP", b_Nothing),
    BFN("_NewGetMissingComponentResourceUPP", b_Identity),
    BFN("_DisposeGetMissingComponentResourceUPP", b_Nothing),
    BFN("_CallComponentFunction", b_CallComponentFunction),
    BFN("_CallComponentFunctionWithStorage", b_CallComponentFunctionWithStorage),
    BFN("_CallComponentFunctionWithStorageProcInfo", b_CallComponentFunctionWithStorageProcInfo),
    BFN("_DelegateComponentCall", b_DelegateComponentCall),
    BFN("_CallComponentDispatch", b_CallComponentDispatch),
    BFN("_RegisterComponent", b_RegisterComponent),
    BFN("_RegisterComponentResource", b_RegisterComponentResource),
    BFN("_RegisterComponentResourceFile", b_RegisterComponentResourceFile),
    BFN("_RegisterComponentFileRef", b_RegisterComponentFileRef),
    BFN("_RegisterComponentFileRefEntries", b_RegisterComponentFileRefEntries),
    BFN("_RegisterComponentFile", b_RegisterComponentFile),
    BFN("_RegisterComponentFileEntries", b_RegisterComponentFileEntries),
    BFN("_ComponentSetTarget", b_ComponentSetTarget),
    BFN("_GetComponentIconSuite", b_GetComponentIconSuite),
    BFN("_UnregisterComponent", b_UnregisterComponent),
    BFN("_FindNextComponent", b_FindNextComponent),
    BFN("_CountComponents", b_CountComponents),
    BFN("_GetComponentInfo", b_GetComponentInfo),
    BFN("_OpenAComponent", b_OpenAComponent),
    BFN("_OpenComponent", b_OpenComponent),
    BFN("_OpenDefaultComponent", b_OpenDefaultComponent),
    BFN("_OpenADefaultComponent", b_OpenADefaultComponent),
    BFN("_CloseComponent", b_CloseComponent),
    BFN("_GetComponentVersion", b_GetComponentVersion),
    BFN("_ComponentFunctionImplemented", b_ComponentFunctionImplemented),
    BFN("_GetComponentInstanceStorage", b_GetComponentInstanceStorage),
    BFN("_SetComponentInstanceStorage", b_SetComponentInstanceStorage),
    BFN("_GetComponentInstanceError", b_GetComponentInstanceError),
    BFN("_SetComponentInstanceError", b_SetComponentInstanceError),
    BFN("_GetComponentRefcon", b_GetComponentRefcon),
    BFN("_SetComponentRefcon", b_SetComponentRefcon),
    BFN("_CountComponentInstances", b_CountComponentInstances),
    BFN("_SetDefaultComponent", b_SetDefaultComponent),
    BFN("_CaptureComponent", b_CaptureComponent),
    BFN("_UncaptureComponent", b_UncaptureComponent),
    BFN("_ResolveComponentAlias", b_ResolveComponentAlias),
    BFN("_GetComponentListModSeed", b_GetComponentListModSeed),
    BFN("_GetComponentTypeModSeed", b_GetComponentTypeModSeed),
    BFN("_OpenComponentResFile", b_OpenComponentResFile),
    BFN("_OpenAComponentResFile", b_OpenAComponentResFile),
    BFN("_CloseComponentResFile", b_CloseComponentResFile),
    BFN("_GetComponentPublicResource", b_GetComponentPublicResource),
    BFN("_InitiateTextService", b_TypedCall),
    BFN("_TerminateTextService", b_TypedCall),
    BFN("_ActivateTextService", b_TypedCall),
    BFN("_DeactivateTextService", b_TypedCall),
    BFN("_FixTextService", b_TypedCall),
    BFN("_HidePaletteWindows", b_TypedCall),
    BFN("_TextServiceEventRef", b_TypedCall),
    BFN("_GetTextServiceMenu", b_TypedCall),
    BFN("_GetTextServiceProperty", b_TypedCall),
    BFN("_SetTextServiceProperty", b_TypedCall),
    BFN("_GetScriptLanguageSupport", b_TypedCall),
    BFN("_CopyTextServiceInputModeList", b_TypedCall),
    BFN("_InputModePaletteItemHit", b_TypedCall),
    BFN("_GetInputModePaletteMenu", b_TypedCall),
    BFN("_CallComponentOpen", b_TypedCall),
    BFN("_CallComponentClose", b_TypedCall),
    BFN("_CallComponentCanDo", b_TypedCall),
    BFN("_CallComponentVersion", b_TypedCall),
    BFN("_CallComponentRegister", b_TypedCall),
    BFN("_CallComponentTarget", b_TypedCall),
    BFN("_CallComponentUnregister", b_TypedCall),
    BFN("_CallComponentGetMPWorkFunction", b_TypedCall),
    BFN("_CallComponentGetPublicResource", b_TypedCall),
    BFN("_AudioUnitCarbonViewCreate", b_TypedCall),
    BFN("_AudioUnitCarbonViewSetEventListener", b_TypedCall),
    BFN("_QTSetProcessProperty", b_QTSetProcessProperty),
    BFN("_QTGetProcessProperty", b_QTGetProcessProperty),
    BFN("_QTGetProcessPropertyInfo", b_QTGetProcessPropertyInfo),
    BFN("_EnterMovies", b_EnterMovies),
    BFN("_ExitMovies", b_ExitMovies),
    BFN("_EnterMoviesOnThread", b_EnterMovies),
    BFN("_ExitMoviesOnThread", b_ExitMoviesOnThread),
    BFN("_CSSetComponentsThreadMode", b_CSSetComponentsThreadMode),
    BFN("_CSGetComponentsThreadMode", b_CSGetComponentsThreadMode),
    BFN("_GetMoviesError", b_GetMoviesError),
    BFN("_GetMoviesStickyError", b_GetMoviesStickyError),
    BFN("_ClearMoviesStickyError", b_ClearMoviesStickyError),
};

static const char *const upp_names[] = {
#define QT_CALL(name, selector, words, kind)
#define QT_UPP(name) "_" #name,
#define QT_UPP_DISPOSE(name)
#define QT_INVOKE(name, words)
#include "qt_selectors.h"
#undef QT_INVOKE
#undef QT_CALL
#undef QT_UPP
#undef QT_UPP_DISPOSE
};

static const char *const upp_dispose_names[] = {
#define QT_CALL(name, selector, words, kind)
#define QT_UPP(name)
#define QT_UPP_DISPOSE(name) "_" #name,
#define QT_INVOKE(name, words)
#include "qt_selectors.h"
#undef QT_INVOKE
#undef QT_CALL
#undef QT_UPP
#undef QT_UPP_DISPOSE
};

static const struct typed_call invoke_calls[] = {
#define QT_CALL(name, selector, words, kind)
#define QT_UPP(name)
#define QT_UPP_DISPOSE(name)
#define QT_INVOKE(name, words) {"_" #name, 0, words},
#include "qt_selectors.h"
#undef QT_CALL
#undef QT_UPP
#undef QT_UPP_DISPOSE
#undef QT_INVOKE
};

enum {
    UPP_COUNT = sizeof(upp_names) / sizeof(upp_names[0]),
    UPP_DISPOSE_COUNT = sizeof(upp_dispose_names) / sizeof(upp_dispose_names[0]),
    INVOKE_COUNT = sizeof(invoke_calls) / sizeof(invoke_calls[0]),
};

static int16_t *invoke_by_stub;

BRIDGE(b_InvokeUPP)
{
    if (!invoke_by_stub) {
        int16_t *table = calloc(STUB_CAPACITY, sizeof(*table));
        int16_t *expected = NULL;
        if (!__atomic_compare_exchange_n(&invoke_by_stub, &expected, table, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            free(table);
    }
    int16_t index = __atomic_load_n(&invoke_by_stub[c->id], __ATOMIC_RELAXED);
    if (!index) {
        const struct typed_call *t =
            bsearch(bridge_current_name(c), invoke_calls, INVOKE_COUNT, sizeof(invoke_calls[0]), compare_typed);
        if (!t) {
            R32(c, 0);
            return;
        }
        index = (int16_t)(t - invoke_calls + 1);
        __atomic_store_n(&invoke_by_stub[c->id], index, __ATOMIC_RELAXED);
    }
    unsigned words = invoke_calls[index - 1].words;
    uint32_t proc = A(c, words);
    uint64_t result = proc ? cpu_call(proc, c->args, words) : 0;
    c->eax = (uint32_t)result;
    c->edx = (uint32_t)(result >> 32);
}

static struct bridge_def typed_defs[TYPED_COUNT + UPP_COUNT + UPP_DISPOSE_COUNT + INVOKE_COUNT];

void qt_components_register(void)
{
    size_t n = 0;
    for (size_t k = 0; k < TYPED_COUNT; ++k) {
        typed_defs[n++] = (struct bridge_def)BFN(typed_calls[k].name, b_TypedCall);
    }
    for (size_t k = 0; k < UPP_COUNT; ++k) typed_defs[n++] = (struct bridge_def)BFN(upp_names[k], b_Identity);
    for (size_t k = 0; k < UPP_DISPOSE_COUNT; ++k)
        typed_defs[n++] = (struct bridge_def)BFN(upp_dispose_names[k], b_Nothing);
    for (size_t k = 0; k < INVOKE_COUNT; ++k) typed_defs[n++] = (struct bridge_def)BFN(invoke_calls[k].name, b_InvokeUPP);
    bridge_register(typed_defs, n);
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}

static void init_builtins(void)
{
    qt_time_init();
    qt_dataref_init();
    qt_movies_init();
    qt_controller_init();
    qt_codecs_init();
    qt_graphics_init();
    qt_sc_init();
    qt_mediaio_init();
    qt_music_init();
    qt_data_parts_init();
    qt_tune_init();
    qt_sound_mixer_init();
    qt_tweens_init();
}

void bridge_quicktime_prewarm(void)
{
    static const char *const entries[] = {"_FindNextComponent", "_CountComponents", "_OpenDefaultComponent",
                                          "_OpenADefaultComponent", "_OpenMixerSoundComponent", "_EnterMovies"};
    for (size_t k = 0; k < sizeof(entries) / sizeof(entries[0]); ++k) {
        if (bridge_imported(entries[k])) {
            qt_codecs_prewarm();
            s32_au_prewarm();
            return;
        }
    }
}

void bridge_quicktime_register(void)
{
    qt_components_register();
    qt_time_register();
    qt_quickdraw_register();
    qt_atoms_register();
    qt_dataref_register();
    qt_userdata_register();
    qt_matrix_register();
    qt_movies_register();
    qt_file_register();
    qt_qtkit_register();
    qt_codecs_register();
    qt_graphics_register();
    qt_icm_register();
    qt_pict_register();
    qt_playback_register();
    qt_mediaio_register();
    qt_rest_register();
}
