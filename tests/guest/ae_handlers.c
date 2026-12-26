// sdk: 10.6
// Apple Event Manager dispatch tables, the Object Support Library and AEPackObject.h, run
// the same way natively. Expected output is the host's own Apple Event Manager running this
// program (clang -arch arm64), which follows Inside Macintosh: Interapplication
// Communication, chapters 4 to 6, and the AEDataModel.h, AEObjects.h and AppleEvents.h
// comments. See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void code(const char *label, OSType t)
{
    printf("%s '%c%c%c%c'", label, (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
}

static void show(const char *label, const AEDesc *d)
{
    Handle h = NULL;
    OSStatus err = AEPrintDescToHandle(d, &h);
    printf("%s %d ", label, (int)err);
    if (!err && h) {
        printf("%.*s", (int)GetHandleSize(h), *h);
        DisposeHandle(h);
    }
    printf("\n");
}

static OSErr coerce_ptr(DescType type, const void *data, Size size, DescType to, SRefCon refcon, AEDesc *result)
{
    char buffer[64];
    int n = size < 63 ? (int)size : 63;
    for (int k = 0; k < n; ++k) buffer[k] = ((const char *)data)[n - 1 - k];
    code("coerce_ptr", type);
    code(" to", to);
    printf(" size %d refcon %d\n", (int)size, (int)(intptr_t)refcon);
    return AECreateDesc(to, buffer, n, result);
}

static OSErr coerce_desc(const AEDesc *from, DescType to, SRefCon refcon, AEDesc *result)
{
    long count = 0;
    AECountItems(from, &count);
    code("coerce_desc", from->descriptorType);
    code(" to", to);
    printf(" items %ld refcon %d\n", count, (int)(intptr_t)refcon);
    if (to == 'fail') return errAECoercionFail;
    SInt32 n = (SInt32)count * 100;
    return AECreateDesc(to, &n, 4, result);
}

static OSErr wild_coerce(DescType type, const void *data, Size size, DescType to, SRefCon refcon, AEDesc *result)
{
    code("wild_coerce", type);
    code(" to", to);
    printf("\n");
    return AECreateDesc(to, data, size, result);
}

static OSErr handler(const AppleEvent *event, AppleEvent *reply, SRefCon refcon)
{
    DescType t;
    OSType cls = 0, id = 0;
    Size n;
    AEGetAttributePtr(event, keyEventClassAttr, typeType, &t, &cls, 4, &n);
    AEGetAttributePtr(event, keyEventIDAttr, typeType, &t, &id, 4, &n);
    code("handler", cls);
    code("", id);
    printf(" refcon %d\n", (int)(intptr_t)refcon);
    return noErr;
}

static int predispatch_mode;

static OSErr predispatch(const AppleEvent *event, AppleEvent *reply, SRefCon refcon)
{
    OSType id = 0;
    DescType t;
    Size n;
    AEGetAttributePtr(event, keyEventIDAttr, typeType, &t, &id, 4, &n);
    code("predispatch", id);
    printf(" refcon %d mode %d\n", (int)(intptr_t)refcon, predispatch_mode);
    return predispatch_mode ? noErr : errAEEventNotHandled;
}

static const char *names[] = {"alpha", "beta", "gamma", "beta"};

struct token {
    OSType kind;
    SInt32 index;
};

static OSErr window_accessor(DescType want, const AEDesc *container, DescType cclass, DescType form,
                             const AEDesc *seld, AEDesc *value, SRefCon refcon)
{
    code("accessor want", want);
    code(" container", container->descriptorType);
    code(" class", cclass);
    code(" form", form);
    code(" seld", seld->descriptorType);
    printf(" refcon %d\n", (int)(intptr_t)refcon);
    struct token t = {'cwin', 0};
    if (form == formAbsolutePosition) {
        if (seld->descriptorType == typeAbsoluteOrdinal) {
            OSType ord = 0;
            AEGetDescData(seld, &ord, 4);
            code("  ordinal", ord);
            printf("\n");
            if (ord == kAEAll) {
                AECreateList(NULL, 0, false, value);
                for (SInt32 k = 1; k <= 4; ++k) {
                    struct token one = {'cwin', k};
                    AEPutPtr(value, 0, 'tokn', &one, sizeof(one));
                }
                return noErr;
            }
            t.index = ord == kAELast ? 4 : 1;
        } else {
            AEDesc n;
            if (AECoerceDesc(seld, typeSInt32, &n)) return errAECoercionFail;
            AEGetDescData(&n, &t.index, 4);
            AEDisposeDesc(&n);
            printf("  index %d\n", (int)t.index);
            if (t.index < 0) t.index += 5;
            if (t.index < 1 || t.index > 4) return errAENoSuchObject;
        }
    } else if (form == formName) {
        char name[32] = {0};
        AEDesc text;
        if (AECoerceDesc(seld, typeChar, &text)) return errAECoercionFail;
        AEGetDescData(&text, name, sizeof(name) - 1);
        AEDisposeDesc(&text);
        printf("  name %s\n", name);
        for (int k = 0; k < 4; ++k)
            if (!strcmp(names[k], name)) t.index = k + 1;
        if (!t.index) return errAENoSuchObject;
    } else if (form == formRange) {
        AEDesc star = {typeNull, NULL}, stop = {typeNull, NULL}, from = {typeNull, NULL};
        AEDesc ta = {typeNull, NULL}, tb = {typeNull, NULL};
        AEGetKeyDesc(seld, keyAERangeStart, typeWildCard, &star);
        AEGetKeyDesc(seld, keyAERangeStop, typeWildCard, &stop);
        AEGetKeyDesc(&star, keyAEContainer, typeWildCard, &from);
        code("  range star", star.descriptorType);
        code(" from", from.descriptorType);
        printf("\n");
        OSErr ea = AEResolve(&star, kAEIDoMinimum, &ta);
        OSErr eb = AEResolve(&stop, kAEIDoMinimum, &tb);
        printf("  boundaries %d %d\n", (int)ea, (int)eb);
        struct token a = {0, 0}, b = {0, 0};
        AEGetDescData(&ta, &a, sizeof(a));
        AEGetDescData(&tb, &b, sizeof(b));
        AEDisposeDesc(&star);
        AEDisposeDesc(&stop);
        AEDisposeDesc(&from);
        AEDisposeDesc(&ta);
        AEDisposeDesc(&tb);
        AECreateList(NULL, 0, false, value);
        for (SInt32 k = a.index; k >= 1 && k <= b.index && k <= 4; ++k) {
            struct token one = {'cwin', k};
            AEPutPtr(value, 0, 'tokn', &one, sizeof(one));
        }
        return noErr;
    } else {
        long n = 0;
        AEDesc test = {typeNull, NULL};
        AECountItems(seld, &n);
        AEGetKeyDesc(seld, keyAETest, typeWildCard, &test);
        printf("  selection items %ld", n);
        code(" test", test.descriptorType);
        printf("\n");
        AEDisposeDesc(&test);
        return errAEEventNotHandled;
    }
    return AECreateDesc('tokn', &t, sizeof(t), value);
}

static OSErr property_accessor(DescType want, const AEDesc *container, DescType cclass, DescType form,
                               const AEDesc *seld, AEDesc *value, SRefCon refcon)
{
    struct token t;
    OSType prop = 0;
    AEGetDescData(container, &t, sizeof(t));
    AEGetDescData(seld, &prop, 4);
    code("property", prop);
    printf(" of %d", (int)t.index);
    code(" class", cclass);
    code(" form", form);
    printf("\n");
    struct token p = {prop, t.index};
    return AECreateDesc('ptok', &p, sizeof(p), value);
}

static int disposed;

static OSErr dispose_token(AEDesc *token)
{
    ++disposed;
    return AEDisposeDesc(token);
}

static OSErr count_proc(DescType want, DescType cclass, const AEDesc *container, long *result)
{
    code("count", want);
    code(" class", cclass);
    code(" container", container->descriptorType);
    printf("\n");
    *result = 4;
    return noErr;
}

static OSErr compare_proc(DescType op, const AEDesc *a, const AEDesc *b, Boolean *result)
{
    struct token t;
    char text[32] = {0};
    AEGetDescData(a, &t, sizeof(t));
    AEDesc s;
    AECoerceDesc(b, typeChar, &s);
    AEGetDescData(&s, text, sizeof(text) - 1);
    AEDisposeDesc(&s);
    *result = (op == kAEEquals) == !strcmp(names[t.index - 1], text);
    code("compare", op);
    code(" a", a->descriptorType);
    printf(" %d %s", (int)t.index, text);
    code(" b", b->descriptorType);
    printf(" -> %d\n", *result);
    return noErr;
}

static void list_tokens(const char *label, const AEDesc *token)
{
    long count = 0;
    printf("%s", label);
    code(" type", token->descriptorType);
    if (AECountItems(token, &count) == noErr && token->descriptorType == typeAEList) {
        printf(" items");
        for (long k = 1; k <= count; ++k) {
            struct token t;
            DescType type;
            Size size;
            AEKeyword key;
            AEGetNthPtr(token, k, typeWildCard, &key, &type, &t, sizeof(t), &size);
            printf(" %d", (int)t.index);
        }
    } else {
        struct token t = {0, 0};
        AEGetDescData(token, &t, sizeof(t));
        code(" kind", t.kind);
        printf(" index %d", (int)t.index);
    }
    printf("\n");
}

static void resolve(const char *label, AEDesc *spec, short flags)
{
    AEDesc token = {typeNull, NULL};
    disposed = 0;
    OSErr err = AEResolve(spec, flags, &token);
    printf("%s resolve %d disposed %d\n", label, (int)err, disposed);
    if (!err) list_tokens(label, &token);
    AEDisposeToken(&token);
}

static OSErr mark_token(const AEDesc *container, DescType cclass, AEDesc *result)
{
    code("mark token class", cclass);
    printf("\n");
    return AECreateList(NULL, 0, false, result);
}

static OSErr mark(const AEDesc *token, const AEDesc *markToken, long index)
{
    struct token t;
    AEGetDescData(token, &t, sizeof(t));
    printf("mark %d index %ld\n", (int)t.index, index);
    return AEPutDesc((AEDesc *)markToken, 0, token);
}

static OSErr adjust(long start, long stop, const AEDesc *markToken)
{
    printf("adjust %ld %ld\n", start, stop);
    return noErr;
}

static OSErr ext_called;

static void external_dispose(const void *data, Size size, SRefCon refcon)
{
    printf("external dispose %d %d %s\n", (int)size, (int)(intptr_t)refcon, (const char *)data);
    ++ext_called;
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    AEDesc d = {typeNull, NULL}, e = {typeNull, NULL}, list = {typeNull, NULL};
    AECoercionHandlerUPP got = NULL;
    SRefCon refcon = 0;
    Boolean is_desc = 9;

    printf("install ptr %d\n", (int)AEInstallCoercionHandler('TEXT', 'rvrs', (AECoercionHandlerUPP)coerce_ptr,
                                                               (SRefCon)7, false, false));
    printf("install desc %d\n", (int)AEInstallCoercionHandler(typeAEList, 'cnt ', (AECoercionHandlerUPP)coerce_desc,
                                                                (SRefCon)8, true, false));
    printf("install fail %d\n", (int)AEInstallCoercionHandler(typeAEList, 'fail', (AECoercionHandlerUPP)coerce_desc,
                                                                (SRefCon)9, true, false));
    printf("get %d", (int)AEGetCoercionHandler('TEXT', 'rvrs', &got, &refcon, &is_desc, false));
    printf(" same %d refcon %d desc %d\n", got == (AECoercionHandlerUPP)coerce_ptr, (int)(intptr_t)refcon, is_desc);
    printf("get desc %d", (int)AEGetCoercionHandler(typeAEList, 'cnt ', &got, &refcon, &is_desc, false));
    printf(" same %d refcon %d desc %d\n", got == (AECoercionHandlerUPP)coerce_desc, (int)(intptr_t)refcon, is_desc);
    got = NULL;
    printf("get missing %d same %d\n", (int)AEGetCoercionHandler('TEXT', 'zzzz', &got, &refcon, &is_desc, false),
           got == NULL);
    printf("get system %d\n", (int)AEGetCoercionHandler('TEXT', 'rvrs', &got, &refcon, &is_desc, true));

    printf("coerce ptr %d", (int)AECoercePtr('TEXT', "hello", 5, 'rvrs', &d));
    show("", &d);
    AEDisposeDesc(&d);
    AECreateDesc('TEXT', "abc", 3, &e);
    printf("coerce desc %d", (int)AECoerceDesc(&e, 'rvrs', &d));
    show("", &d);
    AEDisposeDesc(&d);
    AECreateList(NULL, 0, false, &list);
    AEPutPtr(&list, 0, typeSInt32, &(SInt32){1}, 4);
    AEPutPtr(&list, 0, typeSInt32, &(SInt32){2}, 4);
    printf("coerce list %d", (int)AECoerceDesc(&list, 'cnt ', &d));
    show("", &d);
    AEDisposeDesc(&d);
    d.descriptorType = 'keep';
    printf("coerce list fail %d type ok %d\n", (int)AECoerceDesc(&list, 'fail', &d), d.descriptorType == typeNull);
    AEDisposeDesc(&d);

    AppleEvent event = {typeNull, NULL};
    ProcessSerialNumber self = {0, kCurrentProcess};
    AEAddressDesc target = {typeNull, NULL};
    AECreateDesc(typeProcessSerialNumber, &self, sizeof(self), &target);
    AECreateAppleEvent('test', 'prm1', &target, kAutoGenerateReturnID, kAnyTransactionID, &event);
    AEPutParamPtr(&event, keyDirectObject, 'TEXT', "event", 5);
    char buffer[16] = {0};
    DescType type = 0;
    Size size = 0;
    printf("param via handler %d", (int)AEGetParamPtr(&event, keyDirectObject, 'rvrs', &type, buffer, 15, &size));
    code(" type", type);
    printf(" %s %d\n", buffer, (int)size);
    printf("remove wrong %d\n", (int)AERemoveCoercionHandler('TEXT', 'rvrs', (AECoercionHandlerUPP)coerce_desc, false));
    printf("remove %d\n", (int)AERemoveCoercionHandler('TEXT', 'rvrs', (AECoercionHandlerUPP)coerce_ptr, false));
    printf("remove again %d\n", (int)AERemoveCoercionHandler('TEXT', 'rvrs', (AECoercionHandlerUPP)coerce_ptr, false));
    printf("coerce after remove %d\n", (int)AECoercePtr('TEXT', "hello", 5, 'rvrs', &d));
    printf("install wild %d\n", (int)AEInstallCoercionHandler(typeWildCard, 'wld!', (AECoercionHandlerUPP)wild_coerce,
                                                                0, false, false));
    printf("coerce wild %d", (int)AECoercePtr('abcd', "xy", 2, 'wld!', &d));
    show("", &d);
    AEDisposeDesc(&d);
    AERemoveCoercionHandler(typeWildCard, 'wld!', (AECoercionHandlerUPP)wild_coerce, false);
    AERemoveCoercionHandler(typeAEList, 'cnt ', (AECoercionHandlerUPP)coerce_desc, false);
    AERemoveCoercionHandler(typeAEList, 'fail', (AECoercionHandlerUPP)coerce_desc, false);

    AEEventHandlerUPP h = NULL;
    printf("install handler %d\n", (int)AEInstallEventHandler('test', 'prm1', handler, (SRefCon)5, false));
    printf("get handler %d", (int)AEGetEventHandler('test', 'prm1', &h, &refcon, false));
    printf(" same %d refcon %d\n", h == handler, (int)(intptr_t)refcon);
    printf("get handler wild %d\n", (int)AEGetEventHandler('test', 'zzzz', &h, &refcon, false));
    printf("install special %d\n", (int)AEInstallSpecialHandler(keyPreDispatch, predispatch, false));
    h = NULL;
    printf("get special %d same %d\n", (int)AEGetSpecialHandler(keyPreDispatch, &h, false), h == predispatch);
    AppleEvent reply = {typeNull, NULL};
    predispatch_mode = 0;
    printf("send %d\n", (int)AESend(&event, &reply, kAEWaitReply | kAENeverInteract, kAENormalPriority, kAEDefaultTimeout,
                                    NULL, NULL));
    AEDisposeDesc(&reply);
    predispatch_mode = 1;
    printf("send handled %d\n", (int)AESend(&event, &reply, kAEWaitReply | kAENeverInteract, kAENormalPriority,
                                            kAEDefaultTimeout, NULL, NULL));
    AEDisposeDesc(&reply);
    printf("remove special wrong %d\n", (int)AERemoveSpecialHandler(keyPreDispatch, handler, false));
    printf("remove special %d\n", (int)AERemoveSpecialHandler(keyPreDispatch, predispatch, false));
    printf("remove special again %d\n", (int)AERemoveSpecialHandler(keyPreDispatch, predispatch, false));
    printf("get special after %d\n", (int)AEGetSpecialHandler(keyPreDispatch, &h, false));
    printf("send plain %d\n", (int)AESend(&event, &reply, kAEWaitReply | kAENeverInteract, kAENormalPriority,
                                          kAEDefaultTimeout, NULL, NULL));
    AEDisposeDesc(&reply);
    printf("invoke handler %d\n", (int)InvokeAEEventHandlerUPP(&event, &reply, (SRefCon)6, handler));
    printf("invoke coerce ptr %d", (int)InvokeAECoercePtrUPP('TEXT', "xyz", 3, 'rvrs', (SRefCon)3, &d,
                                                              (AECoercePtrUPP)coerce_ptr));
    show("", &d);
    AEDisposeDesc(&d);
    printf("invoke coerce desc %d", (int)InvokeAECoerceDescUPP(&list, 'cnt ', (SRefCon)4, &d,
                                                                (AECoerceDescUPP)coerce_desc));
    show("", &d);
    AEDisposeDesc(&d);
    AERemoveEventHandler('test', 'prm1', handler, false);

    long info = -1;
    printf("recorders %d %ld\n", (int)AEManagerInfo(keyAERecorderCount, &info), info);
    info = 0;
    printf("version %d nonzero %d\n", (int)AEManagerInfo(keyAEVersion, &info), info != 0);
    printf("info bad %d\n", (int)AEManagerInfo('zzzz', &info));

    AEDesc app = {typeNull, NULL}, two = {typeNull, NULL}, spec = {typeNull, NULL}, name = {typeNull, NULL};
    AEDesc prop = {typeNull, NULL}, pspec = {typeNull, NULL};
    AECreateDesc(typeSInt32, &(SInt32){2}, 4, &two);
    printf("objspec %d\n", (int)CreateObjSpecifier(cWindow, &app, formAbsolutePosition, &two, false, &spec));
    show("spec", &spec);
    printf("two kept %d\n", two.descriptorType == typeSInt32);
    AECreateDesc(typeType, &(OSType){pName}, 4, &prop);
    printf("propspec %d\n", (int)CreateObjSpecifier(cProperty, &spec, formPropertyID, &prop, true, &pspec));
    show("pspec", &pspec);
    printf("inputs disposed %d %d\n", spec.descriptorType == typeNull, prop.descriptorType == typeNull);
    AEDesc offset = {typeNull, NULL}, range = {typeNull, NULL}, comp = {typeNull, NULL}, logical = {typeNull, NULL};
    printf("offset %d\n", (int)CreateOffsetDescriptor(-3, &offset));
    show("offset", &offset);
    AEDesc first = {typeNull, NULL}, last = {typeNull, NULL}, ccnt = {typeNull, NULL};
    AECreateDesc(typeCurrentContainer, NULL, 0, &ccnt);
    AEDesc one = {typeNull, NULL};
    AECreateDesc(typeSInt32, &(SInt32){2}, 4, &one);
    CreateObjSpecifier(cWindow, &ccnt, formAbsolutePosition, &one, true, &first);
    AECreateDesc(typeCurrentContainer, NULL, 0, &ccnt);
    AECreateDesc(typeSInt32, &(SInt32){4}, 4, &one);
    CreateObjSpecifier(cWindow, &ccnt, formAbsolutePosition, &one, true, &last);
    printf("range %d\n", (int)CreateRangeDescriptor(&first, &last, false, &range));
    show("range", &range);
    AEDesc exmn = {typeNull, NULL}, nameprop = {typeNull, NULL}, obj1 = {typeNull, NULL}, obj2 = {typeNull, NULL};
    AECreateDesc(typeObjectBeingExamined, NULL, 0, &exmn);
    AECreateDesc(typeType, &(OSType){pName}, 4, &nameprop);
    CreateObjSpecifier(cProperty, &exmn, formPropertyID, &nameprop, true, &obj1);
    AECreateDesc(typeChar, "beta", 4, &obj2);
    printf("comp %d\n", (int)CreateCompDescriptor(kAEEquals, &obj1, &obj2, false, &comp));
    show("comp", &comp);
    AEDescList terms = {typeNull, NULL};
    AECreateList(NULL, 0, false, &terms);
    AEPutDesc(&terms, 0, &comp);
    printf("logical %d\n", (int)CreateLogicalDescriptor(&terms, kAENOT, false, &logical));
    show("logical", &logical);

    printf("install accessor %d\n", (int)AEInstallObjectAccessor(cWindow, typeNull, window_accessor, (SRefCon)11, false));
    printf("install accessor list %d\n",
           (int)AEInstallObjectAccessor(cWindow, typeWildCard, window_accessor, (SRefCon)12, false));
    printf("install property %d\n", (int)AEInstallObjectAccessor(cProperty, 'tokn', property_accessor, 0, false));
    OSLAccessorUPP acc = NULL;
    printf("get accessor %d", (int)AEGetObjectAccessor(cWindow, typeNull, &acc, &refcon, false));
    printf(" same %d refcon %d\n", acc == window_accessor, (int)(intptr_t)refcon);
    printf("get accessor missing %d\n", (int)AEGetObjectAccessor(cMenu, typeNull, &acc, &refcon, false));
    AEDesc token = {typeNull, NULL};
    printf("call accessor %d\n", (int)AECallObjectAccessor(cWindow, &app, typeNull, formAbsolutePosition, &two, &token));
    list_tokens("called", &token);
    AEDisposeDesc(&token);
    printf("call missing %d\n", (int)AECallObjectAccessor(cMenu, &app, typeNull, formAbsolutePosition, &two, &token));
    printf("set callbacks %d\n", (int)AESetObjectCallbacks(compare_proc, count_proc, dispose_token, NULL, NULL, NULL, NULL));
    h = NULL;
    printf("special compare %d same %d\n", (int)AEGetSpecialHandler(keyAECompareProc, &h, false),
           h == (AEEventHandlerUPP)compare_proc);
    printf("special mark %d\n", (int)AEGetSpecialHandler(keyAEMarkProc, &h, false));

    CreateObjSpecifier(cWindow, &app, formAbsolutePosition, &two, false, &spec);
    resolve("position", &spec, kAEIDoMinimum);
    AEDisposeDesc(&spec);
    AECreateDesc(typeSInt32, &(SInt32){9}, 4, &one);
    CreateObjSpecifier(cWindow, &app, formAbsolutePosition, &one, true, &spec);
    resolve("missing", &spec, kAEIDoMinimum);
    AEDisposeDesc(&spec);
    AECreateDesc(typeChar, "gamma", 5, &name);
    CreateObjSpecifier(cWindow, &app, formName, &name, true, &spec);
    AECreateDesc(typeType, &(OSType){pName}, 4, &prop);
    CreateObjSpecifier(cProperty, &spec, formPropertyID, &prop, true, &pspec);
    resolve("property", &pspec, kAEIDoMinimum);
    AEDisposeDesc(&pspec);
    AEDesc all = {typeNull, NULL};
    AECreateDesc(typeAbsoluteOrdinal, &(OSType){kAEAll}, 4, &all);
    CreateObjSpecifier(cWindow, &app, formAbsolutePosition, &all, true, &spec);
    resolve("all", &spec, kAEIDoMinimum);
    AECreateDesc(typeType, &(OSType){pName}, 4, &prop);
    CreateObjSpecifier(cProperty, &spec, formPropertyID, &prop, true, &pspec);
    resolve("every name", &pspec, kAEIDoMinimum);
    AEDisposeDesc(&pspec);
    CreateObjSpecifier(cWindow, &app, formRange, &range, false, &spec);
    resolve("range", &spec, kAEIDoMinimum);
    AEDisposeDesc(&spec);
    AEDesc outer = {typeNull, NULL};
    AECreateDesc(typeSInt32, &(SInt32){1}, 4, &one);
    CreateObjSpecifier(cWindow, &app, formAbsolutePosition, &one, true, &outer);
    CreateObjSpecifier(cWindow, &outer, formRange, &range, false, &spec);
    resolve("inner range", &spec, kAEIDoMinimum);
    AEDisposeDesc(&spec);
    AEDisposeDesc(&outer);
    CreateObjSpecifier(cWindow, &app, formTest, &comp, false, &spec);
    resolve("whose", &spec, kAEIDoMinimum);
    resolve("whose itself", &spec, kAEIDoWhose);
    AESetObjectCallbacks(compare_proc, count_proc, dispose_token, mark_token, mark, adjust, NULL);
    resolve("whose marked", &spec, kAEIDoMarking);
    AEDisposeDesc(&spec);
    CreateObjSpecifier(cWindow, &app, formTest, &logical, false, &spec);
    resolve("not", &spec, kAEIDoMinimum);
    AEDisposeDesc(&spec);
    AECreateDesc(typeChar, "x", 1, &name);
    printf("resolve text %d\n", (int)AEResolve(&name, kAEIDoMinimum, &token));
    printf("resolve null %d type", (int)AEResolve(&app, kAEIDoMinimum, &token));
    code("", token.descriptorType);
    printf("\n");
    AEDisposeDesc(&name);
    printf("remove accessor wrong %d\n", (int)AERemoveObjectAccessor(cWindow, typeNull, (OSLAccessorUPP)property_accessor, false));
    printf("remove accessor %d\n", (int)AERemoveObjectAccessor(cWindow, typeNull, window_accessor, false));
    printf("remove accessor again %d\n", (int)AERemoveObjectAccessor(cWindow, typeNull, window_accessor, false));

    disposed = 0;
    AECreateDesc('tokn', &(struct token){'cwin', 3}, sizeof(struct token), &token);
    printf("dispose token %d disposed %d null %d\n", (int)AEDisposeToken(&token), disposed, token.descriptorType == typeNull);
    Boolean result = 0;
    struct token t2 = {'cwin', 2};
    AECreateDesc('tokn', &t2, sizeof(t2), &token);
    printf("invoke compare %d result %d\n", (int)InvokeOSLCompareUPP(kAEEquals, &token, &obj2, &result, compare_proc), result);
    long counted = 0;
    printf("invoke count %d %ld\n", (int)InvokeOSLCountUPP(cWindow, typeNull, &app, &counted, count_proc), counted);
    AEDesc marks = {typeNull, NULL};
    printf("invoke mark token %d\n", (int)InvokeOSLGetMarkTokenUPP(&app, cWindow, &marks, mark_token));
    printf("invoke mark %d\n", (int)InvokeOSLMarkUPP(&token, &marks, 1, mark));
    printf("invoke adjust %d\n", (int)InvokeOSLAdjustMarksUPP(1, 2, &marks, adjust));
    AEDesc tk = {typeNull, NULL};
    printf("invoke accessor %d\n", (int)InvokeOSLAccessorUPP(cWindow, &app, typeNull, formAbsolutePosition, &two, &tk,
                                                              (SRefCon)13, window_accessor));
    AEDisposeDesc(&tk);
    disposed = 0;
    printf("invoke dispose %d %d\n", (int)InvokeOSLDisposeTokenUPP(&token, dispose_token), disposed);
    AEDisposeDesc(&marks);

    static char external[] = "external";
    printf("external %d", (int)AECreateDescFromExternalPtr('TEXT', external, 8, external_dispose, (SRefCon)21, &d));
    show("", &d);
    AEDesc copy = {typeNull, NULL};
    AEDuplicateDesc(&d, &copy);
    printf("after duplicate %d\n", ext_called);
    AEDisposeDesc(&d);
    printf("after dispose %d\n", ext_called);
    AEDisposeDesc(&copy);
    printf("after copy dispose %d\n", ext_called);
    return 0;
}
