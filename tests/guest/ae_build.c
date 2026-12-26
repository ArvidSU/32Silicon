// sdk: 10.6
// AEBuild, AEPrint, AEStream (AEHelpers.h, TN2045 "AEBuild*, AEPrint* and Friends"),
// flattening (AEDataModel.h) and AESendMessage to the current process (AEMach.h). Expected
// output is the host's Apple Event Manager running this program natively (clang -arch
// arm64), except the "curly" line: the host no longer accepts the MacRoman curly quotes and
// guillemets TN2045 documents for strings and hex data, so that line is TN2045's result.
// See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void show(const char *label, const AEDesc *d)
{
    Handle h = NULL;
    OSStatus err = AEPrintDescToHandle(d, &h);
    printf("%s %d ", label, (int)err);
    if (!err && h) {
        printf("[%d] %.*s", (int)GetHandleSize(h), (int)GetHandleSize(h), *h);
        DisposeHandle(h);
    }
    printf("\n");
}

static void build(const char *label, const char *format, ...)
{
    AEDesc d = {typeNull, NULL};
    AEBuildError error = {99, 99};
    va_list args;
    va_start(args, format);
    OSStatus err = vAEBuildDesc(&d, &error, format, args);
    va_end(args);
    printf("%s %d error %u at %u ", label, (int)err, (unsigned)error.fError, (unsigned)error.fErrorPos);
    show("", &d);
    AEDisposeDesc(&d);
}

static void params(AppleEvent *event, const char *format, ...)
{
    AEBuildError error = {99, 99};
    va_list args;
    va_start(args, format);
    OSStatus err = vAEBuildParameters(event, &error, format, args);
    va_end(args);
    printf("vparams %d error %u at %u\n", (int)err, (unsigned)error.fError, (unsigned)error.fErrorPos);
}

static OSErr echo(const AppleEvent *event, AppleEvent *reply, SRefCon refcon)
{
    char text[32] = {0};
    DescType type;
    Size size = 0;
    OSErr err = AEGetParamPtr(event, keyDirectObject, typeChar, &type, text, sizeof(text) - 1, &size);
    printf("echo %d %s refcon %d reply %d\n", (int)err, text, (int)(intptr_t)refcon, reply->descriptorType == typeAppleEvent);
    if (reply->descriptorType != typeNull) AEPutParamPtr(reply, keyDirectObject, typeChar, "pong", 4);
    return (OSErr)(intptr_t)refcon;
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    AEDesc d = {typeNull, NULL}, inner = {typeNull, NULL};
    AEBuildError error = {99, 99};
    SInt32 number = 1234;

    printf("simple %d", (int)AEBuildDesc(&d, &error, "[1, -2, 'abcd', \"text\", long(3), enum('yes ')]"));
    show("", &d);
    AEDisposeDesc(&d);
    printf("record %d", (int)AEBuildDesc(&d, NULL, "{ name: \"x\", 'num ': 42, nested: { a: [] } }"));
    show("", &d);
    AEDisposeDesc(&d);
    printf("typed record %d", (int)AEBuildDesc(&d, NULL, "abcd{ key1: 1 }"));
    show("", &d);
    AEDisposeDesc(&d);
    AECreateDesc(typeChar, "inner", 5, &inner);
    printf("desc arg %d", (int)AEBuildDesc(&d, NULL, "[@, @]", &inner, &inner));
    show("", &d);
    AEDisposeDesc(&d);
    printf("data arg %d", (int)AEBuildDesc(&d, NULL, "{ data: 'TEXT'(@), num: long(@), raw: 'abcd'(@), sh: shor(@) }",
                                          "abc", number, (Size)3, "xyz", 7));
    show("", &d);
    AEDisposeDesc(&d);
    printf("wide args %d", (int)AEBuildDesc(&d, NULL, "[doub(@), sing(@), comp(@), magn(@), bool(@), type(@), enum(@)]",
                                           2.5, 0.25, (SInt64)0x123456789LL, 0xFFFFFFFFu, 1, 'abcd', 'efgh'));
    show("", &d);
    AEDisposeDesc(&d);
    printf("curly %d", (int)AEBuildDesc(&d, NULL, "[\xd2" "curly \"q\"\xd3, 'abcd'(\xc7" "0A0B" "\xc8), @]", &inner));
    show("", &d);
    AEDisposeDesc(&d);
    Handle h = NewHandle(4);
    memcpy(*h, "hdl!", 4);
    printf("handle arg %d", (int)AEBuildDesc(&d, NULL, "'TEXT'(@@)", h));
    show("", &d);
    AEDisposeDesc(&d);
    printf("hex %d", (int)AEBuildDesc(&d, NULL, "'abcd'($01020304$)"));
    show("", &d);
    AEDisposeDesc(&d);
    printf("ident %d", (int)AEBuildDesc(&d, NULL, "[type(cwin), 'cwin', abc]"));
    show("", &d);
    AEDisposeDesc(&d);
    printf("coerce %d", (int)AEBuildDesc(&d, NULL, "shor(7)"));
    show("", &d);
    AEDisposeDesc(&d);
    build("v desc", "[@, 'TEXT'(@), ' ab '(@)]", &inner, "ok", (Size)2, "hi");
    build("bad after args", "[@, 'TEXT'(@), #]", &inner, "ok");
    build("bad token", "[1, #]");
    build("bad eof", "[1, 2");
    build("extra", "1 2");
    build("bad negative", "-x");
    build("missing quote", "'abc");
    build("odd hex", "'abcd'($123$)");
    build("uncoerced hex", "$1234$");
    build("no close string", "\"abc");
    build("no close paren", "long(1");
    build("no key", "{ : 1 }");
    build("no colon", "{ abcd 1 }");
    build("coerced list", "abcd([1])");
    build("uncoerced double at", "[@@]", h);
    build("empty", "");

    AppleEvent event = {typeNull, NULL};
    ProcessSerialNumber self = {0, kCurrentProcess};
    error.fError = 99;
    printf("build event %d error %u", (int)AEBuildAppleEvent('test', 'echo', typeProcessSerialNumber, &self, sizeof(self),
                                                             7, 3, &event, &error, "'----':\"ping\", 'num ':@",
                                                             &inner), (unsigned)error.fError);
    show("", &event);
    printf("build params %d", (int)AEBuildParameters(&event, NULL, "extr:[1,2], 'num ':9"));
    show("", &event);
    params(&event, "more:@", &inner);
    params(&event, "bad:[");
    show("after", &event);
    AEDisposeDesc(&event);
    printf("build event bad %d error %u at %u type ok %d\n",
           (int)AEBuildAppleEvent('test', 'echo', typeProcessSerialNumber, &self, sizeof(self), kAutoGenerateReturnID,
                                  kAnyTransactionID, &event, &error, "'----':["),
           (unsigned)error.fError, (unsigned)error.fErrorPos, event.descriptorType == typeNull);
    AEDisposeDesc(&event);

    AEStreamRef s = AEStreamOpen();
    printf("stream %d\n", s != NULL);
    printf("open list %d\n", (int)AEStreamOpenList(s));
    printf("write desc %d\n", (int)AEStreamWriteDesc(s, typeChar, "one", 3));
    printf("open desc %d\n", (int)AEStreamOpenDesc(s, typeChar));
    printf("write data %d\n", (int)AEStreamWriteData(s, "tw", 2));
    printf("write data %d\n", (int)AEStreamWriteData(s, "o", 1));
    printf("close desc %d\n", (int)AEStreamCloseDesc(s));
    printf("write aedesc %d\n", (int)AEStreamWriteAEDesc(s, &inner));
    printf("open record %d\n", (int)AEStreamOpenRecord(s, typeAERecord));
    printf("set type %d\n", (int)AEStreamSetRecordType(s, 'cust'));
    printf("write key desc %d\n", (int)AEStreamWriteKeyDesc(s, 'key1', typeSInt32, &number, 4));
    printf("open key desc %d\n", (int)AEStreamOpenKeyDesc(s, 'key2', typeChar));
    printf("write data %d\n", (int)AEStreamWriteData(s, "kv", 2));
    printf("close desc %d\n", (int)AEStreamCloseDesc(s));
    printf("write key %d\n", (int)AEStreamWriteKey(s, 'key3'));
    printf("write after key %d\n", (int)AEStreamWriteAEDesc(s, &inner));
    printf("close list in record %d\n", (int)AEStreamCloseList(s));
    printf("close record %d\n", (int)AEStreamCloseRecord(s));
    printf("close list %d\n", (int)AEStreamCloseList(s));
    printf("close %d", (int)AEStreamClose(s, &d));
    show("", &d);
    AEDisposeDesc(&d);

    s = AEStreamOpen();
    printf("bad close desc %d\n", (int)AEStreamCloseDesc(s));
    printf("data without desc %d\n", (int)AEStreamWriteData(s, "x", 1));
    printf("open list %d\n", (int)AEStreamOpenList(s));
    printf("key in list %d\n", (int)AEStreamWriteKeyDesc(s, 'key1', typeChar, "x", 1));
    printf("close unfinished %d", (int)AEStreamClose(s, &d));
    show("", &d);
    AEDisposeDesc(&d);
    s = AEStreamOpen();
    printf("close empty %d", (int)AEStreamClose(s, &d));
    show("", &d);
    AEDisposeDesc(&d);
    s = AEStreamOpen();
    AEStreamWriteDesc(s, typeChar, "a", 1);
    printf("second top %d\n", (int)AEStreamWriteDesc(s, typeChar, "b", 1));
    printf("close two %d", (int)AEStreamClose(s, &d));
    show("", &d);
    AEDisposeDesc(&d);
    printf("close null %d\n", (int)AEStreamClose(AEStreamOpen(), NULL));

    s = AEStreamCreateEvent('test', 'strm', typeProcessSerialNumber, &self, sizeof(self), 5, 6);
    printf("create event %d\n", s != NULL);
    printf("write param %d\n", (int)AEStreamWriteKeyDesc(s, keyDirectObject, typeChar, "streamed", 8));
    printf("optional %d\n", (int)AEStreamOptionalParam(s, 'opt1'));
    printf("optional second %d\n", (int)AEStreamOptionalParam(s, 'opt2'));
    printf("write key %d\n", (int)AEStreamWriteKey(s, 'lst '));
    printf("open list %d\n", (int)AEStreamOpenList(s));
    printf("write %d\n", (int)AEStreamWriteDesc(s, typeSInt32, &number, 4));
    printf("close list %d\n", (int)AEStreamCloseList(s));
    printf("close event %d", (int)AEStreamClose(s, &event));
    show("", &event);
    printf("event type ok %d\n", event.descriptorType == typeAppleEvent);
    s = AEStreamOpenEvent(&event);
    printf("open event %d consumed %d\n", s != NULL, event.descriptorType == typeNull);
    printf("append %d\n", (int)AEStreamWriteKeyDesc(s, 'apnd', typeChar, "more", 4));
    printf("reclose %d", (int)AEStreamClose(s, &event));
    show("", &event);

    Size flat = AESizeOfFlattenedDesc(&event);
    printf("flat size positive %d\n", flat > 0);
    char *buffer = malloc((size_t)flat + 16);
    Size actual = 0;
    printf("flatten small %d actual ok %d\n", (int)AEFlattenDesc(&event, buffer, 4, &actual), actual == flat);
    printf("flatten %d actual ok %d\n", (int)AEFlattenDesc(&event, buffer, flat, &actual), actual == flat);
    AppleEvent back = {typeNull, NULL};
    printf("unflatten %d", (int)AEUnflattenDesc(buffer, &back));
    show("", &back);
    AEDisposeDesc(&back);
    free(buffer);
    AEBuildDesc(&d, NULL, "{ list: [1, \"two\", 'thr '], rec: abcd{ x: 15 } }");
    flat = AESizeOfFlattenedDesc(&d);
    buffer = malloc((size_t)flat);
    AEFlattenDesc(&d, buffer, flat, &actual);
    AEUnflattenDesc(buffer, &back);
    show("record round trip", &back);
    free(buffer);
    AEDisposeDesc(&back);
    AEDisposeDesc(&d);
    AEDisposeDesc(&event);
    printf("flat size null %d\n", (int)AESizeOfFlattenedDesc(&d) > 0);

    AEInstallEventHandler('test', 'echo', echo, 0, false);
    AEBuildAppleEvent('test', 'echo', typeProcessSerialNumber, &self, sizeof(self), kAutoGenerateReturnID,
                      kAnyTransactionID, &event, NULL, "'----':\"ping\"");
    AppleEvent reply = {typeNull, NULL};
    printf("send message %d\n", (int)AESendMessage(&event, &reply, kAEWaitReply, kAEDefaultTimeout));
    char text[16] = {0};
    DescType type;
    Size size = 0;
    printf("reply %d %s\n", (int)AEGetParamPtr(&reply, keyDirectObject, typeChar, &type, text, 15, &size), text);
    AEDisposeDesc(&reply);
    AERemoveEventHandler('test', 'echo', echo, false);
    AEInstallEventHandler('test', 'echo', echo, (SRefCon)-1708, false);
    printf("send unhandled %d", (int)AESendMessage(&event, &reply, kAEWaitReply, kAEDefaultTimeout));
    SInt32 code = 0;
    printf(" error %d %d\n", (int)AEGetParamPtr(&reply, keyErrorNumber, typeSInt32, &type, &code, 4, &size), (int)code);
    AEDisposeDesc(&reply);
    printf("send no reply %d\n", (int)AESendMessage(&event, NULL, kAENoReply, kAEDefaultTimeout));
    AERemoveEventHandler('test', 'echo', echo, false);
    AEInstallEventHandler('test', 'echo', echo, (SRefCon)-50, false);
    printf("send failing %d", (int)AESendMessage(&event, &reply, kAEWaitReply, kAEDefaultTimeout));
    code = 0;
    printf(" error %d %d\n", (int)AEGetParamPtr(&reply, keyErrorNumber, typeSInt32, &type, &code, 4, &size), (int)code);
    AEDisposeDesc(&reply);
    AERemoveEventHandler('test', 'echo', echo, false);
    printf("send nobody %d", (int)AESendMessage(&event, &reply, kAEWaitReply, kAEDefaultTimeout));
    code = 0;
    printf(" error %d %d\n", (int)AEGetParamPtr(&reply, keyErrorNumber, typeSInt32, &type, &code, 4, &size), (int)code);
    AEDisposeDesc(&reply);
    AEDisposeDesc(&event);
    AERemoveEventHandler('test', 'echo', echo, false);
    return 0;
}
