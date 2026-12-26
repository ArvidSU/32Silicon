// sdk: 10.6
/* QuickDraw Text phase 2: truncation and line breaking. docs/specs/text-drawing.md, "Phase 2".
   Expected output written from the documentation, not from a run:
   - Inside Macintosh: Text (1993), ch. 5 "Text Utilities": TruncString and TruncText (the string is made to
     fit the width in the current font; the truncation indicator is the ellipsis, Mac Roman 0xC9; results
     notTruncated 0, truncated 1, truncErr -1 when it cannot fit at all; TruncText updates the length),
     "Fitting a String Into a Screen Area" (Listing 5-2: the pathname example, 480 pixels for 40 characters
     of 12 pixels, end truncation gives "Mymac:myfolder:mysubfolder:myownfolder:..." and middle truncation
     "Mymac:myfolder:mysub...:myownfolder:myfile"; reproduced here with Monaco, whose characters all have
     one width), StyledLineBreak and "Finding Line Breaks" (smBreakOverflow 2 when the style run fits and
     textWidth is decreased by its width; smBreakWord 0 at a word boundary; smBreakChar 1 inside a word
     longer than the line on the first call of a line; a later call breaks before the word, which may be
     before textStart; spaces stay with the line, breaking after the last of them).
   - Inside Macintosh: Text, ch. 3 "QuickDraw Text", "Determining Where to Break the Line".
   The width left after a break and the string left by truncErr are Phase 2 decisions. */
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void pstr(Str255 out, const char *s)
{
    size_t n = strlen(s);
    out[0] = (unsigned char)n;
    memcpy(out + 1, s, n);
}

static int same(const unsigned char *p, const char *s)
{
    return p[0] == strlen(s) && !memcmp(p + 1, s, p[0]);
}

static void show(const char *label, short result, const unsigned char *p)
{
    printf("%s %d \"", label, result);
    for (int i = 1; i <= p[0]; ++i) {
        if (p[i] == 0xC9) printf("...");
        else putchar(p[i]);
    }
    printf("\"\n");
}

static short width_of(const unsigned char *bytes, int count) { return TextWidth(bytes, 0, (short)count); }

int main(void)
{
    Rect bounds;
    SetRect(&bounds, 0, 0, 64, 16);
    GWorldPtr world = NULL;
    if (NewGWorld(&world, 32, &bounds, NULL, NULL, 0) != noErr || !world) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(world, NULL);
    Str255 name, s;
    short geneva = 0, monaco = 0;
    pstr(name, "Geneva");
    GetFNum(name, &geneva);
    pstr(name, "Monaco");
    GetFNum(name, &monaco);
    TextFont(geneva);
    TextSize(12);
    TextFace(0);
    SetFractEnable(false);

    const char *hello = "Hello, world";
    const int n = (int)strlen(hello);
    pstr(s, hello);
    const short full = StringWidth(s);
    short result = TruncString(full, s, truncEnd);
    printf("fits: result %d, unchanged %d\n", result, same(s, hello));

    pstr(s, hello);
    const short narrow = full - 1;
    result = TruncString(narrow, s, truncEnd);
    int kept = s[0] - 1;
    int last = s[0] > 0 && s[s[0]] == 0xC9;
    int prefix = kept >= 0 && kept < n && !memcmp(s + 1, hello, (size_t)kept);
    unsigned char probe[260];
    memcpy(probe, hello, (size_t)(kept + 1 > 0 ? kept + 1 : 0));
    probe[kept + 1 > 0 ? kept + 1 : 0] = 0xC9;
    int longest = kept >= 0 && (kept + 1 >= n || width_of(probe, kept + 2) > narrow);
    printf("end: result %d, ellipsis last %d, fits %d, start kept %d, longest %d\n", result, last,
           StringWidth(s) <= narrow, prefix, longest);

    pstr(s, hello);
    result = TruncString(narrow, s, truncMiddle);
    int marks = 0, at = -1;
    for (int i = 1; i <= s[0]; ++i)
        if (s[i] == 0xC9) {
            ++marks;
            at = i - 1;
        }
    int front = at, back = at >= 0 ? s[0] - at - 1 : -1;
    int ends = at >= 0 && front + back < n && !memcmp(s + 1, hello, (size_t)front) &&
               !memcmp(s + at + 2, hello + n - back, (size_t)back);
    int balanced = front == back || front == back + 1;
    int grown_front = front == back;
    int m = 0;
    if (ends) {
        memcpy(probe, hello, (size_t)(front + grown_front));
        m = front + grown_front;
        probe[m++] = 0xC9;
        int b = back + !grown_front;
        memcpy(probe + m, hello + n - b, (size_t)b);
        m += b;
    }
    printf("middle: result %d, one ellipsis %d, fits %d, ends kept %d, balanced %d, longest %d\n", result, marks == 1,
           StringWidth(s) <= narrow, ends, balanced, ends && (m - 1 >= n || width_of(probe, m) > narrow));

    const short ellipsis = CharWidth(0xC9);
    pstr(s, hello);
    result = TruncString(ellipsis, s, truncEnd);
    printf("only the ellipsis fits: result %d, string is the ellipsis %d\n", result, s[0] == 1 && s[1] == 0xC9);
    pstr(s, hello);
    result = TruncString(ellipsis - 1, s, truncEnd);
    short middle_err = TruncString(ellipsis - 1, s, truncMiddle);
    printf("nothing fits: result %d %d, unchanged %d\n", result, middle_err, same(s, hello));

    Str255 end_string;
    pstr(end_string, hello);
    TruncString(narrow, end_string, truncEnd);
    char buffer[64];
    strcpy(buffer, hello);
    short length = (short)n;
    result = TruncText(narrow, buffer, &length, truncEnd);
    printf("trunc text: result %d, same as TruncString %d\n", result,
           length == end_string[0] && !memcmp(buffer, end_string + 1, (size_t)end_string[0]));
    strcpy(buffer, hello);
    length = (short)n;
    result = TruncText(full, buffer, &length, truncMiddle);
    printf("trunc text fits: result %d, length %d\n", result, length);

    TextFont(monaco);
    const char *path = "Mymac:myfolder:mysubfolder:myownfolder:myfile";
    const short em = CharWidth('m');
    int fixed = CharWidth(0xC9) == em;
    for (const char *p = path; *p; ++p)
        if (CharWidth(*p) != em) fixed = 0;
    printf("monaco fixed width %d\n", fixed && em > 0);
    pstr(s, path);
    result = TruncString(40 * em, s, truncEnd);
    show("pathname end", result, s);
    pstr(s, path);
    result = TruncString(40 * em, s, truncMiddle);
    show("pathname middle", result, s);
    TextFont(geneva);

    const char *words = "aaaa bbbb cccc";
    Fixed room = (Fixed)(TextWidth(words, 0, 14) + 5) << 16;
    SInt32 offset = 1;
    StyledLineBreakCode code = StyledLineBreak((Ptr)words, 14, 0, 14, 0, &room, &offset);
    printf("run fits: code %d, offset %d, width left %d\n", code, (int)offset, (int)(room >> 16));
    room = (Fixed)TextWidth(words, 0, 7) << 16;
    offset = 1;
    code = StyledLineBreak((Ptr)words, 14, 0, 14, 0, &room, &offset);
    printf("word break: code %d, offset %d, width left is what the break leaves %d\n", code, (int)offset,
           room == (Fixed)(TextWidth(words, 0, 7) - TextWidth(words, 0, 4)) << 16);
    const char *spaces = "aaaa    bbbb";
    room = (Fixed)TextWidth(spaces, 0, 5) << 16;
    offset = 1;
    code = StyledLineBreak((Ptr)spaces, 12, 0, 12, 0, &room, &offset);
    printf("spaces stay on the line: code %d, offset %d\n", code, (int)offset);
    const char *word = "aaaaaaaaaa";
    room = (Fixed)TextWidth(word, 0, 3) << 16;
    offset = 1;
    code = StyledLineBreak((Ptr)word, 10, 0, 10, 0, &room, &offset);
    printf("long word first on the line: code %d, offset %d, width left %d\n", code, (int)offset, (int)(room >> 16));
    room = (Fixed)TextWidth(word, 0, 3) << 16;
    offset = 0;
    code = StyledLineBreak((Ptr)word, 10, 0, 10, 0, &room, &offset);
    printf("long word later on the line: code %d, offset %d\n", code, (int)offset);
    const char *runs = "aaaa bbbbcccc";
    room = (Fixed)TextWidth(runs, 0, 9) << 16;
    offset = 1;
    code = StyledLineBreak((Ptr)runs, 13, 0, 7, 0, &room, &offset);
    int left_ok = room == (Fixed)TextWidth(runs, 7, 2) << 16;
    SInt32 first_offset = offset;
    offset = 0;
    StyledLineBreakCode second = StyledLineBreak((Ptr)runs, 13, 7, 13, 0, &room, &offset);
    printf("two style runs: first code %d offset %d width left %d, second code %d offset %d, width kept %d\n", code,
           (int)first_offset, left_ok, second, (int)offset, room == (Fixed)TextWidth(runs, 7, 2) << 16);
    return 0;
}
