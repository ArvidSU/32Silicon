// sdk: 10.6
// Collections: tags, indexes, attributes, reference counts, purging and flattening a part.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static void show(Collection c)
{
    int n = CountCollectionItems(c);
    printf("  %d items:", n);
    for (int k = 1; k <= n; ++k) {
        char text[32] = "";
        SInt32 size = sizeof(text), id = -1, attributes = -1;
        CollectionTag tag = 0;
        int err = GetIndexedCollectionItem(c, k, &size, text);
        int info = GetIndexedCollectionItemInfo(c, k, &tag, &id, NULL, &attributes);
        printf(" [%d,%d '%c%c%c%c' %d size %d attr %x %.*s]", err, info, (int)(tag >> 24) & 255, (int)(tag >> 16) & 255, (int)(tag >> 8) & 255,
               (int)tag & 255, (int)id, (int)size, (int)attributes, (int)size, text);
    }
    printf("\n");
}

static SInt32 stream_size, stream_at;
static char stream[4096];

static pascal OSErr flatten(SInt32 size, void *data, void *refcon)
{
    memcpy(stream + stream_size, data, size);
    stream_size += size;
    return (SInt32)refcon == 7 ? noErr : paramErr;
}

static pascal OSErr unflatten(SInt32 size, void *data, void *refcon)
{
    memcpy(data, stream + stream_at, size);
    stream_at += size;
    return noErr;
}

int main(void)
{
    Collection c = NewCollection(), copy;
    SInt32 size, attributes, id, index;
    CollectionTag tag;
    char buffer[32];
    printf("count %d retain count %d", (int)CountCollectionItems(c), (int)GetCollectionRetainCount(c));
    printf(" retain %d %d", RetainCollection(c), (int)GetCollectionRetainCount(c));
    printf(" release %d %d\n", ReleaseCollection(c), (int)GetCollectionRetainCount(c));
    printf("default attributes %x", (int)GetCollectionDefaultAttributes(c));
    SetCollectionDefaultAttributes(c, 0xFFFFFFFF, kCollectionUser3Mask | kCollectionPersistenceMask);
    printf(" set %x", (int)GetCollectionDefaultAttributes(c));
    printf(" add %d %d %d", AddCollectionItem(c, 'text', 1, 5, "first"), AddCollectionItem(c, 'text', 2, 6, "second"), AddCollectionItem(c, 'numb', 9, 0, NULL));
    SetCollectionDefaultAttributes(c, kCollectionUser3Mask, 0);
    printf(" clear one %x", (int)GetCollectionDefaultAttributes(c));
    SetCollectionDefaultAttributes(c, 0xFFFFFFFF, 0);
    printf(" clear %x\n", (int)GetCollectionDefaultAttributes(c));
    AddCollectionItem(c, 'aaaa', -4, 3, "neg");
    show(c);
    printf("tag exists %d %d\n", CollectionTagExists(c, 'text'), CollectionTagExists(c, 'none'));
    for (int k = 0; k <= 4; ++k) {
        tag = '----';
        int err = GetIndexedCollectionTag(c, k, &tag);
        printf(" tag %d %d %08x", k, err, (int)tag);
    }
    printf("\n");
    index = size = attributes = -1;
    int err = GetCollectionItemInfo(c, 'text', 2, &index, &size, &attributes);
    printf("info %d index %d size %d attributes %x", err, (int)index, (int)size, (int)attributes);
    index = size = attributes = -1;
    err = GetCollectionItemInfo(c, 'text', 3, &index, &size, &attributes);
    printf(", none %d %d %d %d\n", err, (int)index, (int)size, (int)attributes);
    printf("set info %d", SetCollectionItemInfo(c, 'text', 1, kCollectionLockMask | kCollectionUser0Mask, kCollectionLockMask | kCollectionUser0Mask));
    printf(" missing %d", SetCollectionItemInfo(c, 'text', 7, 1, 1));
    printf(" indexed %d", SetIndexedCollectionItemInfo(c, 1, kCollectionUser1Mask, kCollectionUser1Mask));
    printf(" out of range %d %d\n", SetIndexedCollectionItemInfo(c, 0, 1, 1), SetIndexedCollectionItemInfo(c, 99, 1, 1));
    show(c);
    index = 0;
    GetCollectionItemInfo(c, 'text', 1, &index, NULL, NULL);
    printf("replace a locked item %d", ReplaceIndexedCollectionItem(c, index, 3, "new"));
    printf(" by tag %d", AddCollectionItem(c, 'text', 1, 3, "new"));
    printf(" remove %d", RemoveIndexedCollectionItem(c, index));
    printf(" by tag %d\n", RemoveCollectionItem(c, 'text', 1));
    GetCollectionItemInfo(c, 'text', 2, &index, NULL, NULL);
    printf("replace %d", ReplaceIndexedCollectionItem(c, index, 3, "new"));
    printf(" out of range %d %d", ReplaceIndexedCollectionItem(c, 0, 3, "new"), ReplaceIndexedCollectionItem(c, 50, 3, "new"));
    printf(" remove out of range %d %d\n", RemoveIndexedCollectionItem(c, 0), RemoveIndexedCollectionItem(c, 50));
    size = 2;
    memset(buffer, 0, sizeof(buffer));
    err = GetIndexedCollectionItem(c, index, &size, buffer);
    printf("short buffer %d %d %s", err, (int)size, buffer);
    err = GetIndexedCollectionItem(c, index, &size, NULL);
    printf(" none %d %d", err, (int)size);
    printf(" out of range %d\n", GetIndexedCollectionItem(c, 0, &size, buffer));
    show(c);

    copy = CopyCollection(c, NULL);
    printf("copy retain count %d\n", (int)GetCollectionRetainCount(copy));
    SetCollectionItemInfo(copy, 'text', 1, kCollectionLockMask, 0);
    PurgeCollection(copy, kCollectionUser3Mask, kCollectionUser3Mask);
    printf("purge user 3\n");
    show(copy);
    PurgeCollectionTag(copy, 'none');
    PurgeCollectionTag(copy, 'aaaa');
    printf("purge tag\n");
    show(copy);
    printf("purge all\n");
    PurgeCollection(copy, 0, 0);
    show(copy);

    stream_size = stream_at = 0;
    printf("flatten part %d", FlattenPartialCollection(c, flatten, (void *)7, kCollectionLockMask, kCollectionLockMask));
    printf(" %d bytes", (int)stream_size);
    printf(" back %d\n", UnflattenCollection(copy, unflatten, NULL));
    show(copy);
    stream_size = stream_at = 0;
    printf("flatten %d", FlattenCollection(c, flatten, (void *)7));
    printf(" %d bytes", (int)stream_size);
    EmptyCollection(copy);
    printf(" back %d\n", UnflattenCollection(copy, unflatten, NULL));
    show(copy);
    stream_size = 0;
    printf("failing %d\n", FlattenCollection(c, flatten, (void *)8));
    id = 0;
    (void)id;
    DisposeCollection(copy);
    DisposeCollection(c);
    return 0;
}
