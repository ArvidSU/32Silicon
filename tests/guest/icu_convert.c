// The ICU text converters, which the eON games use. Expected output is the program built natively for arm64.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unicode/uchar.h>
#include <unicode/ustring.h>

/* the SDK has no ucnv.h */
typedef struct UConverter UConverter;
typedef void (*action)(void);
void u_init(UErrorCode *status);
void u_cleanup(void);
UConverter *ucnv_open(const char *name, UErrorCode *status);
void ucnv_close(UConverter *converter);
void ucnv_reset(UConverter *converter);
const char *ucnv_getName(const UConverter *converter, UErrorCode *status);
int8_t ucnv_getMinCharSize(const UConverter *converter);
int8_t ucnv_getMaxCharSize(const UConverter *converter);
int32_t ucnv_fromUChars(UConverter *, char *, int32_t, const UChar *, int32_t, UErrorCode *);
int32_t ucnv_toUChars(UConverter *, UChar *, int32_t, const char *, int32_t, UErrorCode *);
void ucnv_fromUnicode(UConverter *, char **, const char *, const UChar **, const UChar *, int32_t *, UBool, UErrorCode *);
void ucnv_toUnicode(UConverter *, UChar **, const UChar *, const char **, const char *, int32_t *, UBool, UErrorCode *);
int32_t ucnv_convert(const char *, const char *, char *, int32_t, const char *, int32_t, UErrorCode *);
void ucnv_setFallback(UConverter *, UBool);
UBool ucnv_usesFallback(const UConverter *);
void ucnv_setSubstChars(UConverter *, const char *, int8_t, UErrorCode *);
void ucnv_getSubstChars(const UConverter *, char *, int8_t *, UErrorCode *);
void ucnv_setFromUCallBack(UConverter *, action, const void *, action *, const void **, UErrorCode *);
void ucnv_setToUCallBack(UConverter *, action, const void *, action *, const void **, UErrorCode *);
void UCNV_FROM_U_CALLBACK_STOP(void), UCNV_FROM_U_CALLBACK_SKIP(void), UCNV_FROM_U_CALLBACK_SUBSTITUTE(void),
    UCNV_FROM_U_CALLBACK_ESCAPE(void), UCNV_TO_U_CALLBACK_STOP(void), UCNV_TO_U_CALLBACK_SKIP(void),
    UCNV_TO_U_CALLBACK_SUBSTITUTE(void);

static const char *from_name(action a)
{
    return a == UCNV_FROM_U_CALLBACK_STOP ? "stop" : a == UCNV_FROM_U_CALLBACK_SKIP ? "skip"
         : a == UCNV_FROM_U_CALLBACK_SUBSTITUTE ? "substitute" : a == UCNV_FROM_U_CALLBACK_ESCAPE ? "escape" : "?";
}

static void bytes(const char *what, const char *text, int32_t length, UErrorCode status)
{
    printf("%s: %d", what, length);
    for (int32_t k = 0; k < length && k < 40; ++k) printf(" %02x", (unsigned char)text[k]);
    printf(" %s\n", u_errorName(status));
}

int main(void)
{
    static const UChar text[] = {'d', 0xe9, 'j', 0xe0, ' ', 0x20ac, ' ', 0x3042, '!', 0};
    UErrorCode status = U_ZERO_ERROR;
    char out[80];
    UChar wide[80];
    u_init(&status);
    printf("init %s, case %x %x %x\n", u_errorName(status), u_toupper(0xe9), u_tolower(0x416), u_toupper('1'));

    UConverter *latin = ucnv_open("windows-1252", &status);
    printf("open %d %s %s min %d max %d\n", latin != NULL, u_errorName(status), ucnv_getName(latin, &status),
           ucnv_getMinCharSize(latin), ucnv_getMaxCharSize(latin));
    int32_t n = ucnv_fromUChars(latin, out, sizeof(out), text, -1, &status);
    bytes("usual", out, n, status);

    action old = NULL;
    const void *context = "";
    ucnv_setFromUCallBack(latin, UCNV_FROM_U_CALLBACK_SKIP, NULL, &old, &context, &status);
    printf("before: %s, context %d\n", from_name(old), context != NULL);
    bytes("skip", out, ucnv_fromUChars(latin, out, sizeof(out), text, -1, &status), status);

    ucnv_setFromUCallBack(latin, UCNV_FROM_U_CALLBACK_ESCAPE, "J", &old, NULL, &status);
    printf("before: %s\n", from_name(old));
    n = ucnv_fromUChars(latin, out, sizeof(out), text, -1, &status);
    printf("escape: %d %.*s\n", n, 6, out + 7);

    ucnv_setSubstChars(latin, "#", 1, &status);
    ucnv_setFromUCallBack(latin, UCNV_FROM_U_CALLBACK_SUBSTITUTE, NULL, NULL, NULL, &status);
    bytes("substitute", out, ucnv_fromUChars(latin, out, sizeof(out), text, -1, &status), status);
    int8_t room = 8;
    ucnv_getSubstChars(latin, out, &room, &status);
    printf("substitute with %d %c\n", room, out[0]);

    ucnv_setFromUCallBack(latin, UCNV_FROM_U_CALLBACK_STOP, NULL, &old, NULL, &status);
    n = ucnv_fromUChars(latin, out, sizeof(out), text, -1, &status);
    printf("stop: %s\n", u_errorName(status));
    status = U_ZERO_ERROR;
    n = ucnv_fromUChars(latin, NULL, 0, text, 4, &status);
    printf("measure: %d %s\n", n, u_errorName(status));
    status = U_ZERO_ERROR;
    ucnv_setFallback(latin, 1);
    printf("fallback %d\n", ucnv_usesFallback(latin));
    ucnv_close(latin);

    UConverter *utf8 = ucnv_open("UTF-8", &status);
    n = ucnv_toUChars(utf8, wide, 80, "d\xc3\xa9j\xc3\xa0 \xe2\x82\xac", -1, &status);
    printf("to wide: %d %x %x %s\n", n, wide[1], wide[5], u_errorName(status));
    ucnv_setToUCallBack(utf8, UCNV_TO_U_CALLBACK_SKIP, NULL, &old, NULL, &status);
    printf("before: %d\n", old == UCNV_TO_U_CALLBACK_SUBSTITUTE);
    n = ucnv_toUChars(utf8, wide, 80, "a\xff" "b", 3, &status);
    printf("skip bad: %d %c%c %s\n", n, wide[0], wide[1], u_errorName(status));
    ucnv_setToUCallBack(utf8, UCNV_TO_U_CALLBACK_STOP, NULL, NULL, NULL, &status);
    n = ucnv_toUChars(utf8, wide, 80, "a\xff" "b", 3, &status);
    printf("stop bad: %s\n", u_errorName(status));
    status = U_ZERO_ERROR;
    ucnv_reset(utf8);

    const UChar *from = text;
    char *to = out;
    ucnv_fromUnicode(utf8, &to, out + 6, &from, text + 9, NULL, 1, &status);
    printf("piece: %d chars, %d bytes, %s\n", (int)(from - text), (int)(to - out), u_errorName(status));
    status = U_ZERO_ERROR;
    ucnv_fromUnicode(utf8, &to, out + sizeof(out), &from, text + 9, NULL, 1, &status);
    bytes("whole", out, (int32_t)(to - out), status);
    const char *narrow = out;
    UChar *end = wide;
    ucnv_toUnicode(utf8, &end, wide + 80, &narrow, to, NULL, 1, &status);
    printf("back: %d %d %s\n", (int)(end - wide), memcmp(wide, text, 18), u_errorName(status));
    ucnv_close(utf8);

    n = ucnv_convert("UTF-8", "Shift_JIS", out, sizeof(out), "\x82\xa0", 2, &status);
    bytes("convert", out, n, status);
    status = U_ZERO_ERROR;
    printf("unknown name: %d", ucnv_open("no such charset", &status) != NULL);
    printf(" %s\n", u_errorName(status));
    u_cleanup();
    return 0;
}
