#ifndef S32_RLOCK_H
#define S32_RLOCK_H

#include <os/lock.h>
#include <pthread.h>

struct s32_rlock {
    os_unfair_lock lock;
    unsigned depth;
    pthread_t owner;
};

#define S32_RLOCK_INIT {OS_UNFAIR_LOCK_INIT, 0, NULL}

static inline void s32_rlock_lock(struct s32_rlock *l)
{
    pthread_t self = pthread_self();
    if (__atomic_load_n(&l->owner, __ATOMIC_RELAXED) == self) {
        ++l->depth;
        return;
    }
    os_unfair_lock_lock(&l->lock);
    __atomic_store_n(&l->owner, self, __ATOMIC_RELAXED);
    l->depth = 1;
}

static inline void s32_rlock_unlock(struct s32_rlock *l)
{
    if (__atomic_load_n(&l->owner, __ATOMIC_RELAXED) != pthread_self()) return;
    if (--l->depth) return;
    __atomic_store_n(&l->owner, (pthread_t)NULL, __ATOMIC_RELAXED);
    os_unfair_lock_unlock(&l->lock);
}

#endif
