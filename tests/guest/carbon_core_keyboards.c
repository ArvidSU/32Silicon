// sdk: 10.6
// Keyboard Layout Services (Keyboards.h) and LocaleGetRegionLanguageName (MacLocales.h).
// Expected results come from the MacOSX10.6.sdk Keyboards.h comments and the Carbon
// Keyboard Layout Services Reference: layouts are indexed from 0 to the count minus 1;
// kKLUSKeyboard (0) "All systems support this keyboard layout"; KLGetKeyboardLayoutWithName
// takes "the nonlocalized keyboard layout name"; references from the Get calls are not
// released; the property tags and the kinds kKLKCHRuchrKind, kKLKCHRKind, kKLuchrKind.
// Mac OS X 10.7 stores the identifier, group and kind themselves, not pointers to them, and
// answers resNotFound for what it does not have. LocaleGetRegionLanguageName returns "the name
// of the corresponding language in that language and in the non-Unicode Mac OS text encoding
// used for that region" (the Carbon Locale Utilities Reference). The layouts installed
// on the machine vary, so the checks are relations; KLSetCurrentKeyboardLayout must not
// change the host's input source. See docs/specs/carbon-core.md, Phase 3.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void show_pascal(const char *label, ConstStr255Param s)
{
    printf("%s", label);
    for (int k = 1; k <= s[0]; ++k) printf("%c", s[k] >= 0x20 && s[k] < 0x7f ? s[k] : '?');
    printf(" (");
    for (int k = 1; k <= s[0]; ++k) printf("%s%02x", k > 1 ? " " : "", s[k]);
    printf(")\n");
}

int main(void)
{
    CFIndex count = 0;
    OSStatus err = KLGetKeyboardLayoutCount(&count);
    printf("count %d at least one %d\n", (int)err, count >= 1);
    KeyboardLayoutRef refs[256];
    int distinct = 1, all_set = 1;
    CFIndex n = count < 256 ? count : 256;
    for (CFIndex k = 0; k < n; ++k) {
        refs[k] = NULL;
        KLGetKeyboardLayoutAtIndex(k, &refs[k]);
        if (!refs[k]) all_set = 0;
        for (CFIndex j = 0; j < k; ++j) {
            if (refs[j] == refs[k]) distinct = 0;
        }
    }
    printf("refs set %d distinct %d\n", all_set, distinct);
    KeyboardLayoutRef again = NULL;
    if (n) KLGetKeyboardLayoutAtIndex(0, &again);
    printf("index 0 stable %d\n", n && again == refs[0]);

    KeyboardLayoutRef current = NULL;
    err = KLGetCurrentKeyboardLayout(&current);
    int listed = 0;
    for (CFIndex k = 0; k < n; ++k) listed |= refs[k] == current;
    printf("current %d is one of the listed layouts %d\n", (int)err, listed);
    const void *kind = NULL, *uchr = NULL, *ident = NULL, *name = NULL, *localized = NULL;
    err = KLGetKeyboardLayoutProperty(current, kKLKind, &kind);
    printf("kind %d uchr kind %d\n", (int)err, kind == (const void *)kKLuchrKind);
    err = KLGetKeyboardLayoutProperty(current, kKLuchrData, &uchr);
    printf("uchr %d set %d\n", (int)err, uchr != NULL);
    err = KLGetKeyboardLayoutProperty(current, kKLIdentifier, &ident);
    SInt32 current_id = (SInt32)ident;
    KeyboardLayoutRef by_id = NULL;
    OSStatus err2 = KLGetKeyboardLayoutWithIdentifier(current_id, &by_id);
    printf("identifier %d, lookup by it %d same %d\n", (int)err, (int)err2, by_id == current);

    CFStringRef names[] = {CFSTR("U.S."), CFSTR("French"), CFSTR("German"), CFSTR("British"), CFSTR("Russian"),
                           CFSTR("Greek"), CFSTR("British-PC")};
    for (int k = 0; k < 7; ++k) {
        KeyboardLayoutRef layout = NULL;
        const void *id = NULL, *group = NULL, *language = NULL, *kchr = NULL;
        KLGetKeyboardLayoutWithName(names[k], &layout);
        KLGetKeyboardLayoutProperty(layout, kKLIdentifier, &id);
        KLGetKeyboardLayoutProperty(layout, kKLGroupIdentifier, &group);
        KLGetKeyboardLayoutProperty(layout, kKLLanguageCode, &language);
        err = KLGetKeyboardLayoutProperty(layout, kKLKCHRData, &kchr);
        char code[16] = "";
        if (language) CFStringGetCString((CFStringRef)language, code, sizeof(code), kCFStringEncodingUTF8);
        printf("layout %d: id %d group %d language %s KCHR %d set %d\n", k, (int)id, (int)group, code, (int)err,
               kchr != NULL);
    }

    KeyboardLayoutRef us = NULL;
    err = KLGetKeyboardLayoutWithIdentifier(kKLUSKeyboard, &us);
    printf("U.S. layout %d set %d\n", (int)err, us != NULL);
    err = KLGetKeyboardLayoutProperty(us, kKLName, &name);
    char text[256] = "";
    if (name) CFStringGetCString((CFStringRef)name, text, sizeof(text), kCFStringEncodingUTF8);
    printf("U.S. name %d %s\n", (int)err, text);
    err = KLGetKeyboardLayoutProperty(us, kKLLocalizedName, &localized);
    printf("localized name %d set %d\n", (int)err, localized != NULL && CFStringGetLength((CFStringRef)localized) > 0);
    KeyboardLayoutRef by_name = NULL;
    err = KLGetKeyboardLayoutWithName(name ? (CFStringRef)name : CFSTR("U.S."), &by_name);
    printf("by name %d same %d\n", (int)err, by_name == us);
    by_name = (KeyboardLayoutRef)1;
    err = KLGetKeyboardLayoutWithName(CFSTR("No Such Layout 32"), &by_name);
    printf("unknown name %d NULL %d\n", (int)err, by_name == NULL);
    err = KLGetKeyboardLayoutWithIdentifier(-32000, &by_id);
    printf("unknown identifier %d NULL %d\n", (int)err, by_id == NULL);
    const void *value = NULL;
    printf("unknown property %d\n", (int)KLGetKeyboardLayoutProperty(us, 77, &value));

    err = KLSetCurrentKeyboardLayout(us);
    KeyboardLayoutRef now = NULL;
    KLGetCurrentKeyboardLayout(&now);
    printf("set current %d now U.S. %d\n", (int)err, now == us);
    KLSetCurrentKeyboardLayout(current);
    KLGetCurrentKeyboardLayout(&now);
    printf("restored %d\n", now == current);

    Str255 language;
    err = LocaleGetRegionLanguageName(verUS, language);
    printf("us %d ", (int)err);
    show_pascal("", language);
    err = LocaleGetRegionLanguageName(verFrance, language);
    printf("france %d ", (int)err);
    show_pascal("", language);
    err = LocaleGetRegionLanguageName(verGermany, language);
    printf("germany %d ", (int)err);
    show_pascal("", language);
    err = LocaleGetRegionLanguageName(verJapan, language);
    printf("japan %d ", (int)err);
    show_pascal("", language);
    printf("invalid region %d\n", (int)LocaleGetRegionLanguageName(32000, language));
    printf("NULL name %d\n", (int)LocaleGetRegionLanguageName(verUS, NULL));
    return 0;
}
