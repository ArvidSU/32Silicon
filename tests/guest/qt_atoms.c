#include <stdio.h>
#include <string.h>
#include "qt_decls.h"

static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned be16(const unsigned char *p) { return (unsigned)(p[0] << 8 | p[1]); }

int main(void)
{
    QTAtomContainer c = NULL;
    printf("new %d size %ld\n", QTNewAtomContainer(&c), (long)GetHandleSize(c));
    unsigned char *bytes = (unsigned char *)*c;
    printf("root size %lu type %.4s id %lu children %u\n", be32(bytes + 12), (const char *)bytes + 16, be32(bytes + 20),
           be16(bytes + 26));

    QTAtom a = 0;
    printf("insert %d at %ld\n", QTInsertChild(c, kParentAtomIsContainer, 'abcd', 1, 0, 4, "WXYZ", &a), (long)a);
    bytes = (unsigned char *)*c;
    printf("size %ld, root size %lu, root children %u\n", (long)GetHandleSize(c), be32(bytes + 12), be16(bytes + 26));
    printf("child size %lu type %.4s id %lu children %u data %.4s\n", be32(bytes + 32), (const char *)bytes + 36,
           be32(bytes + 40), be16(bytes + 46), (const char *)bytes + 52);

    short index = 0;
    printf("count %d, found %d index %d\n", QTCountChildrenOfType(c, kParentAtomIsContainer, 'abcd'),
           QTFindChildByID(c, kParentAtomIsContainer, 'abcd', 1, &index) == a, index);
    long size = 0;
    Ptr data = NULL;
    printf("data ptr %d size %ld text %.4s\n", QTGetAtomDataPtr(c, a, &size, &data), size, data);

    QTAtom b = 0;
    QTInsertChild(c, kParentAtomIsContainer, 'abcd', 0, 0, 2, "hi", &b);
    QTAtomType type = 0;
    QTAtomID id = 0;
    QTGetAtomTypeAndID(c, b, &type, &id);
    printf("unique id %d, count %d\n", id != 0 && id != 1, QTCountChildrenOfType(c, kParentAtomIsContainer, 'abcd'));

    QTAtom first = 0;
    QTInsertChild(c, kParentAtomIsContainer, 'abcd', 7, 1, 1, "!", &first);
    QTAtomID first_id = 0;
    QTFindChildByIndex(c, kParentAtomIsContainer, 'abcd', 1, &first_id);
    printf("index 1 id %ld\n", (long)first_id);

    QTAtom parent = 0, child = 0, next = 0;
    QTInsertChild(c, kParentAtomIsContainer, 'prnt', 1, 0, 0, NULL, &parent);
    QTInsertChild(c, parent, 'chld', 5, 0, 2, "ok", &child);
    printf("nested count %d\n", QTCountChildrenOfType(c, parent, 'chld'));
    QTNextChildAnyType(c, parent, 0, &next);
    QTGetAtomTypeAndID(c, next, &type, &id);
    printf("first child %d type %c%c%c%c id %ld\n", next == child, (char)(type >> 24), (char)(type >> 16),
           (char)(type >> 8), (char)type, (long)id);

    QTSetAtomData(c, child, 5, "hello");
    char buffer[8] = {0};
    long actual = 0;
    OSErr err = QTCopyAtomDataToPtr(c, child, true, 8, buffer, &actual);
    printf("copy %d actual %ld text %.5s\n", err, actual, buffer);
    printf("exact size required %d\n", QTCopyAtomDataToPtr(c, child, false, 8, buffer, &actual) != noErr);

    QTRemoveAtom(c, QTFindChildByID(c, kParentAtomIsContainer, 'abcd', 7, NULL));
    printf("after remove count %d, id 1 still there %d\n", QTCountChildrenOfType(c, kParentAtomIsContainer, 'abcd'),
           QTFindChildByID(c, kParentAtomIsContainer, 'abcd', 1, NULL) != 0);
    printf("dispose %d\n", QTDisposeAtomContainer(c));
    return 0;
}
