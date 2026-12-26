#include "qt_internal.h"

#include <stdlib.h>

enum { HEADER = 12, ATOM_HEADER = 20, ROOT_TYPE = QT_FOURCC('s', 'e', 'a', 'n') };

struct atom {
    uint32_t type;
    uint32_t id;
    uint32_t offset;
    uint8_t *data;
    uint32_t size;
    int count;
    int capacity;
    struct atom **children;
    struct atom *parent;
};

struct tree {
    uint16_t lock;
    struct atom *root;
};

static void free_atom(struct atom *a)
{
    if (!a) return;
    for (int k = 0; k < a->count; ++k) free_atom(a->children[k]);
    free(a->children);
    free(a->data);
    free(a);
}

static void add_child(struct atom *parent, struct atom *child, int position)
{
    if (parent->count == parent->capacity) {
        parent->capacity = parent->capacity ? parent->capacity * 2 : 4;
        parent->children = realloc(parent->children, (size_t)parent->capacity * sizeof(*parent->children));
    }
    if (position < 0 || position > parent->count) position = parent->count;
    memmove(parent->children + position + 1, parent->children + position,
            (size_t)(parent->count - position) * sizeof(*parent->children));
    parent->children[position] = child;
    child->parent = parent;
    ++parent->count;
}

static void remove_child(struct atom *parent, struct atom *child)
{
    for (int k = 0; k < parent->count; ++k) {
        if (parent->children[k] == child) {
            memmove(parent->children + k, parent->children + k + 1,
                    (size_t)(parent->count - k - 1) * sizeof(*parent->children));
            --parent->count;
            child->parent = NULL;
            return;
        }
    }
}

static struct atom *parse_atom(const uint8_t *bytes, uint32_t size, uint32_t at, uint32_t base, int depth)
{
    if (at + ATOM_HEADER > size || depth > 64) return NULL;
    uint32_t length = qt_be32(bytes + at);
    if (length < ATOM_HEADER || at + length > size) return NULL;
    struct atom *a = calloc(1, sizeof(*a));
    a->type = qt_be32(bytes + at + 4);
    a->id = qt_be32(bytes + at + 8);
    a->offset = base + at;
    uint16_t children = qt_be16(bytes + at + 14);
    if (!children) {
        a->size = length - ATOM_HEADER;
        if (a->size) {
            a->data = malloc(a->size);
            memcpy(a->data, bytes + at + ATOM_HEADER, a->size);
        }
        return a;
    }
    uint32_t next = at + ATOM_HEADER;
    for (uint16_t k = 0; k < children; ++k) {
        struct atom *child = parse_atom(bytes, at + length, next, base, depth + 1);
        if (!child) {
            free_atom(a);
            return NULL;
        }
        next += qt_be32(bytes + next);
        add_child(a, child, -1);
    }
    return a;
}

static int load(uint32_t container, struct tree *t)
{
    t->root = NULL;
    const uint8_t *bytes = qt_handle_data(container);
    uint32_t size = s32_handle_size(container);
    if (!bytes || size < HEADER + ATOM_HEADER) return invalidAtomContainerErr;
    t->lock = qt_be16(bytes + 10);
    t->root = parse_atom(bytes + HEADER, size - HEADER, 0, HEADER, 0);
    return t->root ? noErr : invalidAtomContainerErr;
}

static uint32_t measure(struct atom *a)
{
    uint32_t total = ATOM_HEADER;
    if (a->count) {
        for (int k = 0; k < a->count; ++k) total += measure(a->children[k]);
    } else {
        total += a->size;
    }
    return total;
}

static uint32_t emit(struct atom *a, uint8_t *out, uint32_t at)
{
    uint32_t length = measure(a);
    a->offset = at;
    qt_put32(out + at, length);
    qt_put32(out + at + 4, a->type);
    qt_put32(out + at + 8, a->id);
    qt_put16(out + at + 12, 0);
    qt_put16(out + at + 14, (uint16_t)a->count);
    qt_put32(out + at + 16, 0);
    uint32_t next = at + ATOM_HEADER;
    if (a->count) {
        for (int k = 0; k < a->count; ++k) next = emit(a->children[k], out, next);
    } else if (a->size) {
        memcpy(out + next, a->data, a->size);
        next += a->size;
    }
    return next;
}

static int32_t store(uint32_t container, struct tree *t)
{
    uint32_t size = HEADER + measure(t->root);
    uint8_t *out = calloc(1, size);
    qt_put16(out + 10, t->lock);
    emit(t->root, out, HEADER);
    int32_t err = qt_handle_set(container, out, size);
    free(out);
    return err;
}

static struct atom *find_offset(struct atom *a, uint32_t offset)
{
    if (a->offset == offset) return a;
    for (int k = 0; k < a->count; ++k) {
        struct atom *found = find_offset(a->children[k], offset);
        if (found) return found;
    }
    return NULL;
}

static struct atom *atom_at(struct tree *t, uint32_t atom)
{
    if (!atom) return t->root;
    return find_offset(t->root, atom);
}

static struct atom *child_by_index(struct atom *parent, uint32_t type, int index)
{
    int n = 0;
    for (int k = 0; k < parent->count; ++k) {
        if (!type || parent->children[k]->type == type) {
            if (++n == index) return parent->children[k];
        }
    }
    return NULL;
}

static struct atom *child_by_id(struct atom *parent, uint32_t type, uint32_t id, int *index)
{
    int n = 0;
    for (int k = 0; k < parent->count; ++k) {
        struct atom *a = parent->children[k];
        if (a->type != type) continue;
        ++n;
        if (a->id == id) {
            if (index) *index = n;
            return a;
        }
    }
    return NULL;
}

static int place_of(const struct atom *parent, uint32_t type)
{
    for (int k = parent->count; k > 0; --k)
        if (parent->children[k - 1]->type == type) return k;
    return parent->count;
}

static int count_type(struct atom *parent, uint32_t type)
{
    int n = 0;
    for (int k = 0; k < parent->count; ++k) n += !type || parent->children[k]->type == type;
    return n;
}

static struct atom *clone(const struct atom *a)
{
    struct atom *copy = calloc(1, sizeof(*copy));
    copy->type = a->type;
    copy->id = a->id;
    copy->size = a->size;
    if (a->size) {
        copy->data = malloc(a->size);
        memcpy(copy->data, a->data, a->size);
    }
    for (int k = 0; k < a->count; ++k) add_child(copy, clone(a->children[k]), -1);
    return copy;
}

static uint32_t new_container(struct atom *root)
{
    struct tree t = {0, root};
    uint32_t h = s32_handle_new(0, 0);
    if (h) store(h, &t);
    return h;
}

static struct atom *new_root(void)
{
    struct atom *root = calloc(1, sizeof(*root));
    root->type = ROOT_TYPE;
    root->id = 1;
    return root;
}

static int32_t finish(struct gcall *c, int32_t err)
{
    qt_set_error(err);
    R32(c, (uint32_t)err);
    return err;
}

BRIDGE(b_QTNewAtomContainer)
{
    struct atom *root = new_root();
    uint32_t h = new_container(root);
    free_atom(root);
    if (A(c, 0)) gw32(A(c, 0), h);
    finish(c, h ? noErr : memFullErr);
}

BRIDGE(b_QTDisposeAtomContainer)
{
    if (!A(c, 0)) {
        finish(c, invalidAtomContainerErr);
        return;
    }
    s32_handle_dispose(A(c, 0));
    finish(c, noErr);
}

BRIDGE(b_QTInsertChild)
{
    uint32_t container = A(c, 0), type = A(c, 2), id = A(c, 3), out = A(c, 7);
    int16_t index = (int16_t)A(c, 4);
    int32_t size = (int32_t)A(c, 5);
    struct tree t;
    int32_t err = load(container, &t);
    struct atom *parent = err ? NULL : atom_at(&t, A(c, 1));
    if (!err && !parent) err = invalidAtomErr;
    if (!err && !parent->count && parent->size) err = notLeafAtomErr;
    if (!err && !type) err = invalidAtomTypeErr;
    if (!err && size < 0) err = paramErr;
    if (!err && id && child_by_id(parent, type, id, NULL)) err = duplicateAtomTypeAndIDErr;
    int same = err ? 0 : count_type(parent, type);
    if (!err && (index < 0 || index > same + 1)) err = atomIndexInvalidErr;
    if (err) {
        free_atom(t.root);
        if (out) gw32(out, 0);
        finish(c, err);
        return;
    }
    if (!id) {
        for (int k = 0; k < parent->count; ++k) {
            if (parent->children[k]->type == type && parent->children[k]->id > id) id = parent->children[k]->id;
        }
        ++id;
    }
    struct atom *a = calloc(1, sizeof(*a));
    a->type = type;
    a->id = id;
    a->size = (uint32_t)size;
    if (size) {
        a->data = calloc(1, (size_t)size);
        if (A(c, 6)) memcpy(a->data, AP(c, 6), (size_t)size);
    }
    int position = place_of(parent, type);
    if (index && index <= same) {
        struct atom *before = child_by_index(parent, type, index);
        for (int k = 0; k < parent->count; ++k) {
            if (parent->children[k] == before) position = k;
        }
    }
    add_child(parent, a, position);
    err = store(container, &t);
    if (out) gw32(out, err ? 0 : a->offset);
    free_atom(t.root);
    finish(c, err);
}

BRIDGE(b_QTInsertChildren)
{
    struct tree t, source = {0, NULL};
    int32_t err = load(A(c, 0), &t);
    if (!err) err = load(A(c, 2), &source);
    struct atom *parent = err ? NULL : atom_at(&t, A(c, 1));
    if (!err && !parent) err = invalidAtomErr;
    if (!err && !parent->count && parent->size) err = notLeafAtomErr;
    for (int k = 0; !err && k < source.root->count; ++k) {
        struct atom *child = source.root->children[k];
        if (child_by_id(parent, child->type, child->id, NULL)) err = duplicateAtomTypeAndIDErr;
    }
    if (!err) {
        for (int k = 0; k < source.root->count; ++k)
            add_child(parent, clone(source.root->children[k]), place_of(parent, source.root->children[k]->type));
        err = store(A(c, 0), &t);
    }
    free_atom(t.root);
    free_atom(source.root);
    finish(c, err);
}

BRIDGE(b_QTRemoveAtom)
{
    struct tree t;
    int32_t err = load(A(c, 0), &t);
    struct atom *a = err || !A(c, 1) ? NULL : atom_at(&t, A(c, 1));
    if (!err && (!a || a == t.root)) err = invalidAtomErr;
    if (!err) {
        remove_child(a->parent, a);
        free_atom(a);
        err = store(A(c, 0), &t);
    }
    free_atom(t.root);
    finish(c, err);
}

BRIDGE(b_QTRemoveChildren)
{
    struct tree t;
    int32_t err = load(A(c, 0), &t);
    struct atom *a = err ? NULL : atom_at(&t, A(c, 1));
    if (!err && !a) err = invalidAtomErr;
    if (!err) {
        for (int k = 0; k < a->count; ++k) free_atom(a->children[k]);
        a->count = 0;
        err = store(A(c, 0), &t);
    }
    free_atom(t.root);
    finish(c, err);
}

BRIDGE(b_QTReplaceAtom)
{
    struct tree t, source = {0, NULL};
    int32_t err = load(A(c, 0), &t);
    if (!err) err = load(A(c, 2), &source);
    struct atom *target = err ? NULL : atom_at(&t, A(c, 1));
    struct atom *replacement = err ? NULL : atom_at(&source, A(c, 3));
    if (!err && (!target || !replacement)) err = invalidAtomErr;
    if (!err && target != t.root && target->type != replacement->type) err = atomsNotOfSameTypeErr;
    if (!err) {
        struct atom *copy = clone(replacement);
        if (target == t.root) {
            copy->type = ROOT_TYPE;
            copy->id = 1;
            free_atom(t.root);
            t.root = copy;
        } else {
            struct atom *parent = target->parent;
            int position = 0;
            while (parent->children[position] != target) ++position;
            copy->id = target->id;
            remove_child(parent, target);
            free_atom(target);
            add_child(parent, copy, position);
        }
        err = store(A(c, 0), &t);
    }
    free_atom(t.root);
    free_atom(source.root);
    finish(c, err);
}

BRIDGE(b_QTSwapAtoms)
{
    struct tree t;
    int32_t err = load(A(c, 0), &t);
    struct atom *a = err ? NULL : atom_at(&t, A(c, 1)), *b = err ? NULL : atom_at(&t, A(c, 2));
    if (!err && (!a || !b || a == t.root || b == t.root)) err = invalidAtomErr;
    if (!err && a->type != b->type) err = atomsNotOfSameTypeErr;
    for (struct atom *up = err ? NULL : a->parent; up; up = up->parent)
        if (up == b) err = invalidAtomErr;
    for (struct atom *up = err ? NULL : b->parent; up; up = up->parent)
        if (up == a) err = invalidAtomErr;
    if (!err && a != b) {
        struct atom held = *a;
        a->children = b->children, a->count = b->count, a->capacity = b->capacity, a->data = b->data, a->size = b->size;
        b->children = held.children, b->count = held.count, b->capacity = held.capacity, b->data = held.data, b->size = held.size;
        for (int k = 0; k < a->count; ++k) a->children[k]->parent = a;
        for (int k = 0; k < b->count; ++k) b->children[k]->parent = b;
        err = store(A(c, 0), &t);
    }
    free_atom(t.root);
    finish(c, err);
}

BRIDGE(b_QTSetAtomID)
{
    struct tree t;
    int32_t err = load(A(c, 0), &t);
    struct atom *a = err || !A(c, 1) ? NULL : atom_at(&t, A(c, 1));
    if (!err && (!a || a == t.root)) err = invalidAtomErr;
    if (!err && a->id != A(c, 2) && child_by_id(a->parent, a->type, A(c, 2), NULL)) err = duplicateAtomTypeAndIDErr;
    if (!err) {
        a->id = A(c, 2);
        err = store(A(c, 0), &t);
    }
    free_atom(t.root);
    finish(c, err);
}

BRIDGE(b_QTSetAtomData)
{
    struct tree t;
    int32_t err = load(A(c, 0), &t);
    struct atom *a = err ? NULL : atom_at(&t, A(c, 1));
    int32_t size = (int32_t)A(c, 2);
    if (!err && (!a || a == t.root)) err = invalidAtomErr;
    if (!err && a->count) err = notLeafAtomErr;
    if (!err && size < 0) err = paramErr;
    if (!err) {
        uint8_t *copy = size ? calloc(1, (size_t)size) : NULL;
        if (size && A(c, 3)) memcpy(copy, AP(c, 3), (size_t)size);
        free(a->data);
        a->data = copy;
        a->size = (uint32_t)size;
        err = store(A(c, 0), &t);
    }
    free_atom(t.root);
    finish(c, err);
}

static int32_t leaf(uint32_t container, uint32_t atom, uint32_t *data, uint32_t *size)
{
    struct tree t;
    int32_t err = load(container, &t);
    struct atom *a = err ? NULL : atom_at(&t, atom);
    if (!err && (!a || a == t.root)) err = invalidAtomErr;
    if (!err && a->count) err = notLeafAtomErr;
    if (!err) {
        *data = gr32(container) + a->offset + ATOM_HEADER;
        *size = a->size;
    }
    free_atom(t.root);
    return err;
}

BRIDGE(b_QTGetAtomDataPtr)
{
    uint32_t data = 0, size = 0;
    int32_t err = leaf(A(c, 0), A(c, 1), &data, &size);
    if (A(c, 2)) gw32(A(c, 2), err ? 0 : size);
    if (A(c, 3)) gw32(A(c, 3), err ? 0 : data);
    finish(c, err);
}

BRIDGE(b_QTCopyAtomDataToHandle)
{
    uint32_t data = 0, size = 0;
    int32_t err = leaf(A(c, 0), A(c, 1), &data, &size);
    if (!err && !A(c, 2)) err = nilHandleErr;
    if (!err) {
        uint8_t *copy = malloc(size ? size : 1);
        memcpy(copy, g2h(data), size);
        err = qt_handle_set(A(c, 2), copy, size);
        free(copy);
    }
    finish(c, err);
}

BRIDGE(b_QTCopyAtomDataToPtr)
{
    uint32_t data = 0, size = 0;
    int32_t err = leaf(A(c, 0), A(c, 1), &data, &size);
    int less_ok = (uint8_t)A(c, 2) != 0;
    uint32_t room = A(c, 3);
    if (!err && (size > room || (!less_ok && size != room))) err = paramErr;
    if (!err && size && A(c, 4)) memmove(AP(c, 4), g2h(data), size);
    if (A(c, 5)) gw32(A(c, 5), err ? 0 : size);
    finish(c, err);
}

BRIDGE(b_QTCopyAtom)
{
    struct tree t;
    int32_t err = load(A(c, 0), &t);
    struct atom *a = err ? NULL : atom_at(&t, A(c, 1));
    if (!err && !a) err = invalidAtomErr;
    uint32_t h = 0;
    if (!err) {
        struct atom *root;
        if (a == t.root) {
            root = clone(a);
        } else {
            root = new_root();
            add_child(root, clone(a), -1);
        }
        h = new_container(root);
        free_atom(root);
        if (!h) err = memFullErr;
    }
    if (A(c, 2)) gw32(A(c, 2), h);
    free_atom(t.root);
    finish(c, err);
}

BRIDGE(b_QTCountChildrenOfType)
{
    struct tree t;
    int n = 0;
    int32_t err = load(A(c, 0), &t);
    struct atom *parent = err ? NULL : atom_at(&t, A(c, 1));
    if (parent) n = count_type(parent, A(c, 2));
    free_atom(t.root);
    qt_set_error(err ? err : parent ? noErr : invalidAtomErr);
    R32(c, (uint32_t)n);
}

BRIDGE(b_QTFindChildByIndex)
{
    struct tree t;
    uint32_t found = 0;
    int32_t err = load(A(c, 0), &t);
    struct atom *parent = err ? NULL : atom_at(&t, A(c, 1));
    struct atom *a = parent ? child_by_index(parent, A(c, 2), (int16_t)A(c, 3)) : NULL;
    if (a) found = a->offset;
    if (A(c, 4)) gw32(A(c, 4), a ? a->id : 0);
    free_atom(t.root);
    qt_set_error(err ? err : a ? noErr : cannotFindAtomErr);
    R32(c, found);
}

BRIDGE(b_QTFindChildByID)
{
    struct tree t;
    uint32_t found = 0;
    int index = 0;
    int32_t err = load(A(c, 0), &t);
    struct atom *parent = err ? NULL : atom_at(&t, A(c, 1));
    struct atom *a = parent ? child_by_id(parent, A(c, 2), A(c, 3), &index) : NULL;
    if (a) found = a->offset;
    if (A(c, 4)) gw16(A(c, 4), (uint16_t)(a ? index : 0));
    free_atom(t.root);
    qt_set_error(err ? err : a ? noErr : cannotFindAtomErr);
    R32(c, found);
}

BRIDGE(b_QTNextChildAnyType)
{
    struct tree t;
    int32_t err = load(A(c, 0), &t);
    struct atom *parent = err ? NULL : atom_at(&t, A(c, 1));
    uint32_t next = 0;
    if (!err && !parent) err = invalidAtomErr;
    if (!err) {
        int k = 0;
        if (A(c, 2)) {
            while (k < parent->count && parent->children[k]->offset != A(c, 2)) ++k;
            ++k;
        }
        if (k < parent->count) next = parent->children[k]->offset;
    }
    if (A(c, 3)) gw32(A(c, 3), next);
    free_atom(t.root);
    finish(c, err);
}

BRIDGE(b_QTGetNextChildType)
{
    struct tree t;
    uint32_t result = 0;
    int32_t err = load(A(c, 0), &t);
    struct atom *parent = err ? NULL : atom_at(&t, A(c, 1));
    if (parent) {
        uint32_t current = A(c, 2);
        int passed = current == 0;
        for (int k = 0; k < parent->count && !result; ++k) {
            uint32_t type = parent->children[k]->type;
            int seen = 0;
            for (int j = 0; j < k; ++j) seen |= parent->children[j]->type == type;
            if (seen) continue;
            if (passed) result = type;
            else if (type == current) passed = 1;
        }
    }
    free_atom(t.root);
    qt_set_error(err);
    R32(c, result);
}

BRIDGE(b_QTGetAtomTypeAndID)
{
    struct tree t;
    int32_t err = load(A(c, 0), &t);
    struct atom *a = err ? NULL : atom_at(&t, A(c, 1));
    if (!err && !a) err = invalidAtomErr;
    if (A(c, 2)) gw32(A(c, 2), a ? a->type : 0);
    if (A(c, 3)) gw32(A(c, 3), a ? a->id : 0);
    free_atom(t.root);
    finish(c, err);
}

BRIDGE(b_QTGetAtomParent)
{
    struct tree t;
    uint32_t parent = 0;
    int32_t err = load(A(c, 0), &t);
    struct atom *a = err || !A(c, 1) ? NULL : atom_at(&t, A(c, 1));
    if (a && a->parent && a->parent != t.root) parent = a->parent->offset;
    free_atom(t.root);
    qt_set_error(err);
    R32(c, parent);
}

static void change_lock(struct gcall *c, int delta)
{
    uint8_t *bytes = qt_handle_data(A(c, 0));
    if (!bytes || s32_handle_size(A(c, 0)) < HEADER) {
        finish(c, invalidAtomContainerErr);
        return;
    }
    int count = qt_be16(bytes + 10) + delta;
    qt_put16(bytes + 10, (uint16_t)(count < 0 ? 0 : count));
    finish(c, noErr);
}

BRIDGE(b_QTLockContainer) { change_lock(c, 1); }
BRIDGE(b_QTUnlockContainer) { change_lock(c, -1); }

static const struct bridge_def defs[] = {
    BFN("_QTNewAtomContainer", b_QTNewAtomContainer),
    BFN("_QTDisposeAtomContainer", b_QTDisposeAtomContainer),
    BFN("_QTInsertChild", b_QTInsertChild),
    BFN("_QTInsertChildren", b_QTInsertChildren),
    BFN("_QTRemoveAtom", b_QTRemoveAtom),
    BFN("_QTRemoveChildren", b_QTRemoveChildren),
    BFN("_QTReplaceAtom", b_QTReplaceAtom),
    BFN("_QTSwapAtoms", b_QTSwapAtoms),
    BFN("_QTSetAtomID", b_QTSetAtomID),
    BFN("_QTSetAtomData", b_QTSetAtomData),
    BFN("_QTGetAtomDataPtr", b_QTGetAtomDataPtr),
    BFN("_QTCopyAtomDataToHandle", b_QTCopyAtomDataToHandle),
    BFN("_QTCopyAtomDataToPtr", b_QTCopyAtomDataToPtr),
    BFN("_QTCopyAtom", b_QTCopyAtom),
    BFN("_QTCountChildrenOfType", b_QTCountChildrenOfType),
    BFN("_QTFindChildByIndex", b_QTFindChildByIndex),
    BFN("_QTFindChildByID", b_QTFindChildByID),
    BFN("_QTNextChildAnyType", b_QTNextChildAnyType),
    BFN("_QTGetNextChildType", b_QTGetNextChildType),
    BFN("_QTGetAtomTypeAndID", b_QTGetAtomTypeAndID),
    BFN("_QTGetAtomParent", b_QTGetAtomParent),
    BFN("_QTLockContainer", b_QTLockContainer),
    BFN("_QTUnlockContainer", b_QTUnlockContainer),
};

void qt_atoms_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
