#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>

typedef struct {
    UInt16 data[16];
    UInt16 mask[16];
    SInt16 v, h;
} Bits;
typedef Bits **CursorHandle;
extern CursorHandle GetCursor(short id);

static void type_text(ResType type, char *out)
{
    for (int k = 0; k < 4; ++k) out[k] = (char)(type >> (24 - 8 * k));
    out[4] = 0;
}

int main(void)
{
    printf("current file %d\n", CurResFile() != 0);
    CursorHandle drag = GetCursor(500);
    if (!drag) {
        printf("no cursor\n");
        return 1;
    }
    printf("cursor size %ld hot %d,%d row0 %04x row1 %04x mask0 %04x\n", (long)GetHandleSize((Handle)drag), (*drag)->v,
           (*drag)->h, (*drag)->data[0], (*drag)->data[1], (*drag)->mask[0]);
    printf("same handle %d\n", GetCursor(500) == drag);
    short id = 0;
    ResType type = 0;
    Str255 name;
    char text[5];
    GetResInfo((Handle)drag, &id, &type, name);
    type_text(type, text);
    printf("info %d %s %.*s error %d\n", id, text, name[0], (const char *)name + 1, ResError());
    Handle missing = GetResource('CURS', 999);
    printf("missing %d error %d\n", missing == NULL, ResError());
    Handle raw = Get1Resource('DATA', 128);
    unsigned char *bytes = raw ? (unsigned char *)*raw : NULL;
    printf("custom type kept as stored %d %02x%02x%02x%02x size %ld\n", raw != NULL, bytes ? bytes[0] : 0,
           bytes ? bytes[1] : 0, bytes ? bytes[2] : 0, bytes ? bytes[3] : 0, raw ? (long)GetHandleSize(raw) : 0L);
    Str255 s;
    GetIndString(s, 128, 2);
    printf("string 2 %.*s\n", s[0], (const char *)s + 1);
    GetIndString(s, 128, 9);
    printf("string 9 length %d\n", s[0]);
    ReleaseResource((Handle)drag);
    CursorHandle again = GetCursor(500);
    printf("reloaded %d row0 %04x\n", again != NULL, again ? (*again)->data[0] : 0);
    printf("ibeam %d\n", GetCursor(1) != NULL);
    return 0;
}
