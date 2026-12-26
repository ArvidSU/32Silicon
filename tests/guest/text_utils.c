// sdk: 10.6
// Text Utilities, the Script Manager's sorting and tokenizing, number formatting, date
// conversions and small Operating System Utilities. The lines marked "doc" come from
// Inside Macintosh: Text (chapter 5, "Comparing Strings": CompareString and CompareText
// use the first-level ordering without case and diacriticals, then diacriticals, then
// case, uppercase first; IdenticalString and IdenticalText return 0 only for identical
// text; StringOrder compares scripts with ScriptOrder, then languages with LanguageOrder,
// the system script and language first; ReplaceText returns the number of replacements),
// because the 64-bit host answers 0 to all of them, and the processor speed, which the host cannot read on arm64 (it is the 2 GHz Gestalt gives). Every other line is what the host
// returns for the same call, run natively (clang -arch arm64). See
// docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

#if __LP64__
typedef const unsigned char *PS;
short RelString(PS, PS, Boolean, Boolean);
short relstring(const char *, const char *, Boolean, Boolean);
Boolean EqualString(PS, PS, Boolean, Boolean);
short CompareString(PS, PS, Handle);
short IdenticalString(PS, PS, Handle);
short CompareText(const void *, const void *, short, short, Handle);
short IdenticalText(const void *, const void *, short, short, Handle);
short StringOrder(PS, PS, short, short, short, short);
short TextOrder(const void *, const void *, short, short, short, short, short, short);
short LanguageOrder(short, short);
short ScriptOrder(short, short);
short CharacterType(Ptr, short, short);
short FontScript(void);
short IntlScript(void);
short GetSysDirection(void);
void SetSysDirection(short);
void StringToNum(PS, long *);
Boolean FillParseTable(char *, short);
OSErr TransliterateText(Handle, Handle, short, long, short);
short ReplaceText(Handle, Handle, unsigned char *);
OSErr SetScriptManagerVariable(short, long);
long GetScriptManagerVariable(short);
Handle GetIntlResource(short);
void GetIntlResourceTable(short, short, Handle *, long *, long *);
long BitAnd(long, long);
long BitOr(long, long);
long BitXor(long, long);
long BitNot(long);
long BitShift(long, short);
OSStatus ConvertLocalTimeToUTC(UInt32, UInt32 *);
OSStatus ConvertUTCToLocalTime(UInt32, UInt32 *);
OSStatus SetUTCDateTime(const UTCDateTime *, OptionBits);
OSStatus GetUTCDateTime(UTCDateTime *, OptionBits);
OSStatus GetLocalDateTime(LocalDateTime *, OptionBits);
OSStatus ConvertLocalToUTCDateTime(const LocalDateTime *, UTCDateTime *);
OSStatus ConvertUTCToLocalDateTime(const UTCDateTime *, LocalDateTime *);
void ReadLocation(MachineLocation *);
short CurrentProcessorSpeed(void);
short BatteryCount(void);
Boolean IsMetric(void);
void SysBreakStr(PS);
typedef short TT;
#pragma pack(push, 2)
typedef struct {
    TT theToken;
    Ptr position;
    long length;
    StringPtr stringPosition;
} TokRec;
typedef struct {
    Ptr source;
    long sourceLength;
    Ptr tokenList;
    long tokenLength;
    long tokenCount;
    Ptr stringList;
    long stringLength;
    long stringCount;
    Boolean doString, doAppend, doAlphanumeric, doNest;
    TT leftDelims[2], rightDelims[2], leftComment[4], rightComment[4], escapeCode, decimalCode;
    Handle itlResource;
    long reserved[8];
} TokBlock;
#pragma pack(pop)
short IntlTokenize(TokBlock *);
#else
typedef TokenRec TokRec;
typedef TokenBlock TokBlock;
#endif

static const unsigned char *P(const char *s)
{
    static unsigned char buffers[8][256];
    static int next;
    unsigned char *b = buffers[next++ & 7];
    b[0] = (unsigned char)strlen(s);
    memcpy(b + 1, s, b[0]);
    return b;
}

static int pos(Ptr p, const char *base) { return (int)(p - base); }

static int fallback_calls;

static OSStatus hash_fallback(UniChar *src, ByteCount src_len, ByteCount *src_used, TextPtr dst, ByteCount dst_len,
                              ByteCount *dst_used, LogicalAddress info, ConstUnicodeMappingPtr mapping)
{
    ++fallback_calls;
    if (dst_len < 1) return kTECOutputBufferFullStatus;
    dst[0] = '#';
    *src_used = 2;
    *dst_used = 1;
    return noErr;
}

int main(void)
{
    printf("relstring %d %d %d %d\n", RelString(P("abc"), P("ABC"), false, false), RelString(P("abc"), P("ABC"), true, false),
           RelString(P("abd"), P("abc"), false, false), RelString(P("\x8e"), P("e"), false, false));
    printf("relstring c %d equal %d %d %d\n", relstring("abc", "abd", false, false), EqualString(P("abc"), P("ABC"), false, false),
           EqualString(P("abc"), P("ABC"), true, false), EqualString(P("\x8e"), P("e"), false, false));
    printf("doc compare %d %d %d %d %d\n", CompareString(P("abc"), P("ABD"), NULL), CompareString(P("b"), P("a"), NULL),
           CompareString(P("abc"), P("ABC"), NULL), CompareString(P("r\x8esum\x8e"), P("resume"), NULL),
           CompareString(P("same"), P("same"), NULL));
    printf("doc identical %d %d text %d %d %d\n", IdenticalString(P("abc"), P("ABC"), NULL),
           IdenticalString(P("abc"), P("abc"), NULL), CompareText("abc", "abd", 3, 3, NULL), IdenticalText("abc", "abc", 3, 3, NULL),
           IdenticalText("abc", "abcd", 3, 4, NULL));
    printf("doc order %d %d %d %d script %d %d %d lang %d %d\n", StringOrder(P("abc"), P("abd"), 0, 0, 0, 0),
           StringOrder(P("zzz"), P("aaa"), 0, 1, 0, 0), StringOrder(P("zzz"), P("aaa"), 0, 0, 0, 3),
           TextOrder("b", "a", 1, 1, 0, 0, 0, 0), ScriptOrder(0, 1), ScriptOrder(3, 2), ScriptOrder(2, 2), LanguageOrder(0, 1),
           LanguageOrder(5, 5));
    printf("chartype %d %d %d\n", CharacterType("A1 ", 0, 0), CharacterType("A1 ", 1, 0), CharacterType("A1 ", 2, 0));
    char table[256];
    memset(table, 7, sizeof(table));
    Boolean filled = FillParseTable(table, 0);
    int zeros = 0;
    for (int k = 0; k < 256; ++k) zeros += table[k] == 0;
    printf("parse table %d zeros %d\n", filled, zeros);
    printf("scripts %d %d direction %d", FontScript(), IntlScript(), GetSysDirection());
    SetSysDirection(-1);
    printf(" set %d", GetSysDirection());
    SetSysDirection(0);
    printf("\n");
    long n = 0;
    StringToNum(P("-1234"), &n);
    printf("string to num %ld\n", n);
    Handle i0 = GetIntlResource(0), i0b = GetIntlResource(0), i4 = GetIntlResource(4);
    printf("intl %d same %d size %d itl4 %d\n", i0 != NULL, i0 == i0b, (int)GetHandleSize(i0), i4 != NULL);
    Handle table_handle = NULL;
    long off = 0, len = 0;
    GetIntlResourceTable(smRoman, smWordSelectTable, &table_handle, &off, &len);
    printf("intl table %d offset %d length %d\n", table_handle != NULL, off > 0, len > 0);
    Handle src = NewHandle(5), dst = NewHandle(0);
    memcpy(*src, "HeLLo", 5);
    OSErr err = TransliterateText(src, dst, (short)(smTransAscii | smTransUpper), smMaskAll, smRoman);
    printf("transliterate %d %.*s\n", err, (int)GetHandleSize(dst), *dst);
    Handle base = NewHandle(5), sub = NewHandle(2);
    memcpy(*base, "a-b-c", 5);
    memcpy(*sub, "XY", 2);
    unsigned char key[16] = "\001-";
    short replaced = ReplaceText(base, sub, key);
    printf("doc replace %d %.*s\n", replaced, (int)GetHandleSize(base), *base);

    static char source[] = "abc 12.5+(x)";
    TokRec tokens[32];
    char strings[256];
    TokBlock tb;
    memset(&tb, 0, sizeof(tb));
    tb.source = source;
    tb.sourceLength = (long)strlen(source);
    tb.tokenList = (Ptr)tokens;
    tb.tokenLength = 32;
    tb.stringList = strings;
    tb.stringLength = 256;
    tb.doString = true;
    tb.leftDelims[0] = 23;
    tb.rightDelims[0] = 24;
    tb.leftComment[0] = -1;
    tb.rightComment[0] = -1;
    tb.escapeCode = -1;
    tb.decimalCode = 36;
    tb.itlResource = i4;
    short tr = IntlTokenize(&tb);
    printf("tokenize %d count %d strings %d\n", tr, (int)tb.tokenCount, (int)tb.stringCount);
    for (int k = 0; k < tb.tokenCount && k < 32; ++k)
        printf(" token %d at %d length %d string %d %.*s\n", tokens[k].theToken, pos(tokens[k].position, source),
               (int)tokens[k].length, (int)((char *)tokens[k].stringPosition - strings), tokens[k].stringPosition[0],
               (char *)tokens[k].stringPosition + 1);

    printf("bits %d %d %d %d %d %d\n", (int)BitAnd(12, 10), (int)BitOr(12, 10), (int)BitXor(12, 10), (int)BitNot(0),
           (int)BitShift(1, 4), (int)BitShift(256, -4));
    wide a = {0, 5}, b = {0, 7}, c = {-1, 0};
    printf("wide %d %d %d\n", WideCompare(&a, &b), WideCompare(&b, &a), WideCompare(&c, &a));
    SInt8 byte = 127;
    SInt8 old = IncrementAtomic8(&byte);
    printf("atomic8 %d %d", old, byte);
    old = DecrementAtomic8(&byte);
    printf(" %d %d\n", old, byte);

    UInt32 utc = 0, back = 0;
    ConvertLocalTimeToUTC(3000000000u, &utc);
    ConvertUTCToLocalTime(utc, &back);
    printf("time round trip %d\n", back == 3000000000u);
    LocalDateTime local, local2;
    UTCDateTime u;
    GetLocalDateTime(&local, 0);
    ConvertLocalToUTCDateTime(&local, &u);
    ConvertUTCToLocalDateTime(&u, &local2);
    printf("datetime round trip %d\n", local.lowSeconds == local2.lowSeconds && local.highSeconds == local2.highSeconds);
    UTCDateTime now;
    GetUTCDateTime(&now, 0);
    MachineLocation loc;
    ReadLocation(&loc);
    long delta = loc.u.gmtDelta & 0x00FFFFFF;
    if (delta & 0x00800000) delta |= ~0x00FFFFFFL;
    long diff = (long)local.lowSeconds - (long)now.lowSeconds;
    printf("location delta matches %d\n", diff - delta >= -2 && diff - delta <= 2);
    printf("doc set utc %d\n", (int)SetUTCDateTime(&now, 0));
    printf("doc speed %d battery %d metric %d\n", CurrentProcessorSpeed() > 0, BatteryCount() >= 0, IsMetric() <= 1);
    printf("layouts %d %d %d\n", KBGetLayoutType(40) == kKeyboardANSI, KBGetLayoutType(41) == kKeyboardISO,
           KBGetLayoutType(42) == kKeyboardJIS);
    UnicodeMapping map = {kTextEncodingUnicodeDefault, kTextEncodingMacRoman, kUnicodeUseLatestMapping};
    UnicodeToTextInfo u2t = NULL;
    printf("u2t %d", (int)CreateUnicodeToTextInfo(&map, &u2t));
    UniChar uni[] = {'h', 0xE9, 'l', 0x2603, 'o'};
    ByteOffset in_offsets[2] = {2, 6}, out_offsets[2] = {0, 0};
    ItemCount out_count = 0;
    ByteCount read = 0, written = 0;
    char text[16] = {0};
    OSStatus terr = ConvertFromUnicodeToText(u2t, sizeof(uni), uni, kUnicodeLooseMappingsMask, 2, in_offsets, &out_count,
                                             out_offsets, sizeof(text), &read, &written, text);
    printf(" convert %d read %d written %d first %02x offsets %d %d %d\n", (int)terr, (int)read, (int)written,
           (unsigned char)text[1], (int)out_count, (int)out_offsets[0], (int)out_offsets[1]);
    printf("fallback %d", (int)SetFallbackUnicodeToText(u2t, hash_fallback, kUnicodeFallbackCustomOnly, NULL));
    ResetUnicodeToTextInfo(u2t);
    memset(text, 0, sizeof(text));
    terr = ConvertFromUnicodeToText(u2t, sizeof(uni), uni, kUnicodeUseFallbacksMask, 0, NULL, NULL, NULL, sizeof(text), &read,
                                    &written, text);
    printf(" convert %d written %d", (int)terr, (int)written);
    for (ByteCount k = 0; k < written; ++k) printf(" %02x", (unsigned char)text[k]);
    printf(" called %d\n", fallback_calls > 0);
    UnicodeMapping ascii = {kTextEncodingUnicodeDefault, kTextEncodingUS_ASCII, kUnicodeUseLatestMapping};
    printf("change %d", (int)ChangeUnicodeToTextInfo(u2t, &ascii));
    terr = ConvertFromUnicodeToText(u2t, 2, uni, 0, 0, NULL, NULL, NULL, sizeof(text), &read, &written, text);
    printf(" ascii %d %d\n", (int)terr, (int)written);
    DisposeUnicodeToTextInfo(&u2t);
    SysBreakStr(P("test break"));
    printf("debugger continued\n");
    return 0;
}
