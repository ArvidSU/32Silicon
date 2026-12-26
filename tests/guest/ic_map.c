// sdk: 10.6
// Internet Config calls that work on the caller's data: a file-mapping database built in a
// handle (add, count, index, get, set, delete, look up by name and by type and creator),
// URL parsing and making a GURL event, and reading preferences. Nothing is written to the
// user's Internet Config preferences and no event is sent. Expected output is the host
// running the same program natively (clang -arch arm64). See
// docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void pstr(unsigned char *out, const char *s)
{
    out[0] = (unsigned char)strlen(s);
    memcpy(out + 1, s, out[0]);
}

static const unsigned char *P(const char *s)
{
    static unsigned char bufs[4][256];
    static int next;
    unsigned char *b = bufs[next++ & 3];
    pstr(b, s);
    return b;
}

static void entry(ICMapEntry *e, const char *ext, OSType type, OSType creator, const char *name)
{
    memset(e, 0, sizeof(*e));
    e->fixedLength = kICMapFixedLength;
    e->fileType = type;
    e->fileCreator = creator;
    e->flags = kICMapBinaryMask;
    pstr(e->extension, ext);
    pstr(e->creatorAppName, "App");
    pstr(e->MIMEType, "application/x-test");
    pstr(e->entryName, name);
}

static void show(const char *label, OSStatus err, const ICMapEntry *e)
{
    printf("%s %d", label, (int)err);
    if (!err)
        printf(" %.*s %.4s %.*s", e->extension[0], (const char *)e->extension + 1, (const char *)&e->fileType,
               e->entryName[0], (const char *)e->entryName + 1);
    printf("\n");
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    ICInstance inst = NULL;
    ICStart(&inst, 'S32t');
    Handle map = NewHandle(0);
    ICMapEntry e, got;
    long count = -1;
    printf("empty count %d", (int)ICCountMapEntries(inst, map, &count));
    printf(" %ld\n", count);
    entry(&e, ".abc", 'ABCD', 'abcd', "Alpha");
    printf("add %d", (int)ICAddMapEntry(inst, map, &e));
    entry(&e, ".xyz", 'XYZW', 'xyzw', "Omega");
    printf(" add %d size %d\n", (int)ICAddMapEntry(inst, map, &e), GetHandleSize(map) > 0);
    ICCountMapEntries(inst, map, &count);
    printf("count %ld\n", count);
    long pos = -1, pos2 = -1;
    show("index 1", ICGetIndMapEntry(inst, map, 1, &pos, &got), &got);
    show("index 2", ICGetIndMapEntry(inst, map, 2, &pos2, &got), &got);
    printf("positions %ld %d\n", pos, pos2 > pos);
    show("index 3", ICGetIndMapEntry(inst, map, 3, &pos, &got), &got);
    show("get", ICGetMapEntry(inst, map, pos2, &got), &got);
    show("by name", ICMapEntriesFilename(inst, map, P("file.xyz"), &got), &got);
    show("by name missing", ICMapEntriesFilename(inst, map, P("file.none"), &got), &got);
    show("by type", ICMapEntriesTypeCreator(inst, map, 'ABCD', 'abcd', P("thing"), &got), &got);
    ICGetIndMapEntry(inst, map, 1, &pos, &got);
    entry(&e, ".abd", 'ABCE', 'abcd', "Beta");
    printf("set %d", (int)ICSetMapEntry(inst, map, pos, &e));
    show(" now", ICGetIndMapEntry(inst, map, 1, &pos, &got), &got);
    printf("delete %d", (int)ICDeleteMapEntry(inst, map, pos));
    ICCountMapEntries(inst, map, &count);
    show(" left", ICGetIndMapEntry(inst, map, 1, &pos, &got), &got);
    printf("count after delete %ld\n", count);

    const char *text = "see http://example.com/x for more";
    long start = 0, end = (long)strlen(text);
    Handle url = NewHandle(0);
    printf("parse %d %ld %ld %d\n", (int)ICParseURL(inst, P("http"), text, (long)strlen(text), &start, &end, url), start, end,
           (int)GetHandleSize(url));
    start = end = 8;
    printf("parse at %d %ld %ld %d %.*s\n", (int)ICParseURL(inst, P("http"), text, (long)strlen(text), &start, &end, url),
           start, end, (int)GetHandleSize(url), (int)GetHandleSize(url), *url);
    AppleEvent ev = {typeNull, NULL};
    printf("gurl %d", (int)ICCreateGURLEvent(inst, 'MACS', url, &ev));
    DescType type = 0;
    Size size = 0;
    char buf[64] = {0};
    AEGetAttributePtr(&ev, keyEventClassAttr, typeType, &type, buf, 4, &size);
    printf(" class %.4s", buf);
    AEGetAttributePtr(&ev, keyEventIDAttr, typeType, &type, buf, 4, &size);
    printf(" id %.4s", buf);
    memset(buf, 0, sizeof(buf));
    AEGetParamPtr(&ev, keyDirectObject, typeChar, &type, buf, sizeof(buf) - 1, &size);
    printf(" direct %s\n", buf);
    AEDisposeDesc(&ev);

    Handle pref = NewHandle(0);
    ICAttr attr = 0;
    printf("find missing %d\n", (int)ICFindPrefHandle(inst, P("S32NoSuchPreference"), &attr, pref));
    Handle got_pref = NULL;
    OSStatus err = ICGetPrefHandle(inst, P("S32NoSuchPreference"), &attr, &got_pref);
    printf("get missing %d handle %d size %d\n", (int)err, got_pref != NULL, got_pref ? (int)GetHandleSize(got_pref) : -1);
    ICStop(inst);
    return 0;
}
