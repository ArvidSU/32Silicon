#include "bridge/bridge.h"
#include "check.h"
#include "cpu/cpu.h"
#include "gmem.h"
#include "loader/loader.h"
#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { KIND_SYMBOL, KIND_CLASS };

struct missing {
    char *symbol;
    char *library;
    const char *image;
    const struct gimage *last;
    int kind;
    int strong;
    unsigned references;
};

struct nameset {
    char **slots;
    unsigned capacity, count;
};

static struct missing *missing;
static unsigned nmissing, capacity;
static struct nameset bridged, defined_classes;

static const char class_prefix[] = ".objc_class_name_";

static unsigned name_hash(const char *name)
{
    unsigned h = 2166136261u;
    for (; *name; ++name) h = (h ^ (unsigned char)*name) * 16777619u;
    return h;
}

static int nameset_has(const struct nameset *set, const char *name)
{
    if (!set->capacity) return 0;
    for (unsigned h = name_hash(name) & (set->capacity - 1); set->slots[h]; h = (h + 1) & (set->capacity - 1)) {
        if (!strcmp(set->slots[h], name)) return 1;
    }
    return 0;
}

static void nameset_add(struct nameset *set, const char *name)
{
    if (nameset_has(set, name)) return;
    if (set->count * 2 + 2 > set->capacity) {
        unsigned size = set->capacity ? set->capacity * 2 : 1024;
        char **table = calloc(size, sizeof(*table));
        if (!table) return;
        for (unsigned k = 0; k < set->capacity; ++k) {
            if (!set->slots[k]) continue;
            unsigned h = name_hash(set->slots[k]) & (size - 1);
            while (table[h]) h = (h + 1) & (size - 1);
            table[h] = set->slots[k];
        }
        free(set->slots);
        set->slots = table;
        set->capacity = size;
    }
    unsigned h = name_hash(name) & (set->capacity - 1);
    while (set->slots[h]) h = (h + 1) & (set->capacity - 1);
    set->slots[h] = strdup(name);
    ++set->count;
}

static void add_missing(const char *symbol, const char *library, const struct gimage *image, int kind, int weak)
{
    struct missing *m = NULL;
    for (unsigned k = 0; k < nmissing; ++k) {
        if (!strcmp(missing[k].symbol, symbol)) {
            m = &missing[k];
            break;
        }
    }
    if (!m) {
        if (nmissing == capacity) {
            unsigned size = capacity ? capacity * 2 : 64;
            struct missing *grown = realloc(missing, size * sizeof(*grown));
            if (!grown) return;
            missing = grown;
            capacity = size;
        }
        m = &missing[nmissing++];
        memset(m, 0, sizeof(*m));
        m->symbol = strdup(symbol);
        m->kind = kind;
    }
    if (!m->strong && !weak) m->strong = 1;
    if (!m->library && library && *library) m->library = strdup(library);
    if (!m->image && image) m->image = image->path;
    if (m->last != image || !m->references) {
        m->last = image;
        ++m->references;
    }
}

static void on_resolve(const char *name, const char *library, int weak, int provided)
{
    if (provided) nameset_add(&bridged, name);
    else add_missing(name, library, loader_binding_image(), KIND_SYMBOL, weak);
}

static void class_reference(const struct gimage *image, const char *name, const char *library, int weak)
{
    char symbol[512];
    snprintf(symbol, sizeof(symbol), "%s%s", class_prefix, name);
    if (nameset_has(&defined_classes, name) || loader_defines(symbol) || s32_objc_host_class_exists(name)) return;
    add_missing(symbol, library, image, KIND_CLASS, weak);
}

static void on_undefined(const struct gimage *image, const char *name, const char *library, int weak, void *context)
{
    (void)context;
    size_t length = sizeof(class_prefix) - 1;
    if (!strncmp(name, class_prefix, length) && name[length]) class_reference(image, name + length, library, weak);
}

static const char *guest_string(uint32_t address)
{
    if (address < 0x1000) return NULL;
    for (uint32_t k = 0; k < 1024; ++k) {
        if ((k == 0 || ((address + k) & 0xfff) == 0) && !gmem_is_mapped(address + k, 1)) return NULL;
        if (!gr8(address + k)) return k ? (const char *)g2h(address) : NULL;
    }
    return NULL;
}

static void walk_classes(const struct gimage *image, int references)
{
    const struct gsection *modules = loader_section(image, "__OBJC", "__module_info");
    for (uint32_t m = modules ? modules->addr : 0; modules && m + 16 <= modules->addr + modules->size;) {
        uint32_t size = gr32(m + 4), symtab = gr32(m + 12);
        if (symtab && gmem_is_mapped(symtab, 12)) {
            uint32_t classes = gr16(symtab + 8), categories = gr16(symtab + 10);
            for (uint32_t k = 0; k < classes + categories && gmem_is_mapped(symtab + 12 + 4 * k, 4); ++k) {
                uint32_t item = gr32(symtab + 12 + 4 * k);
                if (!item || !gmem_is_mapped(item, 12)) continue;
                const char *name = guest_string(gr32(item + (k < classes ? 8 : 4)));
                const char *super = k < classes ? guest_string(gr32(item + 4)) : NULL;
                if (!references && k < classes && name) nameset_add(&defined_classes, name);
                if (references && k < classes && super) class_reference(image, super, NULL, 0);
                if (references && k >= classes && name) class_reference(image, name, NULL, 0);
            }
        }
        m += size >= 16 ? size : 16;
    }
    const struct gsection *refs = references ? loader_section(image, "__OBJC", "__cls_refs") : NULL;
    for (uint32_t a = refs ? refs->addr : 0; refs && a + 4 <= refs->addr + refs->size; a += 4) {
        const char *name = guest_string(gr32(a));
        if (name) class_reference(image, name, NULL, 0);
    }
    if (references) loader_each_undefined(image, on_undefined, NULL);
}

static int compare_missing(const void *a, const void *b)
{
    const struct missing *x = a, *y = b;
    if (x->strong != y->strong) return y->strong - x->strong;
    return strcmp(x->symbol, y->symbol);
}

static void put_string(const char *text)
{
    putchar('"');
    for (const unsigned char *p = (const unsigned char *)(text ? text : ""); *p; ++p) {
        if (*p == '"' || *p == '\\') printf("\\%c", *p);
        else if (*p < 0x20) printf("\\u%04x", *p);
        else putchar(*p);
    }
    putchar('"');
}

static const char *display_name(const struct missing *m)
{
    if (m->kind == KIND_CLASS) return m->symbol + sizeof(class_prefix) - 1;
    return m->symbol[0] == '_' ? m->symbol + 1 : m->symbol;
}

static void print_result(const char *target, const char *program, int ok, const char *error)
{
    qsort(missing, nmissing, sizeof(*missing), compare_missing);
    unsigned strong = 0, weak = 0, classes = 0;
    for (unsigned k = 0; k < nmissing; ++k) {
        if (missing[k].strong) ++strong;
        else ++weak;
        if (missing[k].kind == KIND_CLASS) ++classes;
    }
    printf("{\n  \"target\": ");
    put_string(target);
    printf(",\n  \"program\": ");
    put_string(program);
    printf(",\n  \"ok\": %s,\n  \"error\": ", ok ? "true" : "false");
    put_string(error);
    printf(",\n  \"counts\": {\"bridged\": %u, \"missing\": %u, \"strong\": %u, \"weak\": %u, \"classes\": %u}",
           bridged.count, nmissing, strong, weak, classes);
    printf(",\n  \"images\": [");
    int first = 1;
    for (struct gimage *image = loader_images; image; image = image->next) {
        printf("%s\n    {\"path\": ", first ? "" : ",");
        put_string(image->path);
        printf(", \"role\": \"%s\"}", image == loader_main ? "main" : image->runtime ? "runtime" : "bundled");
        first = 0;
    }
    printf("%s],\n  \"libraries_not_found\": [", first ? "" : "\n  ");
    first = 1;
    for (struct gimage *image = loader_images; image; image = image->next) {
        for (unsigned k = 0; k < image->ndeps; ++k) {
            const struct gdep *dep = &image->deps[k];
            if (dep->image || loader_is_system_path(dep->name)) continue;
            printf("%s\n    {\"name\": ", first ? "" : ",");
            put_string(dep->name);
            printf(", \"image\": ");
            put_string(image->path);
            printf(", \"weak\": %s}", dep->weak ? "true" : "false");
            first = 0;
        }
    }
    printf("%s],\n  \"missing\": [", first ? "" : "\n  ");
    for (unsigned k = 0; k < nmissing; ++k) {
        const struct missing *m = &missing[k];
        printf("%s\n    {\"name\": ", k ? "," : "");
        put_string(display_name(m));
        printf(", \"symbol\": ");
        put_string(m->symbol);
        printf(", \"kind\": \"%s\", \"weak\": %s, \"library\": ", m->kind == KIND_CLASS ? "class" : "symbol",
               m->strong ? "false" : "true");
        put_string(m->library);
        printf(", \"image\": ");
        put_string(m->image);
        printf(", \"references\": %u}", m->references);
    }
    printf("%s]\n}\n", nmissing ? "\n  " : "");
    fflush(stdout);
}

int s32_check_main(const char *target, const char *program, const char *logical, int script)
{
    setenv("S32_MUTE", "1", 1);
    if (!program) {
        print_result(target, "", 0, "there is no program to check here");
        return 66;
    }
    if (script) {
        print_result(target, program, 0, "script");
        return 66;
    }
    if (gmem_init() != 0 || cpu_init(CPU_INTERP) != 0) {
        print_result(target, program, 0, "could not reserve the 32-bit address space");
        return 71;
    }
    bridge_init();
    bridge_set_check(on_resolve);
    loader_check_only = 1;
    if (logical) loader_process.executable_path = strdup(logical);
    int ok = loader_load_main(program) == 0;
    bridge_set_check(NULL);
    if (ok) {
        for (struct gimage *image = loader_images; image; image = image->next) walk_classes(image, 0);
        for (struct gimage *image = loader_images; image; image = image->next) walk_classes(image, 1);
    }
    print_result(target, program, ok, ok ? "" : s32_last_error[0] ? s32_last_error : "the program could not be loaded");
    return ok ? 0 : 66;
}
