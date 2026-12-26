#ifndef S32_FIXEDMAP_H
#define S32_FIXEDMAP_H

#include <stdint.h>

enum { FIXED_PROBES = 16 };

struct fixed_slot {
    uint64_t key;
    uint64_t value;
};

struct fixed_map {
    uint32_t mask;
    struct fixed_slot *slots;
};

#define FIXED_MAP(name, bits)                                \
    static struct fixed_slot name##_slots[1u << (bits)];     \
    static struct fixed_map name = {(1u << (bits)) - 1, name##_slots}

static inline uint32_t fixed_hash(uint64_t v)
{
    v ^= v >> 33;
    v *= 0xff51afd7ed558ccdull;
    v ^= v >> 33;
    return (uint32_t)v;
}

static inline int fixed_get(const struct fixed_map *m, uint64_t key, uint64_t *value)
{
    uint32_t h = fixed_hash(key) & m->mask;
    for (unsigned probe = 0; probe < FIXED_PROBES; ++probe, h = (h + 1) & m->mask) {
        uint64_t k = __atomic_load_n(&m->slots[h].key, __ATOMIC_ACQUIRE);
        if (k == key) {
            uint64_t v = __atomic_load_n(&m->slots[h].value, __ATOMIC_ACQUIRE);
            if (!v) return 0;
            *value = v;
            return 1;
        }
        if (!k) return 0;
    }
    return 0;
}

static inline int fixed_put(struct fixed_map *m, uint64_t key, uint64_t value)
{
    if (!key || !value) return 0;
    uint32_t h = fixed_hash(key) & m->mask;
    for (unsigned probe = 0; probe < FIXED_PROBES;) {
        uint64_t k = __atomic_load_n(&m->slots[h].key, __ATOMIC_ACQUIRE);
        if (k == key) {
            __atomic_store_n(&m->slots[h].value, value, __ATOMIC_RELEASE);
            return 1;
        }
        if (!k) {
            uint64_t expected = 0;
            if (__atomic_compare_exchange_n(&m->slots[h].key, &expected, key, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                __atomic_store_n(&m->slots[h].value, value, __ATOMIC_RELEASE);
                return 1;
            }
            continue;
        }
        ++probe;
        h = (h + 1) & m->mask;
    }
    return 0;
}

#endif
