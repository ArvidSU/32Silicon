// The ICU calls RegexKitLite makes. Expected output is the program built natively for arm64.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unicode/uregex.h>
#include <unicode/ustring.h>

static UChar *wide(const char *text)
{
    size_t length = strlen(text);
    UChar *out = malloc((length + 1) * sizeof(UChar));
    for (size_t k = 0; k <= length; ++k) out[k] = (unsigned char)text[k];
    return out;
}

static void show(const UChar *text, int32_t length)
{
    for (int32_t k = 0; k < length; ++k) putchar(text[k] < 128 ? text[k] : '?');
}

int main(void)
{
    UErrorCode status = U_ZERO_ERROR;
    UParseError where;
    UChar *pattern = wide("(\\w+)=(\\d+)"), *text = wide("one=1, two=22; three=333.");
    printf("length %d %d\n", u_strlen(pattern), u_strlen(text));
    URegularExpression *regex = uregex_open(pattern, -1, UREGEX_CASE_INSENSITIVE, &where, &status);
    printf("open %d %s\n", regex != NULL, u_errorName(status));
    printf("groups %d\n", uregex_groupCount(regex, &status));
    uregex_setText(regex, text, u_strlen(text), &status);
    while (uregex_findNext(regex, &status)) {
        for (int group = 0; group <= 2; ++group) {
            int32_t start = uregex_start(regex, group, &status), end = uregex_end(regex, group, &status);
            printf("%d-%d ", start, end);
            show(text + start, end - start);
            printf(group < 2 ? " | " : "\n");
        }
    }
    printf("find from 5: %d at %d\n", uregex_find(regex, 5, &status), uregex_start(regex, 0, &status));
    printf("group 9: %d", uregex_start(regex, 9, &status));
    printf(" %s\n", u_errorName(status));

    status = U_ZERO_ERROR;
    URegularExpression *copy = uregex_clone(regex, &status);
    uregex_close(regex);
    UChar *replacement = wide("$2:$1"), out[64], *next = out;
    int32_t room = 64, total = 0;
    uregex_setText(copy, text, -1, &status);
    uregex_reset(copy, 0, &status);
    while (uregex_findNext(copy, &status)) total += uregex_appendReplacement(copy, replacement, -1, &next, &room, &status);
    total += uregex_appendTail(copy, &next, &room, &status);
    printf("replaced %d room %d moved %d %s: ", total, room, (int)(next - out), u_errorName(status));
    show(out, total);
    printf("\n");

    next = out;
    room = 3;
    total = 0;
    uregex_reset(copy, 0, &status);
    while (uregex_findNext(copy, &status)) total += uregex_appendReplacement(copy, replacement, -1, &next, &room, &status);
    printf("too small %d room %d moved %d %s\n", total, room, (int)(next - out), u_errorName(status));
    uregex_close(copy);

    status = U_ZERO_ERROR;
    UChar *broken = wide("ab(c");
    regex = uregex_open(broken, -1, 0, &where, &status);
    printf("broken %d %s line %d offset %d\n", regex != NULL, u_errorName(status), where.line, where.offset);
    status = U_ZERO_ERROR;
    printf("nothing %d %s\n", uregex_findNext(NULL, &status), u_errorName(status));
    uregex_close(NULL);

    status = U_ZERO_ERROR;
    UChar *line = wide("FILE \"Colonize.bin\" BINARY"), *cue = wide("FILE\\s+(?:\"(.+)\"|(\\S+))\\s+[A-Z]+");
    regex = uregex_open(cue, -1, 0, NULL, &status);
    uregex_setText(regex, line, -1, &status);
    printf("cue %d", uregex_find(regex, 0, &status));
    printf(" %d-%d", uregex_start(regex, 1, &status), uregex_end(regex, 1, &status));
    printf(" unmatched %d %s\n", uregex_start(regex, 2, &status), u_errorName(status));
    uregex_close(regex);
    return 0;
}
