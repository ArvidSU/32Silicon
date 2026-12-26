#include <errno.h>
#include <locale.h>
#include <runetype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <util.h>
#include <wchar.h>

static size_t next_rune(const char *text, wchar_t *rune, mbstate_t *state)
{
    size_t n = mbrtowc(rune, text, MB_CUR_MAX, state);
    if (n != (size_t)-1 && n != (size_t)-2) return n;
    memset(state, 0, sizeof(*state));
    *rune = _CurrentRuneLocale->__invalid_rune;
    return 1;
}

static char *rune_search(const char *text, int wanted, int last)
{
    mbstate_t state = {{0}};
    wchar_t rune;
    char *found = 0;
    for (size_t n; (n = next_rune(text, &rune, &state)); text += n)
        if (rune == wanted) {
            found = (char *)text;
            if (!last) break;
        }
    return found;
}

char *mbrune(const char *text, int rune) { return rune_search(text, rune, 0); }
char *mbrrune(const char *text, int rune) { return rune_search(text, rune, 1); }

char *mbmb(const char *text, char *pattern)
{
    mbstate_t state = {{0}};
    wchar_t rune;
    size_t length = strlen(pattern);
    if (!length) return (char *)text + strlen(text);
    for (size_t n; (n = next_rune(text, &rune, &state)); text += n)
        if (!strncmp(text, pattern, length)) return (char *)text;
    return 0;
}

long fgetrune(FILE *f)
{
    wint_t c = fgetwc(f);
    return c == WEOF ? EOF : (long)c;
}

int fputrune(int rune, FILE *f) { return fputwc(rune, f) == WEOF ? EOF : 0; }
int fungetrune(int rune, FILE *f) { return ungetwc(rune, f) == WEOF ? EOF : 0; }
void setinvalidrune(int rune) { _CurrentRuneLocale->__invalid_rune = rune; }

int setrunelocale(char *name)
{
    if (!name) return EFAULT;
    return setlocale(LC_CTYPE, name) ? 0 : ENOENT;
}

static int is_escaped(const char *line, const char *at, char escape)
{
    int count = 0;
    while (escape && at > line && *--at == escape) ++count;
    return count & 1;
}

char *fparseln(FILE *f, size_t *size, size_t *number, const char delimiters[3], int flags)
{
    const char *marks = delimiters ? delimiters : "\\\\#";
    const char escape = marks[0], joined = marks[1], comment = marks[2];
    char *line = 0;
    size_t length = 0;
    for (int more = 1; more;) {
        size_t count;
        more = 0;
        if (number) ++*number;
        char *part = fgetln(f, &count);
        if (!part) break;
        for (size_t k = 0; comment && k < count; ++k)
            if (part[k] == comment && !is_escaped(part, part + k, escape)) {
                count = k;
                more = !k && !line;
                break;
            }
        if (count && part[count - 1] == '\n') --count;
        if (count && joined && part[count - 1] == joined && !is_escaped(part, part + count - 1, escape)) {
            --count;
            more = 1;
        }
        if (!count && (line || more)) continue;
        char *grown = realloc(line, length + count + 1);
        if (!grown) {
            free(line);
            return 0;
        }
        line = grown;
        memcpy(line + length, part, count);
        length += count;
        line[length] = 0;
    }
    if (line && escape && (flags & FPARSELN_UNESCALL)) {
        char *to = line;
        for (const char *from = line; *from; *to++ = *from++) {
            char next = from[0] == escape ? from[1] : 0;
            if (!next) continue;
            int wanted = (next == comment ? FPARSELN_UNESCCOMM : 0) | (next == joined ? FPARSELN_UNESCCONT : 0) | (next == escape ? FPARSELN_UNESCESC : 0);
            if (flags & (wanted ? wanted : FPARSELN_UNESCREST)) ++from;
            else *to++ = *from++;
        }
        *to = 0;
        length = strlen(line);
    }
    if (size) *size = line ? length : 0;
    return line;
}
