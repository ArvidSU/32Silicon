#include <db.h>
#include <errno.h>
#include <mpool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/queue.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef EFTYPE
#define EFTYPE 79
#endif

MPOOL *mpool_open(void *key, int fd, pgno_t size, pgno_t most)
{
    struct stat st;
    if (fstat(fd, &st)) return 0;
    if (!S_ISREG(st.st_mode)) {
        errno = ESPIPE;
        return 0;
    }
    MPOOL *pool = calloc(1, sizeof(*pool));
    if (!pool) return 0;
    TAILQ_INIT(&pool->lqh);
    for (int k = 0; k < HASHSIZE; ++k) TAILQ_INIT(&pool->hqh[k]);
    pool->maxcache = most;
    pool->npages = (pgno_t)(st.st_size / size);
    pool->pagesize = size;
    pool->fd = fd;
    return pool;
}

void mpool_filter(MPOOL *pool, void (*in)(void *, pgno_t, void *), void (*out)(void *, pgno_t, void *), void *cookie)
{
    pool->pgin = in;
    pool->pgout = out;
    pool->pgcookie = cookie;
}

static int page_write(MPOOL *pool, BKT *page)
{
    if (pool->pgout) pool->pgout(pool->pgcookie, page->pgno, page->page);
    off_t offset = (off_t)pool->pagesize * page->pgno;
    if (pwrite(pool->fd, page->page, pool->pagesize, offset) != (ssize_t)pool->pagesize) return RET_ERROR;
    page->flags &= ~MPOOL_DIRTY;
    return RET_SUCCESS;
}

static BKT *page_make(MPOOL *pool)
{
    BKT *page = 0;
    if (pool->curcache >= pool->maxcache) {
        TAILQ_FOREACH(page, &pool->lqh, q)
            if (!(page->flags & MPOOL_PINNED)) break;
    }
    if (!page) {
        page = malloc(sizeof(*page) + pool->pagesize);
        if (!page) return 0;
        page->page = page + 1;
        page->flags = 0;
        ++pool->curcache;
        return page;
    }
    if ((page->flags & MPOOL_DIRTY) && page_write(pool, page) == RET_ERROR) return 0;
    TAILQ_REMOVE(&pool->hqh[HASHKEY(page->pgno)], page, hq);
    TAILQ_REMOVE(&pool->lqh, page, q);
    page->flags = 0;
    return page;
}

static void *page_enter(MPOOL *pool, BKT *page, pgno_t number)
{
    page->pgno = number;
    page->flags |= MPOOL_PINNED;
    TAILQ_INSERT_HEAD(&pool->hqh[HASHKEY(number)], page, hq);
    TAILQ_INSERT_TAIL(&pool->lqh, page, q);
    return page->page;
}

void *mpool_new(MPOOL *pool, pgno_t *number)
{
    BKT *page = page_make(pool);
    if (!page) return 0;
    *number = pool->npages++;
    return page_enter(pool, page, *number);
}

void *mpool_get(MPOOL *pool, pgno_t number, unsigned int flags)
{
    if (number >= pool->npages) {
        errno = EINVAL;
        return 0;
    }
    BKT *page;
    TAILQ_FOREACH(page, &pool->hqh[HASHKEY(number)], hq)
        if (page->pgno == number) {
            TAILQ_REMOVE(&pool->hqh[HASHKEY(number)], page, hq);
            TAILQ_REMOVE(&pool->lqh, page, q);
            return page_enter(pool, page, number);
        }
    page = page_make(pool);
    if (!page) return 0;
    ssize_t got = pread(pool->fd, page->page, pool->pagesize, (off_t)pool->pagesize * number);
    if (got != (ssize_t)pool->pagesize) {
        if (got >= 0) errno = EFTYPE;
        free(page);
        --pool->curcache;
        return 0;
    }
    page_enter(pool, page, number);
    if (pool->pgin) pool->pgin(pool->pgcookie, number, page->page);
    return page->page;
}

int mpool_put(MPOOL *pool, void *data, unsigned int flags)
{
    BKT *page = (BKT *)data - 1;
    page->flags &= ~MPOOL_PINNED;
    page->flags |= flags & MPOOL_DIRTY;
    return RET_SUCCESS;
}

int mpool_sync(MPOOL *pool)
{
    BKT *page;
    TAILQ_FOREACH(page, &pool->lqh, q) {
        if (!(page->flags & MPOOL_DIRTY)) continue;
        if (page_write(pool, page) == RET_ERROR) return RET_ERROR;
        if (pool->pgin) pool->pgin(pool->pgcookie, page->pgno, page->page);
    }
    return fsync(pool->fd) ? RET_ERROR : RET_SUCCESS;
}

int mpool_close(MPOOL *pool)
{
    for (BKT *page; (page = TAILQ_FIRST(&pool->lqh)); free(page)) TAILQ_REMOVE(&pool->lqh, page, q);
    free(pool);
    return RET_SUCCESS;
}
