#include <pthread.h>
#include <stddef.h>
#include <string.h>

typedef struct objc_object *id;
typedef struct objc_selector *SEL;
typedef signed char BOOL;

extern id objc_msgSend(id self, SEL op, ...);
extern SEL sel_registerName(const char *name);

static pthread_mutex_t property_lock = PTHREAD_MUTEX_INITIALIZER;

static SEL selector(SEL *cache, const char *name)
{
    if (!*cache) *cache = sel_registerName(name);
    return *cache;
}

id objc_getProperty(id self, SEL _cmd, ptrdiff_t offset, BOOL atomic)
{
    static SEL retain_sel, autorelease_sel;
    id *slot = (id *)((char *)self + offset);
    if (!atomic) return *slot;
    pthread_mutex_lock(&property_lock);
    id value = objc_msgSend(*slot, selector(&retain_sel, "retain"));
    pthread_mutex_unlock(&property_lock);
    return objc_msgSend(value, selector(&autorelease_sel, "autorelease"));
}

void objc_setProperty(id self, SEL _cmd, ptrdiff_t offset, id value, BOOL atomic, BOOL copy)
{
    static SEL retain_sel, release_sel, copy_sel;
    id *slot = (id *)((char *)self + offset);
    id stored = copy ? objc_msgSend(value, selector(&copy_sel, "copyWithZone:"), (void *)0)
                     : objc_msgSend(value, selector(&retain_sel, "retain"));
    if (atomic) pthread_mutex_lock(&property_lock);
    id old = *slot;
    *slot = stored;
    if (atomic) pthread_mutex_unlock(&property_lock);
    objc_msgSend(old, selector(&release_sel, "release"));
}

void objc_copyStruct(void *dest, const void *src, ptrdiff_t size, BOOL atomic, BOOL strong)
{
    if (atomic) pthread_mutex_lock(&property_lock);
    memmove(dest, src, (size_t)size);
    if (atomic) pthread_mutex_unlock(&property_lock);
}

id objc_assign_ivar(id value, id dest, ptrdiff_t offset)
{
    *(id *)((char *)dest + offset) = value;
    return value;
}

id objc_assign_global(id value, id *dest)
{
    *dest = value;
    return value;
}

id objc_assign_strongCast(id value, id *dest)
{
    *dest = value;
    return value;
}

id objc_assign_weak(id value, id *dest)
{
    *dest = value;
    return value;
}

id objc_read_weak(id *location)
{
    return *location;
}

void *objc_memmove_collectable(void *dest, const void *src, size_t size)
{
    return memmove(dest, src, size);
}

BOOL objc_collectingEnabled(void)
{
    return 0;
}

typedef struct {
    unsigned (*hash)(const void *, const void *);
    int (*equal)(const void *, const void *, const void *);
    void (*release)(const void *, void *);
    int style;
} table_prototype;
extern const table_prototype NXPtrPrototype;
void *NXCreateHashTable(table_prototype prototype, unsigned capacity, const void *info);
void *NXHashInsert(void *table, const void *data);
int objc_getClassList(void **buffer, int count);
void *malloc(size_t size);
void free(void *block);

void *objc_getClasses(void)
{
    static void *table;
    pthread_mutex_lock(&property_lock);
    if (!table) table = NXCreateHashTable(NXPtrPrototype, 4096, 0);
    int room = objc_getClassList(0, 0) + 64;
    void **classes = malloc((size_t)room * sizeof(void *));
    int count = classes ? objc_getClassList(classes, room) : 0;
    for (int k = 0; k < count && k < room; ++k) NXHashInsert(table, classes[k]);
    free(classes);
    pthread_mutex_unlock(&property_lock);
    return table;
}
