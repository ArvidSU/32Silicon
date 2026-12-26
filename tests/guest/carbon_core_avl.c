// sdk: 10.6
// The AVL tree manager (AVLTree.h). Expected results come from the header's own
// documentation in MacOSX10.6.sdk CarbonCore.framework/Headers/AVLTree.h (ordering,
// one-based indexes, the three visit stages, the root at level 1, dispose order) and
// from the AVL insertion algorithm itself (Adelson-Velsky and Landis), which makes the
// shape after inserting 1..7 in ascending order the perfect tree rooted at 4.
// See docs/specs/carbon-core.md, Phase 4.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    SInt32 key;
    char text[8];
} Item;

static int disposed[16], disposed_count;
static char trace[256];
static int pre_count, in_count, post_count;

static SInt32 compare(AVLTreePtr tree, const void *a, const void *b, AVLNodeType type)
{
    (void)tree;
    (void)type;
    SInt32 x = ((const Item *)a)->key, y = ((const Item *)b)->key;
    return x < y ? -1 : x > y ? 1 : 0;
}

static ByteCount item_size(AVLTreePtr tree, const void *item)
{
    (void)tree;
    (void)item;
    return sizeof(Item);
}

static void dispose_item(AVLTreePtr tree, const void *item)
{
    (void)tree;
    if (disposed_count < 16) disposed[disposed_count++] = (int)((const Item *)item)->key;
}

static OSErr walk(AVLTreePtr tree, const void *data, AVLVisitStage stage, AVLNodeType node, UInt32 level,
                  SInt32 balance, void *refcon)
{
    (void)tree;
    (void)node;
    const Item *item = data;
    char *out = refcon;
    if (stage == kAVLPreOrder) {
        ++pre_count;
        snprintf(out + strlen(out), 256 - strlen(out), "%d/%u/%d ", (int)item->key, (unsigned)level, (int)balance);
    } else if (stage == kAVLInOrder) {
        ++in_count;
        snprintf(trace + strlen(trace), sizeof(trace) - strlen(trace), "%d ", (int)item->key);
    } else if (stage == kAVLPostOrder) {
        ++post_count;
    }
    return 0;
}

static OSErr stop_at_three(AVLTreePtr tree, const void *data, AVLVisitStage stage, AVLNodeType node, UInt32 level,
                           SInt32 balance, void *refcon)
{
    (void)tree;
    (void)node;
    (void)level;
    (void)balance;
    if (stage != kAVLInOrder) return 0;
    int *seen = refcon;
    ++*seen;
    return ((const Item *)data)->key == 3 ? 1 : 0;
}

static AVLTreePtr walk_tree;
static OSErr insert_result;

static OSErr insert_inside(AVLTreePtr tree, const void *data, AVLVisitStage stage, AVLNodeType node, UInt32 level,
                           SInt32 balance, void *refcon)
{
    (void)tree;
    (void)data;
    (void)node;
    (void)level;
    (void)balance;
    (void)refcon;
    if (stage == kAVLInOrder && !insert_result) {
        Item extra = {100, "x"};
        insert_result = AVLInsert(walk_tree, &extra);
        if (!insert_result) insert_result = 1;
    }
    return 0;
}

int main(void)
{
    AVLCompareItemsUPP compare_upp = (NewAVLCompareItemsUPP)(compare);
    AVLItemSizeUPP size_upp = (NewAVLItemSizeUPP)(item_size);
    AVLDisposeItemUPP dispose_upp = (NewAVLDisposeItemUPP)(dispose_item);
    AVLWalkUPP walk_upp = (NewAVLWalkUPP)(walk);
    printf("upps are the procs %d %d %d %d\n", compare_upp == compare, size_upp == item_size,
           dispose_upp == dispose_item, walk_upp == walk);
    Item probe_a = {1, ""}, probe_b = {2, ""};
    printf("invoke compare %d, size %u\n", (int)(InvokeAVLCompareItemsUPP)(NULL, &probe_a, &probe_b, kAVLIsLeaf, compare_upp),
           (unsigned)(InvokeAVLItemSizeUPP)(NULL, &probe_a, size_upp));

    AVLTreePtr tree = NULL;
    OSErr err = AVLInit(0, compare_upp, size_upp, dispose_upp, (void *)0x1234, &tree);
    printf("init %d tree %s\n", err, tree ? "set" : "NULL");
    if (err || !tree) return 0;
    void *refcon = NULL;
    printf("refcon %d %p\n", AVLGetRefcon(tree, &refcon), refcon);
    UInt32 count = 99;
    printf("empty count %d %u\n", AVLCount(tree, &count), (unsigned)count);

    static const char *const names[] = {"one", "two", "three", "four", "five", "six", "seven"};
    for (int k = 1; k <= 7; ++k) {
        Item item = {k, ""};
        strcpy(item.text, names[k - 1]);
        err = AVLInsert(tree, &item);
        if (err) printf("insert %d -> %d\n", k, err);
    }
    AVLCount(tree, &count);
    printf("count %u\n", (unsigned)count);
    Item duplicate = {4, "dup"};
    err = AVLInsert(tree, &duplicate);
    AVLCount(tree, &count);
    printf("duplicate insert %d, count %u\n", err, (unsigned)count);

    char shape[256] = "";
    err = AVLWalk(tree, walk_upp, kLeftToRight, shape);
    printf("walk %d in order: %s\n", err, trace);
    printf("pre order key/level/balance: %s\n", shape);
    printf("stages %d %d %d\n", pre_count, in_count, post_count);
    trace[0] = 0;
    shape[0] = 0;
    AVLWalk(tree, walk_upp, kRightToLeft, shape);
    printf("right to left: %s\n", trace);

    int seen = 0;
    err = AVLWalk(tree, (NewAVLWalkUPP)(stop_at_three), kLeftToRight, &seen);
    printf("stopped walk %d after %d items\n", err, seen);

    walk_tree = tree;
    err = AVLWalk(tree, (NewAVLWalkUPP)(insert_inside), kLeftToRight, NULL);
    printf("insert inside walk %d\n", insert_result);

    Item found;
    ByteCount size = 0;
    Item key = {5, ""};
    memset(&found, 0, sizeof(found));
    err = AVLFind(tree, &key, &found, &size);
    printf("find 5: %d %d %s size %u\n", err, (int)found.key, found.text, (unsigned)size);
    key.key = 42;
    printf("find 42: %d\n", AVLFind(tree, &key, NULL, NULL));

    memset(&found, 0, sizeof(found));
    err = AVLGetIndItem(tree, 1, &found, &size);
    printf("index 1: %d %d %s\n", err, (int)found.key, found.text);
    err = AVLGetIndItem(tree, 7, &found, &size);
    printf("index 7: %d %d %s\n", err, (int)found.key, found.text);
    printf("index 0: %d, index 8: %d\n", AVLGetIndItem(tree, 0, &found, &size), AVLGetIndItem(tree, 8, &found, &size));

    key.key = 2;
    memset(&found, 0, sizeof(found));
    err = AVLRemove(tree, &key, &found, &size);
    AVLCount(tree, &count);
    printf("remove 2: %d %d %s, count %u, disposed %d:%d\n", err, (int)found.key, found.text, (unsigned)count,
           disposed_count, disposed_count ? disposed[0] : 0);
    printf("remove 2 again: %d\n", AVLRemove(tree, &key, NULL, NULL));

    disposed_count = 0;
    err = AVLDispose(&tree, kRightToLeft);
    printf("dispose %d tree %s, disposed", err, tree ? "set" : "NULL");
    for (int k = 0; k < disposed_count; ++k) printf(" %d", disposed[k]);
    printf("\n");

    AVLTreeStruct bogus;
    memset(&bogus, 0, sizeof(bogus));
    printf("bad tree count %d, NULL tree count %d\n", AVLCount(&bogus, &count), AVLCount(NULL, &count));
    return 0;
}
