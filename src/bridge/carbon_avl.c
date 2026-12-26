#include "bridge.h"
#include "handles.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

enum {
    noErr = 0,
    paramErr = -50,
    errItemAlreadyInTree = -960,
    errNotValidTree = -961,
    errItemNotFoundInTree = -962,
    errCanNotInsertWhileWalkProcInProgress = -963,
    kAVLPreOrder = 0,
    kAVLInOrder = 1,
    kAVLPostOrder = 2,
    kRightToLeft = 1,
    kAVLIsTree = 0,
    kAVLIsLeftBranch = 1,
    kAVLIsRightBranch = 2,
    kAVLIsLeaf = 3,
    AVL_SIGNATURE = 0x61766c74,
    AVL_MAGIC = 0x53334156,
    AVL_RECORD_SIZE = 36,
    MAX_DEPTH = 96,
};

struct avl_node {
    uint32_t data;
    uint32_t size;
    struct avl_node *left, *right;
    int height;
    int removed;
    struct avl_node *next_dead;
};

struct avl_tree {
    uint32_t magic;
    uint32_t record;
    uint32_t handle;
    uint32_t compare, size, dispose, refcon;
    struct avl_node *root;
    uint32_t count;
    int walking;
    struct avl_node *dead;
    pthread_mutex_t lock;
};

static struct avl_tree *tree_of(uint32_t record)
{
    if (!record || gr32(record) != AVL_SIGNATURE) return NULL;
    struct avl_tree *t = handle_host(gr32(record + 4));
    return t && t->magic == AVL_MAGIC && t->record == record ? t : NULL;
}

static int height(const struct avl_node *n) { return n ? n->height : 0; }

static void update(struct avl_node *n)
{
    int l = height(n->left), r = height(n->right);
    n->height = 1 + (l > r ? l : r);
}

static uint32_t node_type(const struct avl_node *n)
{
    if (n->left && n->right) return kAVLIsTree;
    if (n->left) return kAVLIsLeftBranch;
    if (n->right) return kAVLIsRightBranch;
    return kAVLIsLeaf;
}

static struct avl_node *rotate_right(struct avl_node *n)
{
    struct avl_node *l = n->left;
    n->left = l->right;
    l->right = n;
    update(n);
    update(l);
    return l;
}

static struct avl_node *rotate_left(struct avl_node *n)
{
    struct avl_node *r = n->right;
    n->right = r->left;
    r->left = n;
    update(n);
    update(r);
    return r;
}

static struct avl_node *rebalance(struct avl_node *n)
{
    update(n);
    int balance = height(n->right) - height(n->left);
    if (balance < -1) {
        if (height(n->left->right) > height(n->left->left)) n->left = rotate_left(n->left);
        return rotate_right(n);
    }
    if (balance > 1) {
        if (height(n->right->left) > height(n->right->right)) n->right = rotate_right(n->right);
        return rotate_left(n);
    }
    return n;
}

static int32_t compare(struct avl_tree *t, uint32_t a, const struct avl_node *n)
{
    uint32_t args[4] = {t->record, a, n->data, node_type(n)};
    return (int32_t)cpu_call(t->compare, args, 4);
}

static struct avl_node *find(struct avl_tree *t, uint32_t key, int8_t *path, int *depth)
{
    struct avl_node *n = t->root;
    int d = 0;
    while (n) {
        int32_t order = compare(t, key, n);
        if (!order) break;
        if (d < MAX_DEPTH) path[d] = order < 0 ? 0 : 1;
        ++d;
        n = order < 0 ? n->left : n->right;
    }
    if (depth) *depth = d;
    return n;
}

static struct avl_node *attach(struct avl_node *n, const int8_t *path, int depth, int at, struct avl_node *leaf)
{
    if (!n) return leaf;
    if (path[at]) n->right = attach(n->right, path, depth, at + 1, leaf);
    else n->left = attach(n->left, path, depth, at + 1, leaf);
    return rebalance(n);
}

static struct avl_node *remove_min(struct avl_node *n, struct avl_node **min)
{
    if (!n->left) {
        *min = n;
        return n->right;
    }
    n->left = remove_min(n->left, min);
    return rebalance(n);
}

static struct avl_node *detach(struct avl_node *n, const int8_t *path, int depth, int at)
{
    if (at == depth) {
        if (!n->left) return n->right;
        if (!n->right) return n->left;
        struct avl_node *m = NULL;
        struct avl_node *rest = remove_min(n->right, &m);
        m->right = rest;
        m->left = n->left;
        return rebalance(m);
    }
    if (path[at]) n->right = detach(n->right, path, depth, at + 1);
    else n->left = detach(n->left, path, depth, at + 1);
    return rebalance(n);
}

static void free_node(struct avl_node *n)
{
    gfree(n->data);
    free(n);
}

static void bury(struct avl_tree *t, struct avl_node *n)
{
    if (t->walking) {
        n->removed = 1;
        n->next_dead = t->dead;
        t->dead = n;
    } else {
        free_node(n);
    }
}

static void copy_out(const struct avl_node *n, uint32_t data, uint32_t size)
{
    if (data && n->size) memmove(g2h(data), g2h(n->data), n->size);
    if (size) gw32(size, n->size);
}

BRIDGE(b_AVLInit)
{
    uint32_t out = A(c, 5);
    if (!A(c, 1) || !A(c, 2) || !out) {
        if (out) gw32(out, 0);
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct avl_tree *t = calloc(1, sizeof(*t));
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&t->lock, &attr);
    pthread_mutexattr_destroy(&attr);
    t->magic = AVL_MAGIC;
    t->compare = A(c, 1);
    t->size = A(c, 2);
    t->dispose = A(c, 3);
    t->refcon = A(c, 4);
    t->record = gcalloc(1, AVL_RECORD_SIZE);
    t->handle = handle_for_opaque(t);
    gw32(t->record, AVL_SIGNATURE);
    gw32(t->record + 4, t->handle);
    gw32(out, t->record);
    R32(c, noErr);
}

BRIDGE(b_AVLInsert)
{
    struct avl_tree *t = tree_of(A(c, 0));
    if (!t) {
        R32(c, (uint32_t)errNotValidTree);
        return;
    }
    pthread_mutex_lock(&t->lock);
    if (t->walking) {
        pthread_mutex_unlock(&t->lock);
        R32(c, (uint32_t)errCanNotInsertWhileWalkProcInProgress);
        return;
    }
    uint32_t data = A(c, 1);
    uint32_t args[2] = {t->record, data};
    uint32_t size = (uint32_t)cpu_call(t->size, args, 2);
    struct avl_node *n = calloc(1, sizeof(*n));
    n->size = size;
    n->height = 1;
    n->data = gmalloc(size ? size : 1);
    if (size) memmove(g2h(n->data), g2h(data), size);
    int8_t path[MAX_DEPTH];
    int depth = 0;
    int32_t result = noErr;
    if (find(t, data, path, &depth)) {
        free_node(n);
        result = errItemAlreadyInTree;
    } else if (depth >= MAX_DEPTH) {
        free_node(n);
        result = paramErr;
    } else {
        t->root = attach(t->root, path, depth, 0, n);
        ++t->count;
    }
    pthread_mutex_unlock(&t->lock);
    R32(c, (uint32_t)result);
}

BRIDGE(b_AVLFind)
{
    struct avl_tree *t = tree_of(A(c, 0));
    if (!t) {
        R32(c, (uint32_t)errNotValidTree);
        return;
    }
    pthread_mutex_lock(&t->lock);
    int8_t path[MAX_DEPTH];
    struct avl_node *n = find(t, A(c, 1), path, NULL);
    if (n) copy_out(n, A(c, 2), A(c, 3));
    pthread_mutex_unlock(&t->lock);
    R32(c, (uint32_t)(n ? noErr : errItemNotFoundInTree));
}

BRIDGE(b_AVLRemove)
{
    struct avl_tree *t = tree_of(A(c, 0));
    if (!t) {
        R32(c, (uint32_t)errNotValidTree);
        return;
    }
    pthread_mutex_lock(&t->lock);
    int8_t path[MAX_DEPTH];
    int depth = 0;
    struct avl_node *n = find(t, A(c, 1), path, &depth);
    if (!n || depth > MAX_DEPTH) {
        pthread_mutex_unlock(&t->lock);
        R32(c, (uint32_t)errItemNotFoundInTree);
        return;
    }
    copy_out(n, A(c, 2), A(c, 3));
    if (t->dispose) {
        uint32_t args[2] = {t->record, n->data};
        cpu_call(t->dispose, args, 2);
    }
    t->root = detach(t->root, path, depth, 0);
    --t->count;
    bury(t, n);
    pthread_mutex_unlock(&t->lock);
    R32(c, noErr);
}

BRIDGE(b_AVLCount)
{
    struct avl_tree *t = tree_of(A(c, 0));
    if (!t) {
        R32(c, (uint32_t)errNotValidTree);
        return;
    }
    if (A(c, 1)) gw32(A(c, 1), t->count);
    R32(c, noErr);
}

BRIDGE(b_AVLGetRefcon)
{
    struct avl_tree *t = tree_of(A(c, 0));
    if (!t) {
        if (A(c, 1)) gw32(A(c, 1), 0);
        R32(c, (uint32_t)errNotValidTree);
        return;
    }
    if (A(c, 1)) gw32(A(c, 1), t->refcon);
    R32(c, noErr);
}

static void collect(struct avl_node *n, int right_first, struct avl_node **out, uint32_t *k)
{
    if (!n) return;
    collect(right_first ? n->right : n->left, right_first, out, k);
    out[(*k)++] = n;
    collect(right_first ? n->left : n->right, right_first, out, k);
}

static struct avl_node **in_order(struct avl_tree *t, int right_first)
{
    struct avl_node **list = calloc(t->count ? t->count : 1, sizeof(*list));
    uint32_t k = 0;
    collect(t->root, right_first, list, &k);
    return list;
}

BRIDGE(b_AVLGetIndItem)
{
    struct avl_tree *t = tree_of(A(c, 0));
    if (!t) {
        R32(c, (uint32_t)errNotValidTree);
        return;
    }
    pthread_mutex_lock(&t->lock);
    uint32_t index = A(c, 1);
    int32_t result = errItemNotFoundInTree;
    if (index >= 1 && index <= t->count) {
        struct avl_node **list = in_order(t, 0);
        copy_out(list[index - 1], A(c, 2), A(c, 3));
        free(list);
        result = noErr;
    }
    pthread_mutex_unlock(&t->lock);
    R32(c, (uint32_t)result);
}

struct visit {
    struct avl_node *node;
    uint16_t stage;
    uint16_t type;
    uint32_t level;
    int32_t balance;
};

static void plan(struct avl_node *n, int right_first, uint32_t level, struct visit *out, uint32_t *k)
{
    if (!n) return;
    struct visit v = {n, kAVLPreOrder, (uint16_t)node_type(n), level, height(n->right) - height(n->left)};
    out[(*k)++] = v;
    plan(right_first ? n->right : n->left, right_first, level + 1, out, k);
    v.stage = kAVLInOrder;
    out[(*k)++] = v;
    plan(right_first ? n->left : n->right, right_first, level + 1, out, k);
    v.stage = kAVLPostOrder;
    out[(*k)++] = v;
}

BRIDGE(b_AVLWalk)
{
    struct avl_tree *t = tree_of(A(c, 0));
    if (!t) {
        R32(c, (uint32_t)errNotValidTree);
        return;
    }
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&t->lock);
    uint32_t total = 0;
    struct visit *visits = calloc(3 * (size_t)(t->count ? t->count : 1), sizeof(*visits));
    plan(t->root, (uint16_t)A(c, 2) == kRightToLeft, 1, visits, &total);
    ++t->walking;
    int32_t result = noErr;
    for (uint32_t k = 0; k < total && !result; ++k) {
        struct visit *v = &visits[k];
        if (v->node->removed) continue;
        uint32_t args[7] = {t->record, v->node->data, v->stage, v->type, v->level, (uint32_t)v->balance, A(c, 3)};
        result = (int16_t)cpu_call(A(c, 1), args, 7);
    }
    free(visits);
    if (!--t->walking) {
        while (t->dead) {
            struct avl_node *n = t->dead;
            t->dead = n->next_dead;
            free_node(n);
        }
    }
    pthread_mutex_unlock(&t->lock);
    R32(c, (uint32_t)result);
}

BRIDGE(b_AVLDispose)
{
    uint32_t where = A(c, 0);
    struct avl_tree *t = where ? tree_of(gr32(where)) : NULL;
    if (!t) {
        R32(c, (uint32_t)errNotValidTree);
        return;
    }
    pthread_mutex_lock(&t->lock);
    uint32_t total = 0;
    struct visit *visits = calloc(3 * (size_t)(t->count ? t->count : 1), sizeof(*visits));
    plan(t->root, (uint16_t)A(c, 1) == kRightToLeft, 1, visits, &total);
    for (uint32_t k = 0; k < total; ++k) {
        if (visits[k].stage != kAVLPostOrder) continue;
        if (t->dispose) {
            uint32_t args[2] = {t->record, visits[k].node->data};
            cpu_call(t->dispose, args, 2);
        }
        free_node(visits[k].node);
    }
    free(visits);
    while (t->dead) {
        struct avl_node *n = t->dead;
        t->dead = n->next_dead;
        free_node(n);
    }
    t->root = NULL;
    t->count = 0;
    t->magic = 0;
    memset(g2h(t->record), 0, AVL_RECORD_SIZE);
    gfree(t->record);
    handle_drop(t->handle);
    gw32(where, 0);
    pthread_mutex_unlock(&t->lock);
    pthread_mutex_destroy(&t->lock);
    free(t);
    R32(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_AVLInit", b_AVLInit),
    BFN("_AVLDispose", b_AVLDispose),
    BFN("_AVLWalk", b_AVLWalk),
    BFN("_AVLCount", b_AVLCount),
    BFN("_AVLGetIndItem", b_AVLGetIndItem),
    BFN("_AVLInsert", b_AVLInsert),
    BFN("_AVLRemove", b_AVLRemove),
    BFN("_AVLFind", b_AVLFind),
    BFN("_AVLGetRefcon", b_AVLGetRefcon),
    BFN("_NewAVLCompareItemsUPP", bridge_upp_new),
    BFN("_NewAVLItemSizeUPP", bridge_upp_new),
    BFN("_NewAVLDisposeItemUPP", bridge_upp_new),
    BFN("_NewAVLWalkUPP", bridge_upp_new),
    BFN("_DisposeAVLCompareItemsUPP", bridge_upp_dispose),
    BFN("_DisposeAVLItemSizeUPP", bridge_upp_dispose),
    BFN("_DisposeAVLDisposeItemUPP", bridge_upp_dispose),
    BFN("_DisposeAVLWalkUPP", bridge_upp_dispose),
    BFN("_InvokeAVLCompareItemsUPP", bridge_upp_invoke4),
    BFN("_InvokeAVLItemSizeUPP", bridge_upp_invoke2),
    BFN("_InvokeAVLDisposeItemUPP", bridge_upp_invoke2),
    BFN("_InvokeAVLWalkUPP", bridge_upp_invoke7),
};

void bridge_carbon_avl_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
