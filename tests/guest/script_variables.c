// sdk: 10.6
// GetScriptManagerVariable, GetScriptVariable and their setters: the seven scripts of Mac OS X,
// their fonts, sizes, languages and names.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

int main(void)
{
    setbuf(stdout, 0);
    KeyboardLayoutRef us = NULL;
    KLGetKeyboardLayoutWithIdentifier(kKLUSKeyboard, &us);
    KLSetCurrentKeyboardLayout(us);
    short m[] = {smVersion, smMunged,   smEnabled,   smBidirect,    smFontForce,  smIntlForce,  smForced,
                 smDefault, smPrint,    smSysScript, smLastScript,  smKeyScript,  smSysRef,     smKeyCache,
                 smKeySwap, smGenFlags, smOverride,  smCharPortion, smDoubleByte, smRegionCode, smKeyDisableState};
    printf("manager:");
    for (int i = 0; i < 21; i++)
        printf(" %d=%ld", m[i], GetScriptManagerVariable(m[i]));
    printf("\n");
    short sel[] = {0,  2,  4,  6,  8,  10, 12, 14, 16, 18, 20, 22, 24, 26, 28,
                   30, 32, 34, 36, 38, 40, 42, 78, 80, 82, 84, 86, 88, 90, 92};
    for (int s = -3; s < 34; s++) {
        if (!GetScriptVariable(s, smScriptEnabled)) {
            printf("%d: off, version %ld sysfond %ld\n", s, GetScriptVariable(s, 0), GetScriptVariable(s, 12));
            continue;
        }
        printf("%d:", s);
        for (int i = 0; i < 30; i++)
            printf(" %d=%lx", sel[i], GetScriptVariable(s, sel[i]));
        const UInt8 *n = (void *)GetScriptVariable(s, smScriptName);
        if (n) {
            printf(" name");
            for (int i = 0; i <= n[0]; i++)
                printf(" %02x", n[i]);
        }
        printf("\n");
    }
    printf("get missing %ld %ld err %d\n", GetScriptVariable(0, 94), GetScriptVariable(0, 3), 0);
    SetScriptVariable(0, smScriptAppFond, 20);
    printf("app fond %lx size %lx\n", GetScriptVariable(0, smScriptAppFond), GetScriptVariable(0, smScriptAppFondSize));
    SetScriptVariable(0, smScriptAppFondSize, 0x30018);
    printf("app fond %lx size %lx pref %lx\n", GetScriptVariable(0, smScriptAppFond),
           GetScriptVariable(0, smScriptAppFondSize), GetScriptVariable(0, smScriptPrefFondSize));
    printf("GetScriptManagerVariable neg %ld odd %ld big %ld\n", GetScriptManagerVariable(-1),
           GetScriptManagerVariable(3), GetScriptManagerVariable(44));
    printf("set %d %d %d %d\n", (int)SetScriptManagerVariable(smEnabled, 3), (int)SetScriptManagerVariable(44, 3),
           (int)SetScriptVariable(0, 94, 3), (int)SetScriptVariable(0, 3, 3));
    printf("enabled %ld\n", GetScriptManagerVariable(smEnabled));
    printf("set %d %d %d\n", (int)SetScriptVariable(0, smScriptLang, 3), (int)SetScriptVariable(5, smScriptLang, 3),
           (int)SetScriptVariable(-1, smScriptLang, 3));
    printf("lang %ld\n", GetScriptVariable(0, smScriptLang));
    return 0;
}
