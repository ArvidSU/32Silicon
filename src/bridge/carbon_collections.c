#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include <CoreServices/CoreServices.h>

#include "bridge.h"
#include "handles.h"

#include <stdlib.h>
#include <string.h>

enum { COLLECTION_MAGIC = 0x434f4c4c };

struct gcollection {
    uint32_t magic;
    uint32_t ref;
    Collection host;
};

static struct gcollection *collection_for(uint32_t ref)
{
    struct gcollection *g = handle_is(ref) ? handle_host(ref) : NULL;
    return g && g->magic == COLLECTION_MAGIC && g->host ? g : NULL;
}

Collection s32_collection_host(uint32_t ref)
{
    struct gcollection *g = collection_for(ref);
    return g ? g->host : NULL;
}

uint32_t s32_collection_guest(Collection host)
{
    if (!host) return 0;
    struct gcollection *g = calloc(1, sizeof(*g));
    g->magic = COLLECTION_MAGIC;
    g->host = host;
    g->ref = handle_for_opaque(g);
    return g->ref;
}

static void collection_drop(struct gcollection *g)
{
    g->magic = 0;
    g->host = NULL;
    handle_drop(g->ref);
    free(g);
}

uint32_t s32_collection_new(void) { return s32_collection_guest(NewCollection()); }

void s32_collection_dispose(uint32_t ref)
{
    struct gcollection *g = collection_for(ref);
    if (!g) return;
    ItemCount owners = CountCollectionOwners(g->host);
    DisposeCollection(g->host);
    if (owners <= 1) collection_drop(g);
}

int s32_collection_get(uint32_t ref, uint32_t tag, int32_t id, void *out, int32_t size, int32_t *actual)
{
    Collection c = s32_collection_host(ref);
    if (!c) return 0;
    SInt32 length = 0;
    if (GetCollectionItem(c, tag, id, &length, NULL) != noErr) return 0;
    if (actual) *actual = length;
    if (!out) return 1;
    if (length > size) {
        void *buffer = malloc((size_t)length);
        SInt32 n = length;
        OSErr err = GetCollectionItem(c, tag, id, &n, buffer);
        if (!err) memcpy(out, buffer, (size_t)size);
        free(buffer);
        return err == noErr;
    }
    SInt32 n = length;
    return GetCollectionItem(c, tag, id, &n, out) == noErr;
}

void s32_collection_add(uint32_t ref, uint32_t tag, int32_t id, const void *data, int32_t size)
{
    Collection c = s32_collection_host(ref);
    if (c) AddCollectionItem(c, tag, id, size, data);
}

static void *gptr(uint32_t address) { return address ? g2h(address) : NULL; }

BRIDGE(b_NewCollection) { R32(c, s32_collection_new()); }

BRIDGE(b_DisposeCollection) { s32_collection_dispose(A(c, 0)); }

BRIDGE(b_CloneCollection)
{
    struct gcollection *g = collection_for(A(c, 0));
    if (!g) {
        R32(c, 0);
        return;
    }
    CloneCollection(g->host);
    R32(c, g->ref);
}

BRIDGE(b_CountCollectionOwners)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, h ? (uint32_t)CountCollectionOwners(h) : 0);
}

BRIDGE(b_RetainCollection)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(h ? RetainCollection(h) : paramErr));
}

BRIDGE(b_ReleaseCollection)
{
    struct gcollection *g = collection_for(A(c, 0));
    if (!g) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    ItemCount count = GetCollectionRetainCount(g->host);
    OSStatus err = ReleaseCollection(g->host);
    if (count <= 1) collection_drop(g);
    R32(c, (uint32_t)err);
}

BRIDGE(b_GetCollectionRetainCount)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, h ? (uint32_t)GetCollectionRetainCount(h) : 0);
}

BRIDGE(b_CopyCollection)
{
    Collection src = s32_collection_host(A(c, 0));
    uint32_t to = A(c, 1) || !src ? A(c, 1) : s32_collection_new();
    Collection dst = s32_collection_host(to);
    R32(c, src && dst && CopyCollection(src, dst) ? to : 0);
}

BRIDGE(b_EmptyCollection)
{
    Collection h = s32_collection_host(A(c, 0));
    if (h) EmptyCollection(h);
}

BRIDGE(b_GetCollectionDefaultAttributes)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, h ? (uint32_t)GetCollectionDefaultAttributes(h) : 0);
}

BRIDGE(b_SetCollectionDefaultAttributes)
{
    Collection h = s32_collection_host(A(c, 0));
    if (h) SetCollectionDefaultAttributes(h, (SInt32)A(c, 1), (SInt32)A(c, 2));
}

BRIDGE(b_CountCollectionItems)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, h ? (uint32_t)CountCollectionItems(h) : 0);
}

BRIDGE(b_AddCollectionItem)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? AddCollectionItem(h, A(c, 1), (SInt32)A(c, 2), (SInt32)A(c, 3), gptr(A(c, 4)))
                                 : paramErr));
}

BRIDGE(b_GetCollectionItem)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? GetCollectionItem(h, A(c, 1), (SInt32)A(c, 2), gptr(A(c, 3)), gptr(A(c, 4)))
                                 : paramErr));
}

BRIDGE(b_RemoveCollectionItem)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? RemoveCollectionItem(h, A(c, 1), (SInt32)A(c, 2)) : paramErr));
}

BRIDGE(b_SetCollectionItemInfo)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? SetCollectionItemInfo(h, A(c, 1), (SInt32)A(c, 2), (SInt32)A(c, 3), (SInt32)A(c, 4))
                                 : paramErr));
}

BRIDGE(b_GetCollectionItemInfo)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? GetCollectionItemInfo(h, A(c, 1), (SInt32)A(c, 2), gptr(A(c, 3)), gptr(A(c, 4)),
                                                         gptr(A(c, 5)))
                                 : paramErr));
}

BRIDGE(b_ReplaceIndexedCollectionItem)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? ReplaceIndexedCollectionItem(h, (SInt32)A(c, 1), (SInt32)A(c, 2), gptr(A(c, 3)))
                                 : paramErr));
}

BRIDGE(b_GetIndexedCollectionItem)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? GetIndexedCollectionItem(h, (SInt32)A(c, 1), gptr(A(c, 2)), gptr(A(c, 3)))
                                 : paramErr));
}

BRIDGE(b_RemoveIndexedCollectionItem)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? RemoveIndexedCollectionItem(h, (SInt32)A(c, 1)) : paramErr));
}

BRIDGE(b_SetIndexedCollectionItemInfo)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? SetIndexedCollectionItemInfo(h, (SInt32)A(c, 1), (SInt32)A(c, 2), (SInt32)A(c, 3))
                                 : paramErr));
}

BRIDGE(b_GetIndexedCollectionItemInfo)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? GetIndexedCollectionItemInfo(h, (SInt32)A(c, 1), gptr(A(c, 2)), gptr(A(c, 3)),
                                                                gptr(A(c, 4)), gptr(A(c, 5)))
                                 : paramErr));
}

BRIDGE(b_CollectionTagExists)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, h ? (uint32_t)CollectionTagExists(h, A(c, 1)) : 0);
}

BRIDGE(b_CountCollectionTags)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, h ? (uint32_t)CountCollectionTags(h) : 0);
}

BRIDGE(b_GetIndexedCollectionTag)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? GetIndexedCollectionTag(h, (SInt32)A(c, 1), gptr(A(c, 2))) : paramErr));
}

BRIDGE(b_CountTaggedCollectionItems)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, h ? (uint32_t)CountTaggedCollectionItems(h, A(c, 1)) : 0);
}

BRIDGE(b_GetTaggedCollectionItem)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? GetTaggedCollectionItem(h, A(c, 1), (SInt32)A(c, 2), gptr(A(c, 3)), gptr(A(c, 4)))
                                 : paramErr));
}

BRIDGE(b_GetTaggedCollectionItemInfo)
{
    Collection h = s32_collection_host(A(c, 0));
    R32(c, (uint32_t)(int32_t)(h ? GetTaggedCollectionItemInfo(h, A(c, 1), (SInt32)A(c, 2), gptr(A(c, 3)),
                                                               gptr(A(c, 4)), gptr(A(c, 5)), gptr(A(c, 6)))
                                 : paramErr));
}

BRIDGE(b_PurgeCollection)
{
    Collection h = s32_collection_host(A(c, 0));
    if (h) PurgeCollection(h, (SInt32)A(c, 1), (SInt32)A(c, 2));
}

BRIDGE(b_PurgeCollectionTag)
{
    Collection h = s32_collection_host(A(c, 0));
    if (h) PurgeCollectionTag(h, A(c, 1));
}

static const struct bridge_def defs[] = {
    BFN("_NewCollection", b_NewCollection),
    BFN("_DisposeCollection", b_DisposeCollection),
    BFN("_CloneCollection", b_CloneCollection),
    BFN("_CountCollectionOwners", b_CountCollectionOwners),
    BFN("_RetainCollection", b_RetainCollection),
    BFN("_ReleaseCollection", b_ReleaseCollection),
    BFN("_GetCollectionRetainCount", b_GetCollectionRetainCount),
    BFN("_CopyCollection", b_CopyCollection),
    BFN("_EmptyCollection", b_EmptyCollection),
    BFN("_GetCollectionDefaultAttributes", b_GetCollectionDefaultAttributes),
    BFN("_SetCollectionDefaultAttributes", b_SetCollectionDefaultAttributes),
    BFN("_CountCollectionItems", b_CountCollectionItems),
    BFN("_AddCollectionItem", b_AddCollectionItem),
    BFN("_GetCollectionItem", b_GetCollectionItem),
    BFN("_RemoveCollectionItem", b_RemoveCollectionItem),
    BFN("_SetCollectionItemInfo", b_SetCollectionItemInfo),
    BFN("_GetCollectionItemInfo", b_GetCollectionItemInfo),
    BFN("_ReplaceIndexedCollectionItem", b_ReplaceIndexedCollectionItem),
    BFN("_GetIndexedCollectionItem", b_GetIndexedCollectionItem),
    BFN("_RemoveIndexedCollectionItem", b_RemoveIndexedCollectionItem),
    BFN("_SetIndexedCollectionItemInfo", b_SetIndexedCollectionItemInfo),
    BFN("_GetIndexedCollectionItemInfo", b_GetIndexedCollectionItemInfo),
    BFN("_CollectionTagExists", b_CollectionTagExists),
    BFN("_CountCollectionTags", b_CountCollectionTags),
    BFN("_GetIndexedCollectionTag", b_GetIndexedCollectionTag),
    BFN("_CountTaggedCollectionItems", b_CountTaggedCollectionItems),
    BFN("_GetTaggedCollectionItem", b_GetTaggedCollectionItem),
    BFN("_GetTaggedCollectionItemInfo", b_GetTaggedCollectionItemInfo),
    BFN("_PurgeCollection", b_PurgeCollection),
    BFN("_PurgeCollectionTag", b_PurgeCollectionTag),
};

void bridge_carbon_collections_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
