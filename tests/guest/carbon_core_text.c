// sdk: 10.6
// Text utilities (TextUtils.h). Expected results come from Inside Macintosh: Text,
// chapter 5 "Text Utilities": UpperString converts lowercase characters $00-$D8 by the
// file-system rules of Table 5-2 and strips diacritical marks when diacSensitive is false;
// FindWordBreaks of "This is it" at offset 0 is (0, 4); FindScriptRun reports the Roman
// script (0) and a length of at least 1; GetString returns the 'STR ' resource's own
// handle, not a copy; NewString sizes the handle by the string's length; SetString
// resizes it. The MacOSX10.6.sdk TextUtils.h says c2pstrcpy and p2cstrcpy allow in-place
// conversion. The Roman-script case and diacritic changes of UppercaseText,
// LowercaseText, StripDiacritics and UppercaseStripDiacritics are the Mac Roman
// character pairs (Inside Macintosh: Text, appendix A, the Standard Roman character
// set). HGetState's resource bit comes from the MacMemory.h kHandleIsResourceBit.
// Resource files are made only under $TMPDIR. See docs/specs/carbon-core.md, Phase 1.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned char zeros[300];

static void hex(const char *label, const unsigned char *bytes, int n)
{
    printf("%s", label);
    for (int k = 0; k < n; ++k) printf(" %02x", bytes[k]);
    printf("\n");
}

static void words(const char *text, short offset, Boolean leading)
{
    OffsetTable offsets;
    memset(offsets, 0xff, sizeof(offsets));
    FindWordBreaks((Ptr)text, (short)strlen(text), offset, leading, NULL, offsets, smRoman);
    printf("words of '%s' at %d%s: %d %d\n", text, offset, leading ? "" : " trailing", offsets[0].offFirst,
           offsets[0].offSecond);
}

int main(void)
{
    Str255 p;
    c2pstrcpy(p, "hello");
    hex("c2pstrcpy", p, 6);
    char c[300];
    p2cstrcpy(c, p);
    printf("p2cstrcpy %s %d\n", c, (int)strlen(c));
    char in_place[300] = "in place";
    c2pstrcpy((StringPtr)in_place, in_place);
    hex("c2pstrcpy in place", (unsigned char *)in_place, 9);
    p2cstrcpy(in_place, (StringPtr)in_place);
    printf("p2cstrcpy in place %s\n", in_place);
    char long_c[400];
    memset(long_c, 'x', 300);
    long_c[300] = 0;
    c2pstrcpy(p, long_c);
    printf("long c string kept to %d\n", p[0]);
    char cs[16] = "abc";
    StringPtr ps = C2PStr(cs);
    printf("C2PStr same buffer %d", ps == (StringPtr)cs);
    hex("", ps, 4);
    Ptr back = P2CStr(ps);
    printf("P2CStr same buffer %d %s\n", back == (Ptr)cs, back);

    StringHandle h = NewString("\005abcde");
    printf("NewString size %d", h ? (int)GetHandleSize((Handle)h) : -1);
    hex("", h ? *h : zeros, 6);
    SetString(h, "\012abcdefghij");
    printf("SetString bigger size %d", h ? (int)GetHandleSize((Handle)h) : -1);
    hex("", h ? *h : zeros, 11);
    SetString(h, "\002xy");
    printf("SetString smaller size %d", h ? (int)GetHandleSize((Handle)h) : -1);
    hex("", h ? *h : zeros, 3);
    if (h) DisposeHandle((Handle)h);

    FSSpec spec;
    char path[1024];
    snprintf(path, sizeof(path), "%s/cc-text.rsrc", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    unlink(path);
    FSRef parent;
    FSCatalogInfo info;
    FSPathMakeRef((const UInt8 *)(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp"), &parent, NULL);
    FSGetCatalogInfo(&parent, kFSCatInfoNodeID, &info, NULL, NULL, NULL);
    FSMakeFSSpec(-100, (long)info.nodeID, "\014cc-text.rsrc", &spec);
    short saved = CurResFile();
    FSpCreateResFile(&spec, 'S32c', 'rsrc', smSystemScript);
    short file = FSpOpenResFile(&spec, fsRdWrPerm);
    printf("resource file %d\n", file > 0);
    Handle str = NewHandle(0);
    PtrToXHand("\007Greeter", str, 8);
    AddResource(str, 'STR ', 300, "\0");
    printf("added resource state has the resource bit %d\n", (HGetState(str) & 0x20) != 0);
    WriteResource(str);
    StringHandle got = GetString(300);
    printf("GetString is the resource handle %d", got == (StringHandle)str);
    hex("", got ? *got : zeros, 8);
    printf("GetString twice same %d, missing %s\n", GetString(300) == got, GetString(301) ? "found" : "NULL");
    DetachResource(str);
    printf("detached clears the resource bit %d\n", (HGetState(str) & 0x20) == 0);
    CloseResFile(file);
    UseResFile(saved);

    unsigned char upper[] = {14, 'c', 'a', 'f', 0x8e, ' ', 0x8a, 0x8f, 0x96, 0xbf, 0xcf, 0xd8, 0xa7, 0x87, '1'};
    unsigned char copy[16];
    memcpy(copy, upper, sizeof(upper));
    UpperString(copy, true);
    hex("UpperString keeping marks", copy + 1, copy[0]);
    memcpy(copy, upper, sizeof(upper));
    UpperString(copy, false);
    hex("UpperString stripping marks", copy + 1, copy[0]);
    char cupper[] = {'c', 'a', 'f', (char)0x8e, 0};
    upperstring(cupper, true);
    hex("upperstring", (unsigned char *)cupper, 4);

    unsigned char text[] = {'C', 'a', 'f', 0x8e, ' ', 0x8f, 0x9a, 0xa7, 0xbe, '9'};
    unsigned char t[16];
    memcpy(t, text, sizeof(text));
    UppercaseText((Ptr)t, sizeof(text), smRoman);
    hex("UppercaseText", t, sizeof(text));
    memcpy(t, text, sizeof(text));
    LowercaseText((Ptr)t, sizeof(text), smRoman);
    hex("LowercaseText", t, sizeof(text));
    unsigned char marks[] = {0x8e, 0x83, 0x96, 0x84, 0x9a, 'a', 0xa7};
    memcpy(t, marks, sizeof(marks));
    StripDiacritics((Ptr)t, sizeof(marks), smRoman);
    hex("StripDiacritics", t, sizeof(marks));
    memcpy(t, marks, sizeof(marks));
    UppercaseStripDiacritics((Ptr)t, sizeof(marks), smRoman);
    hex("UppercaseStripDiacritics", t, sizeof(marks));
    memcpy(t, text, sizeof(text));
    UppercaseText((Ptr)t, 3, smSystemScript);
    hex("UppercaseText first 3, system script", t, sizeof(text));

    words("This is it", 0, true);
    words("This is it", 2, true);
    words("This is it", 4, true);
    words("This is it", 5, true);
    words("This is it", 7, false);
    words("This is it", 9, true);

    long used = 0;
    ScriptRunStatus run = FindScriptRun("Hello", 5, &used);
    printf("script run %d variant %d used %ld\n", run.script, run.runVariant, used);
    return 0;
}
