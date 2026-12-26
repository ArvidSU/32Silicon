// sdk: 10.6
// Descriptors in records and events read, sized, replaced and deleted; events suspended and resumed by a handler.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const char *code(OSType t)
{
    static char ring[8][8];
    static int next;
    char *s = ring[next++ % 8];
    for (int k = 0; k < 4; ++k) {
        s[k] = (char)(t >> (24 - 8 * k));
        if (s[k] < 32)
            s[k] = '.';
    }
    s[4] = 0;
    return s;
}

static void show(const char *what, const AEDesc *d)
{
    Handle text = NULL;
    int err = AEPrintDescToHandle(d, &text);
    printf("%s '%s' %d:%.*s\n", what, code(d->descriptorType), err, text ? (int)GetHandleSize(text) : 0, text ? *text : "");
    if (text)
        DisposeHandle(text);
}

static OSErr build(AppleEvent *event, OSType kind, AEBuildError *error, const char *format, ...)
{
    AEDesc target;
    ProcessSerialNumber me = {0, kCurrentProcess};
    va_list list;
    AECreateDesc(typeProcessSerialNumber, &me, sizeof(me), &target);
    va_start(list, format);
    OSErr err = vAEBuildAppleEvent('test', kind, typeProcessSerialNumber, &me, sizeof(me), kAutoGenerateReturnID, kAnyTransactionID,
                                   event, error, format, list);
    va_end(list);
    AEDisposeDesc(&target);
    return err;
}

static void descriptors(void)
{
    AEDesc d, copy;
    memset(&d, 0x55, sizeof(d));
    AEInitializeDesc(&d);
    printf("initialised '%s' %p size %ld\n", code(d.descriptorType), (void *)d.dataHandle, (long)AEGetDescDataSize(&d));
    SInt32 number = 1234;
    printf("replace in null %d", AEReplaceDescData(typeSInt32, &number, sizeof(number), &d));
    show("", &d);
    printf("replace again %d", AEReplaceDescData(typeChar, "longer text", 11, &d));
    show("", &d);
    printf("replace empty %d", AEReplaceDescData(typeNull, NULL, 0, &d));
    show("", &d);
    AEDisposeDesc(&d);

    AEBuildError error = {99, 99};
    printf("build %d", AEBuildDesc(&d, &error, "{a:1, b:[1,2,3], c:\"text\"}"));
    printf(" error %d %d record %d", (int)error.fError, (int)error.fErrorPos, AECheckIsRecord(&d));
    show("", &d);
    AEDesc list, text;
    AECreateList(NULL, 0, false, &list);
    AECreateDesc(typeChar, "x", 1, &text);
    printf("list is a record %d, text %d, count %d\n", AECheckIsRecord(&list), AECheckIsRecord(&text), AESizeOfParam(&d, 'zzzz', NULL, NULL));
    DescType type = '----';
    Size size = -1;
    int err = AESizeOfParam(&d, 'c   ', &type, &size);
    printf("size of c %d '%s' %ld", err, code(type), size);
    type = '----', size = -1;
    err = AESizeOfParam(&d, 'zzzz', &type, &size);
    printf(", of none %d '%s' %ld", err, code(type), size);
    err = AESizeOfParam(&d, 'b   ', &type, &size);
    printf(", of b %d '%s' %ld\n", err, code(type), size);
    err = AEGetParamDesc(&d, 'b   ', typeAEList, &copy);
    printf("get b %d", err);
    show("", &copy);
    for (int k = 0; k <= 4; ++k) {
        type = '----', size = -1;
        err = AESizeOfNthItem(&copy, k, &type, &size);
        printf(" item %d %d '%s' %ld,", k, err, code(type), size);
    }
    printf("\n");
    printf("delete item 0 %d", AEDeleteItem(&copy, 0));
    printf(", 9 %d", AEDeleteItem(&copy, 9));
    printf(", 2 %d", AEDeleteItem(&copy, 2));
    show("", &copy);
    printf("put param %d", AEPutParamDesc(&d, 'b   ', &copy));
    printf(", new %d", AEPutParamDesc(&d, 'n   ', &text));
    printf(", into text %d", AEPutParamDesc(&text, 'n   ', &d));
    printf(", into list %d", AEPutParamDesc(&list, 'n   ', &d));
    show("", &d);
    AEDisposeDesc(&copy);
    printf("get as text %d", AEGetParamDesc(&d, 'a   ', typeChar, &copy));
    show("", &copy);
    AEDisposeDesc(&copy);
    printf("get none %d '%s'", AEGetParamDesc(&d, 'zzzz', typeWildCard, &copy), code(copy.descriptorType));
    printf(", impossible %d '%s'\n", AEGetParamDesc(&d, 'c   ', typeAlias, &copy), code(copy.descriptorType));
    printf("delete c %d", AEDeleteParam(&d, 'c   '));
    printf(", again %d", AEDeleteParam(&d, 'c   '));
    printf(", in list %d", AEDeleteParam(&list, 'c   '));
    show("", &d);
    AEDisposeDesc(&list);
    AEDisposeDesc(&text);
    AEDisposeDesc(&d);
}

static void attributes(void)
{
    AppleEvent event;
    AEBuildError error = {99, 99};
    printf("build event %d", build(&event, 'attr', &error, "'----':long(@), data:TEXT(@), n:type(@), i:shor(@)", (SInt32)77, "some text", (OSType)'abcd', 5));
    printf(" error %d %d\n", (int)error.fError, (int)error.fErrorPos);
    show("event", &event);
    static const OSType keys[] = {keyEventClassAttr, keyEventIDAttr, keyAddressAttr, keyReturnIDAttr, keyTransactionIDAttr, keyInteractLevelAttr,
                                  keyTimeoutAttr, keyEventSourceAttr, keyMissedKeywordAttr, keyOptionalKeywordAttr, keyOriginalAddressAttr, 'zzzz'};
    for (unsigned k = 0; k < 12; ++k) {
        DescType type = '----';
        Size size = -1;
        AEDesc d;
        int err = AESizeOfAttribute(&event, keys[k], &type, &size);
        printf("attribute '%s' size %d '%s' %ld", code(keys[k]), err, code(type), size);
        err = AEGetAttributeDesc(&event, keys[k], typeWildCard, &d);
        printf(" get %d '%s' %ld", err, code(d.descriptorType), (long)AEGetDescDataSize(&d));
        if (d.descriptorType == typeSInt32 || d.descriptorType == typeType || d.descriptorType == typeSInt16) {
            SInt32 v = 0;
            AEGetDescData(&d, &v, sizeof(v));
            printf(" %s", keys[k] == keyReturnIDAttr ? "" : code(v));
        }
        AEDisposeDesc(&d);
        printf("\n");
    }
    AEDisposeDesc(&event);
    printf("bad format %d", build(&event, 'attr', &error, "'----':long(@"));
    printf(" error %d %d '%s'\n", (int)error.fError, (int)error.fErrorPos, code(event.descriptorType));
}

static int mode;
static AppleEvent kept, kept_reply;

static pascal OSErr second(const AppleEvent *event, AppleEvent *reply, SRefCon refcon)
{
    printf("  second handler refcon %d", (int)refcon);
    printf(" put %d\n", AEPutParamPtr(reply, 'seco', typeSInt32, &refcon, 4));
    return noErr;
}

static pascal OSErr handler(const AppleEvent *event, AppleEvent *reply, SRefCon refcon)
{
    AppleEvent current;
    OSType id = 0;
    AEGetAttributePtr(event, keyEventIDAttr, typeType, NULL, &id, sizeof(id), NULL);
    printf("  handler '%s' refcon %d reply '%s'", code(id), (int)refcon, code(reply->descriptorType));
    int err = AEGetTheCurrentEvent(&current);
    OSType now = 0;
    AEGetAttributePtr(&current, keyEventIDAttr, typeType, NULL, &now, sizeof(now), NULL);
    printf(" current %d '%s'", err, code(now));
    printf(" reset timer %d\n", AEResetTimer(reply));
    if (mode == 1) {
        AEDuplicateDesc(event, &kept);
        AEDuplicateDesc(reply, &kept_reply);
        printf("  suspend %d\n", AESuspendTheCurrentEvent(event));
    }
    if (mode == 2)
        return errAEEventFailed;
    SInt32 answer = 42;
    if (mode != 1)
        AEPutParamPtr(reply, keyDirectObject, typeSInt32, &answer, sizeof(answer));
    return noErr;
}

static void sending(void)
{
    AppleEvent event, reply, current;
    AEEventHandlerUPP upp = NewAEEventHandlerUPP(handler), next = NewAEEventHandlerUPP(second);
    AEInteractAllowed level = 99;
    printf("interaction %d", AEGetInteractionAllowed(&level));
    printf(" %d", level);
    printf(" set self %d", AESetInteractionAllowed(kAEInteractWithSelf));
    printf(" user %d", AEInteractWithUser(0, NULL, NULL));
    printf(" set all %d\n", AESetInteractionAllowed(kAEInteractWithAll));
    printf("object init %d\n", AEObjectInit());
    memset(&current, 0, sizeof(current));
    printf("current outside a handler %d '%s'\n", AEGetTheCurrentEvent(&current), code(current.descriptorType));
    printf("install %d\n", AEInstallEventHandler('test', 'send', upp, (SRefCon)5, false));
    for (mode = 0; mode < 3; ++mode) {
        if (mode == 1)
            continue;
        build(&event, 'send', NULL, "'----':1");
        AEInitializeDesc(&reply);
        printf("send mode %d %d\n", mode, (int)AESend(&event, &reply, kAEWaitReply, kAENormalPriority, 60, NULL, NULL));
        show("  reply", &reply);
        AEDisposeDesc(&reply);
        AEDisposeDesc(&event);
    }
    for (int how = 0; how < 3; ++how) {
        mode = 1;
        build(&event, 'send', NULL, "'----':1");
        printf("send to suspend %d\n", (int)AESend(&event, &reply, kAENoReply, kAENormalPriority, 60, NULL, NULL));
        AEDisposeDesc(&event);
        mode = 0;
        printf("set current %d", AESetTheCurrentEvent(&kept));
        AEInitializeDesc(&current);
        printf(" get %d '%s'\n", AEGetTheCurrentEvent(&current), code(current.descriptorType));
        printf("resume %d %d\n", how, AEResumeTheCurrentEvent(&kept, &kept_reply, how == 0 ? next : how == 1 ? (AEEventHandlerUPP)kAEUseStandardDispatch
                                                                                                          : (AEEventHandlerUPP)kAENoDispatch, (SRefCon)9));
        AEDisposeDesc(&kept);
        AEDisposeDesc(&kept_reply);
    }
    printf("process an ordinary event %d\n", AEProcessEvent(NULL) != 0);
    build(&event, 'none', NULL, "");
    AEInitializeDesc(&reply);
    printf("no handler %d\n", (int)AESend(&event, &reply, kAEWaitReply, kAENormalPriority, 60, NULL, NULL));
    show("  reply", &reply);
    AEDisposeDesc(&reply);
    AEDisposeDesc(&event);

    AEDesc target;
    AECreateDesc(typeApplSignature, "zz32", 4, &target);
    AECreateAppleEvent('test', 'send', &target, kAutoGenerateReturnID, kAnyTransactionID, &event);
    printf("to an application that is not running %d", (int)AESend(&event, &reply, kAENoReply, kAENormalPriority, 60, NULL, NULL));
    printf(" waiting %d '%s'\n", (int)AESend(&event, &reply, kAEWaitReply, kAENormalPriority, 60, NULL, NULL), code(reply.descriptorType));
    AEDisposeDesc(&target);
    AEDisposeDesc(&event);
    AECreateAppleEvent('test', 'send', &target, kAutoGenerateReturnID, kAnyTransactionID, &event);
    printf("to nobody %d\n", (int)AESend(&event, &reply, kAENoReply, kAENormalPriority, 60, NULL, NULL));
    AEDisposeDesc(&event);
}

int main(void)
{
    descriptors();
    attributes();
    sending();
    return 0;
}
