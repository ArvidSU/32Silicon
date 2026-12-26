// sdk: 10.6
// Unicode collation keys, comparison without a collator, character properties and type selection.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static const UniChar words[][6] = {{'a', 'b', 'c'}, {'A', 'b', 'c'}, {0xe4, 'b', 'c'}, {'a', 'b', 'd'}, {'a', 'b'}, {'1', '0'}, {'9'}, {' ', 'a'}, {'a', '-', 'b'}, {0x65e5}, {'a', 0x308, 'b', 'c'}};
static const unsigned lengths[] = {3, 3, 3, 3, 2, 2, 1, 2, 3, 1, 4};
#define WORDS 11

static int sign(int v) { return v < 0 ? -1 : v > 0; }

int main(void)
{
    static const UCCollateOptions options[] = {0, kUCCollateCaseInsensitiveMask, kUCCollateDiacritInsensitiveMask, kUCCollateDigitsAsNumberMask,
                                               kUCCollatePunctuationSignificantMask, kUCCollateStandardOptions, kUCCollateComposeInsensitiveMask, kUCCollateWidthInsensitiveMask};
    for (unsigned o = 0; o < 8; ++o) {
        printf("default %x:", (int)options[o]);
        for (int a = 0; a < WORDS; ++a) {
            printf(" ");
            for (int b = 0; b < WORDS; ++b) {
                Boolean equal = 9;
                SInt32 order = 9;
                int err = UCCompareTextDefault(options[o], words[a], lengths[a], words[b], lengths[b], &equal, &order);
                if (err)
                    printf("(%d)", err);
                printf("%c", equal == 1 ? '=' : sign(order) < 0 ? '<' : sign(order) > 0 ? '>' : '~');
            }
        }
        printf("\n");
    }
    for (unsigned o = 0; o < 2; ++o) {
        printf("no locale %d:", o);
        for (int a = 0; a < WORDS; ++a) {
            printf(" ");
            for (int b = 0; b < WORDS; ++b) {
                Boolean equal = 9;
                SInt32 order = 9;
                int err = UCCompareTextNoLocale(o ? kUCCollateTypeHFSExtended << kUCCollateTypeShiftBits : 0, words[a], lengths[a], words[b], lengths[b], &equal, &order);
                if (err)
                    printf("(%d)", err);
                printf("%c", equal == 1 ? '=' : sign(order) < 0 ? '<' : sign(order) > 0 ? '>' : '~');
            }
        }
        printf("\n");
    }

    CollatorRef collator = NULL;
    int err = UCCreateCollator(NULL, 0, kUCCollateStandardOptions, &collator);
    static UCCollationValue keys[WORDS][256];
    ItemCount sizes[WORDS];
    printf("collator %d keys", err);
    for (int k = 0; k < WORDS; ++k) {
        sizes[k] = 0;
        err = UCGetCollationKey(collator, words[k], lengths[k], 256, &sizes[k], keys[k]);
        printf(" %d%s", err, sizes[k] > 0 && sizes[k] < 256 ? "" : "!");
    }
    printf("\n");
    for (int a = 0; a < WORDS; ++a) {
        for (int b = 0; b < WORDS; ++b) {
            Boolean equal = 9, same = 9;
            SInt32 order = 9, other = 9;
            err = UCCompareCollationKeys(keys[a], sizes[a], keys[b], sizes[b], &equal, &order);
            UCCompareText(collator, words[a], lengths[a], words[b], lengths[b], &same, &other);
            printf("%s%c%s", err ? "!" : "", equal == 1 ? '=' : sign(order) < 0 ? '<' : sign(order) > 0 ? '>' : '~', same == equal && sign(order) == sign(other) ? "" : "*");
        }
        printf(" ");
    }
    ItemCount small = 0;
    err = UCGetCollationKey(collator, words[0], 3, 2, &small, keys[0]);
    printf("\nroom for two %d", err);
    err = UCGetCollationKey(collator, words[0], 0, 256, &small, keys[0]);
    printf(" empty text %d\n", err);
    UCDisposeCollator(&collator);

    static const UniChar characters[] = {'a', 'A', '5', ' ', '\t', 0x301, 0x5d0, 0x661, 0x65e5, 0xd835, 0x20ac, '(', 0xe000, 0x378, 0xfb01};
    printf("properties");
    for (unsigned k = 0; k < 15; ++k) {
        UCCharPropertyValue category = 999, combining = 999, direction = 999, decimal = 999;
        err = UCGetCharProperty(characters + k, 1, kUCCharPropTypeGenlCategory, &category);
        printf(" %x:%d,%d", characters[k], err, (int)category);
        err = UCGetCharProperty(characters + k, 1, kUCCharPropTypeCombiningClass, &combining);
        printf(",%d,%d", err, (int)combining);
        err = UCGetCharProperty(characters + k, 1, kUCCharPropTypeBidiCategory, &direction);
        printf(",%d,%d", err, (int)direction);
        err = UCGetCharProperty(characters + k, 1, kUCCharPropTypeDecimalDigitValue, &decimal);
        printf(",%d,%d", err, (int)decimal);
    }
    static const UniChar pair[] = {0xd835, 0xdc00};
    UCCharPropertyValue category = 999;
    err = UCGetCharProperty(pair, 2, kUCCharPropTypeGenlCategory, &category);
    printf("\nsurrogates %d %d", err, (int)category);
    err = UCGetCharProperty(pair, 0, kUCCharPropTypeGenlCategory, &category);
    printf(" nothing %d", err);
    err = UCGetCharProperty(pair, 2, 99, &category);
    printf(" unknown property %d\n", err);

    UCTypeSelectRef select = NULL;
    UCTypeSelectCompareResult result = 99;
    Boolean updated = 9;
    printf("selector %d", (int)UCTypeSelectCreateSelector(NULL, 0, kUCCollateStandardOptions, &select));
    printf(" reset %d", UCTypeSelectWouldResetBuffer(select, CFSTR("a"), 1.0));
    err = UCTypeSelectCompare(select, CFSTR("apple"), &result);
    printf(" empty %d %d", err, result);
    err = UCTypeSelectAddKeyToSelector(select, CFSTR("b"), 1.0, &updated);
    printf(" add %d %d", err, updated);
    static CFStringRef const items[] = {CFSTR("apple"), CFSTR("Banana"), CFSTR("berry"), CFSTR("b"), CFSTR(""), CFSTR("cherry")};
    for (int k = 0; k < 6; ++k) {
        result = 99;
        err = UCTypeSelectCompare(select, items[k], &result);
        printf(" %d,%d", err, result);
    }
    printf(" would reset soon %d later %d", UCTypeSelectWouldResetBuffer(select, CFSTR("e"), 1.01), UCTypeSelectWouldResetBuffer(select, CFSTR("e"), 100.0));
    printf(" none %d\n", UCTypeSelectWouldResetBuffer(select, NULL, 1.01));
    err = UCTypeSelectAddKeyToSelector(select, CFSTR("e"), 1.01, &updated);
    printf("second key %d %d", err, updated);
    for (int k = 0; k < 6; ++k) {
        result = 99;
        err = UCTypeSelectCompare(select, items[k], &result);
        printf(" %d,%d", err, result);
    }
    printf(" flush %d", (int)UCTypeSelectFlushSelectorData(select));
    result = 99;
    err = UCTypeSelectCompare(select, items[2], &result);
    printf(" after %d %d", err, result);
    printf(" release %d %d\n", (int)UCTypeSelectReleaseSelector(&select), select == NULL);

    TypeSelectRecord record;
    TypeSelectClear(&record);
    EventRecord key = {keyDown, 'b', 1000, {0, 0}, 0};
    printf("classic %d", TypeSelectNewKey(&key, &record));
    static const char *const classic[] = {"\5apple", "\6Banana", "\1b", "\1B", "\6cherry", "\0"};
    for (int k = 0; k < 6; ++k)
        printf(" %d", TypeSelectCompare(&record, smRoman, (StringPtr)classic[k]));
    printf("\n");
    return 0;
}
