// sdk: 10.6
// The Open Scripting Architecture and AppleScript calls (OSA.h, OSAGeneric.h,
// AppleScript.h) on scripts that touch nothing outside the process: arithmetic, handlers,
// properties, contexts, compile errors, storing and loading, the generic component and an
// active proc. Expected output is the host running the same program natively (clang -arch
// arm64). See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void text(const char *label, const AEDesc *d)
{
    char buf[128] = {0};
    AEDesc t = {typeNull, NULL};
    if (AECoerceDesc(d, typeChar, &t) == noErr) AEGetDescData(&t, buf, sizeof(buf) - 1);
    AEDisposeDesc(&t);
    printf("%s %s\n", label, buf);
}

static int active_calls;

static OSErr active(SRefCon refcon)
{
    ++active_calls;
    return noErr;
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    ComponentInstance as = OpenDefaultComponent(kOSAComponentType, kAppleScriptSubtype);
    printf("open %d\n", as != NULL);
    AEDesc src, out = {typeNull, NULL};
    AECreateDesc(typeChar, "6 * 7", 5, &src);
    OSAID script = kOSANullScript, value = kOSANullScript;
    printf("compile %d", (int)OSACompile(as, &src, kOSAModeNull, &script));
    printf(" execute %d", (int)OSAExecute(as, script, kOSANullScript, kOSAModeNull, &value));
    OSADisplay(as, value, typeChar, kOSAModeNull, &out);
    text(" display", &out);
    AEDisposeDesc(&out);
    OSACoerceToDesc(as, value, typeSInt32, kOSAModeNull, &out);
    SInt32 n = 0;
    AEGetDescData(&out, &n, 4);
    printf("coerce to desc %d\n", (int)n);
    AEDisposeDesc(&out);
    OSAGetSource(as, script, typeChar, &out);
    text("source", &out);
    AEDisposeDesc(&out);
    long info = -1;
    printf("script info %d compiled %ld\n", (int)OSAGetScriptInfo(as, script, kOSACanGetSource, &info), info);
    AEDesc bad;
    AECreateDesc(typeChar, "1 +", 3, &bad);
    OSAID broken = kOSANullScript;
    OSAError err = OSACompile(as, &bad, kOSAModeNull, &broken);
    printf("syntax error %d\n", (int)err);
    OSAScriptError(as, kOSAErrorNumber, typeSInt32, &out);
    AEGetDescData(&out, &n, 4);
    printf("error number %d\n", (int)n);
    AEDisposeDesc(&out);
    AECreateDesc(typeChar, "\"a\" & \"b\"", 9, &src);
    printf("do script %d", (int)OSADoScript(as, &src, kOSANullScript, typeChar, kOSAModeNull, &out));
    text("", &out);
    AEDisposeDesc(&out);
    AECreateDesc(typeChar, "property x : 5\non twice(v)\nreturn v * 2\nend twice", 46, &src);
    OSAID context = kOSANullScript;
    printf("compile context %d", (int)OSACompile(as, &src, kOSAModeCompileIntoContext, &context));
    OSAExecute(as, context, kOSANullScript, kOSAModeNull, &value);
    AEDescList names = {typeNull, NULL};
    long count = 0;
    OSAGetHandlerNames(as, kOSAModeNull, context, &names);
    AECountItems(&names, &count);
    printf(" handlers %ld", count);
    AEDisposeDesc(&names);
    OSAGetPropertyNames(as, kOSAModeNull, context, &names);
    AECountItems(&names, &count);
    printf(" properties %d\n", count > 0);
    AEDisposeDesc(&names);
    AEDesc prop;
    AECreateDesc(typeChar, "x", 1, &prop);
    OSAID pv = kOSANullScript;
    printf("get property %d", (int)OSAGetProperty(as, kOSAModeNull, context, &prop, &pv));
    OSADisplay(as, pv, typeChar, kOSAModeNull, &out);
    text("", &out);
    AEDisposeDesc(&out);
    AECreateDesc(typeChar, "twice(21)", 9, &src);
    OSAID result = kOSANullScript;
    printf("execute in context %d", (int)OSACompileExecute(as, &src, context, kOSAModeNull, &result));
    OSADisplay(as, result, typeChar, kOSAModeNull, &out);
    text("", &out);
    AEDisposeDesc(&out);
    AEDesc stored = {typeNull, NULL};
    printf("store %d", (int)OSAStore(as, script, typeOSAGenericStorage, kOSAModeNull, &stored));
    DescType storage = 0;
    printf(" storage type %d", (int)OSAGetStorageType(stored.dataHandle, &storage));
    printf(" is ascr %d", storage == kAppleScriptSubtype);
    OSAID loaded = kOSANullScript;
    printf(" load %d", (int)OSALoad(as, &stored, kOSAModeNull, &loaded));
    OSAExecute(as, loaded, kOSANullScript, kOSAModeNull, &value);
    OSADisplay(as, value, typeChar, kOSAModeNull, &out);
    text(" result", &out);
    AEDisposeDesc(&out);
    AEDisposeDesc(&stored);
    OSAID copy = kOSANullScript;
    printf("copy id %d dispose %d bad id %d\n", (int)OSACopyID(as, script, &copy), (int)OSADispose(as, copy),
           (int)OSADispose(as, 0x7ffffff0));
    OSAScriptingComponentName(as, &out);
    text("component name", &out);
    AEDisposeDesc(&out);
    short dialect = -1;
    printf("dialect %d", (int)OSAGetCurrentDialect(as, &dialect));
    printf(" %d\n", dialect >= 0);
    printf("set active %d", (int)OSASetActiveProc(as, active, 0));
    AECreateDesc(typeChar, "set s to 0\nrepeat with i from 1 to 20000\nset s to s + i\nend repeat\ns", 66, &src);
    OSAID sum = kOSANullScript;
    printf(" run %d", (int)OSACompileExecute(as, &src, kOSANullScript, kOSAModeNull, &sum));
    OSADisplay(as, sum, typeChar, kOSAModeNull, &out);
    text("", &out);
    AEDisposeDesc(&out);
    printf("active called %d\n", active_calls > 0);
    OSAActiveUPP got = NULL;
    SRefCon refcon = 0;
    OSAGetActiveProc(as, &got, &refcon);
    printf("get active same %d\n", got == active);
    ComponentInstance generic = OpenDefaultComponent(kOSAComponentType, kOSAGenericScriptingComponentSubtype);
    ScriptingComponentSelector def = 0;
    printf("generic %d default %d", generic != NULL, (int)OSAGetDefaultScriptingComponent(generic, &def));
    printf(" is ascr %d", def == kAppleScriptSubtype);
    ComponentInstance sub = NULL;
    printf(" sub %d %d", (int)OSAGetScriptingComponent(generic, kAppleScriptSubtype, &sub), sub != NULL);
    AECreateDesc(typeChar, "10 - 4", 6, &src);
    OSAID gid = kOSANullScript;
    OSACompile(generic, &src, kOSAModeNull, &gid);
    OSAID real = gid;
    ComponentInstance exact = NULL;
    printf(" real %d", (int)OSAGenericToRealID(generic, &real, &exact));
    OSAExecute(exact, real, kOSANullScript, kOSAModeNull, &value);
    OSADisplay(exact, value, typeChar, kOSAModeNull, &out);
    text("", &out);
    AEDisposeDesc(&out);
    CloseComponent(generic);
    CloseComponent(as);
    return 0;
}
