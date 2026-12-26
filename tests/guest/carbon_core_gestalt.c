// sdk: 10.6
// Gestalt selector functions (Gestalt.h): NewGestalt, ReplaceGestalt and how Gestalt
// calls them, plus the value calls that share the same table (NewGestaltValue,
// ReplaceGestaltValue, SetGestaltValue, DeleteGestaltValue).
// Sources: Inside Macintosh: Operating System Utilities, chapter 1 "Gestalt Manager"
// (NewGestalt, ReplaceGestalt, gestaltDupSelectorErr, gestaltUndefSelectorErr, the
// selector function's parameters); MacOSX10.6.sdk Gestalt.h header comments for the
// value calls; Mac OS X 10.7, where a failing Gestalt stores 0 and any selector can be
// deleted. See docs/specs/carbon-core.md, Phase 4.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>

static int calls;
static OSType last_selector;

static OSErr answer_42(OSType selector, SInt32 *response)
{
    ++calls;
    last_selector = selector;
    *response = 42;
    return noErr;
}

static SelectorFunctionUPP previous;
static SInt32 system_version;

/* Mac OS X 10.7 hands back a built-in selector's value where its function would be. */
static OSErr ask_previous(OSType selector, SInt32 *response)
{
    if ((SInt32)previous != system_version) return previous(selector, response);
    *response = system_version;
    return noErr;
}

static OSErr chained(OSType selector, SInt32 *response)
{
    SInt32 old = 0;
    OSErr err = previous ? ask_previous(selector, &old) : gestaltUndefSelectorErr;
    *response = err ? -1 : old + 1;
    return err;
}

static OSErr refuses(OSType selector, SInt32 *response)
{
    (void)selector;
    *response = 7;
    return gestaltUndefSelectorErr;
}

int main(void)
{
    SInt32 value = 0;
    OSErr err = Gestalt('S32t', &value);
    printf("undefined %d\n", err);

    err = NewGestalt('S32t', (SelectorFunctionUPP)answer_42);
    value = 0;
    OSErr got = Gestalt('S32t', &value);
    printf("new %d, gestalt %d value %d calls %d selector %s\n", err, got, (int)value, calls,
           last_selector == 'S32t' ? "S32t" : "?");
    printf("duplicate %d\n", NewGestalt('S32t', (SelectorFunctionUPP)answer_42));

    SelectorFunctionUPP old = NULL;
    err = ReplaceGestalt('S32t', (SelectorFunctionUPP)refuses, &old);
    printf("replace %d old is answer_42 %d\n", err, old == (SelectorFunctionUPP)answer_42);
    value = 0;
    got = Gestalt('S32t', &value);
    printf("refusing function %d value %d\n", got, (int)value);
    old = (SelectorFunctionUPP)1;
    err = ReplaceGestalt('S32u', (SelectorFunctionUPP)answer_42, &old);
    printf("replace undefined %d old %s\n", err, old == (SelectorFunctionUPP)1 ? "untouched" : old ? "set" : "NULL");

    SInt32 sysv = 0, chained_value = 0;
    Gestalt(gestaltSystemVersion, &sysv);
    system_version = sysv;
    previous = NULL;
    err = ReplaceGestalt(gestaltSystemVersion, (SelectorFunctionUPP)chained, &previous);
    printf("replace built-in %d old %s\n", err, previous ? "set" : "NULL");
    Gestalt(gestaltSystemVersion, &chained_value);
    printf("chained adds one %d\n", chained_value == sysv + 1);
    SInt32 direct = 0;
    if (previous) ask_previous(gestaltSystemVersion, &direct);
    printf("old function answers the built-in value %d\n", direct == sysv);
    SelectorFunctionUPP mine = NULL;
    if (previous) ReplaceGestalt(gestaltSystemVersion, previous, &mine);
    if ((SInt32)previous == sysv) ReplaceGestaltValue(gestaltSystemVersion, sysv);
    value = 0;
    Gestalt(gestaltSystemVersion, &value);
    printf("restored %d, got back chained %d\n", value == sysv, mine == (SelectorFunctionUPP)chained);

    err = NewGestaltValue('S32v', 100);
    value = 0;
    printf("new value %d", err);
    Gestalt('S32v', &value);
    printf(" -> %d\n", (int)value);
    printf("new value again %d\n", NewGestaltValue('S32v', 101));
    printf("replace value %d", ReplaceGestaltValue('S32v', 102));
    Gestalt('S32v', &value);
    printf(" -> %d\n", (int)value);
    printf("replace missing value %d\n", ReplaceGestaltValue('S32w', 1));
    printf("set value %d", SetGestaltValue('S32w', 103));
    Gestalt('S32w', &value);
    printf(" -> %d\n", (int)value);
    err = DeleteGestaltValue('S32w');
    got = Gestalt('S32w', &value);
    printf("delete %d, then %d, again %d\n", err, got, DeleteGestaltValue('S32w'));
    NewGestalt('S32f', (SelectorFunctionUPP)answer_42);
    err = DeleteGestaltValue('S32f');
    value = 0;
    got = Gestalt('S32f', &value);
    printf("delete a function selector %d, then %d %d\n", err, got, (int)value);
    return 0;
}
