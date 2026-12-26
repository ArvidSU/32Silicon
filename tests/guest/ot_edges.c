// sdk: 10.6
#include "open_transport.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static EndpointRef tcp(void)
{
    OSStatus err;
    return OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, NULL, &err);
}

static OSStatus bind_to(EndpointRef e, InetPort port, InetHost host, UInt32 queue, InetAddress *got)
{
    InetAddress wanted;
    OTInitInetAddress(&wanted, port, host);
    TBind request = {{0, sizeof(wanted), (UInt8 *)&wanted}, queue}, answer = {{sizeof(*got), 0, (UInt8 *)got}, 0};
    memset(got, 0, sizeof(*got));
    return OTBind(e, &request, &answer);
}

static OSStatus connect_to(EndpointRef e, InetHost host, InetPort port)
{
    InetAddress to;
    TCall call;
    OTInitInetAddress(&to, port, host);
    memset(&call, 0, sizeof(call));
    call.addr.len = sizeof(to);
    call.addr.buf = (UInt8 *)&to;
    return OTConnect(e, &call, NULL);
}

static volatile int events;
static OTEventCode last;
static int last_result;

static char late[80];

/* what comes in on another thread is printed by whoever waits for it */
static pascal void note(void *context, OTEventCode code, OTResult result, void *cookie)
{
    char text[80];
    snprintf(text, 80, "  %s: event %x result %d cookie %d", (char *)context, (unsigned)code, (int)result, cookie != NULL);
    if (context && code >= 0x20000000) puts(text);
    else if (context) strcpy(late, text);
    last = code;
    last_result = result;
    events++;
}

static int wait_for(int count)
{
    for (int k = 0; k < 100 && events < count; ++k) usleep(10000);
    if (late[0]) puts(late);
    late[0] = 0;
    return events;
}

static int wait_look(EndpointRef e, int what)
{
    for (int k = 0; k < 100 && OTLook(e) != what; ++k) usleep(10000);
    return (int)OTLook(e);
}

static int pair(EndpointRef *listener, EndpointRef *client, EndpointRef *worker)
{
    InetAddress a, from;
    TCall call;
    *listener = tcp(), *client = tcp(), *worker = tcp();
    if (bind_to(*listener, 0, 0x7f000001, 1, &a)) return 0;
    OTBind(*client, NULL, NULL);
    if (connect_to(*client, 0x7f000001, a.fPort)) return 0;
    wait_look(*listener, T_LISTEN);
    memset(&call, 0, sizeof(call));
    call.addr.maxlen = sizeof(from);
    call.addr.buf = (UInt8 *)&from;
    return OTListen(*listener, &call) == 0 && OTAccept(*listener, *worker, &call) == 0;
}

static void closed(EndpointRef a, EndpointRef b, EndpointRef c)
{
    OTCloseProvider(a);
    OTCloseProvider(b);
    OTCloseProvider(c);
}

static void refusals(void)
{
    InetAddress a, b;
    EndpointRef e = tcp(), f = tcp();
    printf("connect unbound %d\n", (int)connect_to(e, 0x7f000001, 1));
    printf("bind %d", (int)bind_to(e, 0, 0x7f000001, 0, &a));
    printf(" twice %d\n", (int)bind_to(e, 0, 0x7f000001, 0, &a));
    printf("port in use %d", (int)bind_to(f, a.fPort, 0x7f000001, 0, &b));
    printf(" the same %d", b.fPort == a.fPort);
    printf(" unbind %d", (int)OTUnbind(f));
    printf(" to listen %d", (int)bind_to(f, a.fPort, 0x7f000001, 1, &b));
    printf(" the same %d unbind %d\n", b.fPort == a.fPort, (int)OTUnbind(f));
    EndpointRef server = tcp(), third = tcp();
    printf("listening port: %d", (int)bind_to(server, 0, 0x7f000001, 1, &a));
    printf(" again %d", (int)bind_to(f, a.fPort, 0x7f000001, 1, &b));
    printf(" the same %d unbind %d", b.fPort == a.fPort, (int)OTUnbind(f));
    printf(" not to listen %d", (int)bind_to(third, a.fPort, 0x7f000001, 0, &b));
    printf(" the same %d\n", b.fPort == a.fPort);
    OTCloseProvider(server);
    OTCloseProvider(third);
    printf("other machine's address %d", (int)bind_to(f, 0, 0x01020304, 0, &b));
    printf(" unbind %d", (int)OTUnbind(f));
    printf(" low port %d", (int)bind_to(f, 81, 0x7f000001, 0, &b));
    printf(" unbind %d\n", (int)OTUnbind(f));
    InetAddress odd;
    OTInitInetAddress(&odd, 0, 0);
    odd.fAddressType = 99;
    TBind request = {{0, sizeof(odd), (UInt8 *)&odd}, 0};
    printf("bind to another family %d", (int)OTBind(f, &request, NULL));
    printf(" unbind %d", (int)OTUnbind(f));
    odd.fAddressType = AF_INET;
    request.addr.len = 4;
    printf(" short address %d", (int)OTBind(f, &request, NULL));
    printf(" unbind %d", (int)OTUnbind(f));
    request.addr.len = 0;
    printf(" no address %d state %d", (int)OTBind(f, &request, NULL), (int)OTGetEndpointState(f));
    TBind small = {{4, 0, (UInt8 *)&odd}, 0};
    printf(" unbind %d", (int)OTUnbind(f));
    printf(" small answer %d", (int)OTBind(f, NULL, &small));
    printf(" length %d state %d\n", (int)small.addr.len, (int)OTGetEndpointState(f));
    printf("refused: connect %d state %d look %d\n", (int)connect_to(e, 0x7f000001, 1), (int)OTGetEndpointState(e), (int)OTLook(e));
    TDiscon d;
    memset(&d, 0, sizeof(d));
    printf("rcvdisconnect %d", (int)OTRcvDisconnect(e, &d));
    printf(" reason %d state %d again %d\n", (int)d.reason, (int)OTGetEndpointState(e), (int)OTRcvDisconnect(e, &d));
    TCall nothing;
    memset(&nothing, 0, sizeof(nothing));
    printf("connect nowhere %d\n", (int)OTConnect(e, &nothing, NULL));
    OTSetNonBlocking(e);
    OTInstallNotifier(e, note, "refused");
    OTSetAsynchronous(e);
    printf("asynchronous connect %d\n", (int)connect_to(e, 0x7f000001, 1));
    wait_for(1);
    printf("look %d state %d\n", (int)OTLook(e), (int)OTGetEndpointState(e));
    printf("rcvconnect %d", (int)OTRcvConnect(e, NULL));
    printf(" rcvdisconnect %d", (int)OTRcvDisconnect(e, &d));
    printf(" reason %d state %d\n", (int)d.reason, (int)OTGetEndpointState(e));
    printf("close %d", (int)OTCloseProvider(e));
    printf(" nothing %d\n", (int)OTCloseProvider(NULL));
    OTCloseProvider(f);
}

static void by_name(void)
{
    InetAddress a, from;
    EndpointRef listener = tcp(), client = tcp();
    bind_to(listener, 0, 0x7f000001, 1, &a);
    OTBind(client, NULL, NULL);
    DNSAddress dns;
    char text[64];
    snprintf(text, sizeof(text), "localhost:%d", a.fPort);
    TCall call;
    memset(&call, 0, sizeof(call));
    call.addr.len = OTInitDNSAddress(&dns, text);
    call.addr.buf = (UInt8 *)&dns;
    printf("connect to a name %d state %d\n", (int)OTConnect(client, &call, NULL), (int)OTGetEndpointState(client));
    EndpointRef resolver = tcp();
    const char *names[] = {text, "localhost", "127.0.0.1", "127.0.0.1:80"};
    for (int k = 0; k < 4; ++k) {
        DNSAddress ask;
        memset(&from, 0, sizeof(from));
        TBind request = {{0, OTInitDNSAddress(&ask, (char *)names[k]), (UInt8 *)&ask}, 0}, answer = {{sizeof(from), 0, (UInt8 *)&from}, 0};
        printf("resolve %s %d", k % 3 ? "a host" : "a host and port", (int)OTResolveAddress(resolver, &request, &answer, 5000));
        printf(" length %d type %d host %08x port %d\n", (int)answer.addr.len, from.fAddressType, (unsigned)from.fHost,
               from.fPort == (k ? (k == 3 ? 80 : 0) : a.fPort));
    }
    OTCloseProvider(resolver);

    call.addr.maxlen = sizeof(from);
    call.addr.buf = (UInt8 *)&from;
    wait_look(listener, T_LISTEN);
    printf("listen %d\n", (int)OTListen(listener, &call));
    printf("reject %d state %d\n", (int)OTSndDisconnect(listener, &call), (int)OTGetEndpointState(listener));
    printf("client look %d", wait_look(client, T_DISCONNECT));
    TDiscon d;
    memset(&d, 0, sizeof(d));
    char data[8];
    OTFlags flags;
    printf(" rcv %d", (int)OTRcv(client, data, 8, &flags));
    printf(" rcvdisconnect %d", (int)OTRcvDisconnect(client, &d));
    printf(" reason %d state %d\n", (int)d.reason, (int)OTGetEndpointState(client));

    printf("orderly %d", (int)OTRcvOrderlyDisconnect(client));
    printf(" %d", (int)OTSndOrderlyDisconnect(client));
    printf(" state %d\n", (int)OTGetEndpointState(client));
    printf("connect again %d\n", (int)connect_to(client, 0x7f000001, a.fPort));
    wait_look(listener, T_LISTEN);
    printf("listen %d", (int)OTListen(listener, &call));
    printf(" accept on itself %d state %d\n", (int)OTAccept(listener, listener, &call), (int)OTGetEndpointState(listener));
    printf("snd %d\n", (int)OTSnd(client, "itself", 6, 0));
    wait_look(listener, T_DATA);
    printf("rcv %d\n", (int)OTRcv(listener, data, 8, &flags));
    printf("disconnect %d state %d", (int)OTSndDisconnect(client, NULL), (int)OTGetEndpointState(client));
    printf(" look %d", wait_look(listener, T_DISCONNECT));
    printf(" rcv %d", (int)OTRcvDisconnect(listener, &d));
    printf(" reason %d state %d\n", (int)d.reason, (int)OTGetEndpointState(listener));
    closed(listener, client, NULL);
}

static void *sender(void *e)
{
    usleep(100000);
    OTSnd(e, "late", 4, 0);
    return NULL;
}

static void data(void)
{
    EndpointRef l, c, w;
    printf("pair %d\n", pair(&l, &c, &w));
    char in[64] = {0};
    OTFlags flags;
    OTByteCount count;
    OTSnd(w, "0123456789", 10, 0);
    printf("look %d", wait_look(c, T_DATA));
    printf(" rcv %d", (int)OTRcv(c, in, 4, &flags));
    printf(" look %d", (int)OTLook(c));
    printf(" count %d", (int)OTCountDataBytes(c, &count));
    printf(" %d", (int)count);
    printf(" rcv %d", (int)OTRcv(c, in, 6, &flags));
    printf(" look %d", (int)OTLook(c));
    printf(" count %d\n", (int)OTCountDataBytes(c, &count));

    OTSnd(w, "ab", 2, 0);
    wait_look(c, T_DATA);
    printf("rcv exactly %d", (int)OTRcv(c, in, 2, &flags));
    OTSnd(w, "cd", 2, 0);
    printf(" look %d", wait_look(c, T_DATA));
    printf(" rcv part %d", (int)OTRcv(c, in, 1, &flags));
    OTSnd(w, "ef", 2, 0);
    printf(" look %d", wait_look(c, T_DATA));
    printf(" rcv %d %d\n", (int)OTRcv(c, in, 9, &flags), (int)OTRcv(c, in, 9, &flags));

    OTSetBlocking(c);
    pthread_t t;
    pthread_create(&t, NULL, sender, w);
    memset(in, 0, sizeof(in));
    printf("blocking rcv %d", (int)OTRcv(c, in, 10, &flags));
    printf(" '%s'\n", in);
    pthread_join(t, NULL);
    OTSetNonBlocking(c);

    OTData second = {NULL, "world", 5}, first = {&second, "hello ", 6};
    printf("snd pieces %d\n", (int)OTSnd(w, &first, kNetbufDataIsOTData, 0));
    wait_look(c, T_DATA);
    OTBuffer *buffer = NULL;
    int got = (int)OTRcv(c, &buffer, kOTNetbufDataIsOTBufferStar, &flags);
    printf("rcv buffers %d", got);
    if (got > 0) {
        OTBufferInfo info;
        OTInitBufferInfo(&info, buffer);
        count = sizeof(in);
        memset(in, 0, sizeof(in));
        printf(" size %d", (int)OTBufferDataSize(buffer));
        printf(" read %d", OTReadBuffer(&info, in, &count));
        printf(" %d '%s'", (int)count, in);
        OTReleaseBuffer(buffer);
    }
    printf("\n");

    static char big[65536];
    events = 0;
    OTInstallNotifier(w, note, NULL);
    int total = 0, sent, received = 0;
    for (int k = 0; k < 1000 && (sent = (int)OTSnd(w, big, sizeof(big), 0)) > 0; ++k) total += sent;
    printf("until full: %d, sent %d\n", sent, total > 65536);
    while (received < total) {
        got = (int)OTRcv(c, big, sizeof(big), &flags);
        if (got > 0) received += got;
        else if (got != kOTNoDataErr) break;
        else usleep(1000);
    }
    printf("go ahead %d %x\n", wait_for(1) > 0, (unsigned)last);
    printf("received all %d, look %d, snd %d\n", received == total, (int)OTLook(w), (int)OTSnd(w, big, 5, 0));
    wait_look(c, T_DATA);
    printf("rcv %d\n", (int)OTRcv(c, big, 100, &flags));
    printf("expedited %d", (int)OTSnd(w, "!", 1, T_EXPEDITED));
    wait_look(c, T_EXDATA);
    printf(" look %d", (int)OTLook(c));
    flags = 0;
    printf(" rcv %d", (int)OTRcv(c, in, 10, &flags));
    printf(" flags %x\n", (unsigned)flags);
    printf("snd nothing %d\n", (int)OTSnd(w, "", 0, 0));
    printf("close the peer %d\n", (int)OTCloseProvider(w));
    printf("look %d\n", wait_look(c, T_ORDREL) ? (int)OTLook(c) : 0);
    closed(l, c, NULL);
}

static void modes(void)
{
    EndpointRef e = tcp();
    printf("blocking %d %d", (int)OTSetBlocking(e), OTIsBlocking(e) != 0);
    printf(" %d %d", (int)OTSetNonBlocking(e), OTIsBlocking(e));
    printf(" async %d %d", (int)OTSetAsynchronous(e), OTIsSynchronous(e));
    printf(" %d %d", (int)OTSetSynchronous(e), OTIsSynchronous(e));
    printf(" acks %d %d", (int)OTAckSends(e), OTIsAckingSends(e));
    printf(" %d %d\n", (int)OTDontAckSends(e), OTIsAckingSends(e));
    printf("idle events %d cancel %d ioctl %d\n", (int)OTUseSyncIdleEvents(e, true), (int)OTCancelSynchronousCalls(e, kOTCanceledErr),
           (int)OTIoctl(e, I_OTGetMiscellaneousEvents, (void *)1));
    printf("enter with no notifier %d\n", OTEnterNotifier(e));
    OTLeaveNotifier(e);
    OTInstallNotifier(e, note, "modes");
    printf("acks %d %d", (int)OTAckSends(e), OTIsAckingSends(e));
    printf(" %d %d\n", (int)OTDontAckSends(e), OTIsAckingSends(e));
    printf("enter %d", OTEnterNotifier(e));
    printf(" again %d\n", OTEnterNotifier(e));
    OTSetAsynchronous(e);
    events = 0;
    printf("bind inside %d", (int)OTBind(e, NULL, NULL));
    printf(" events %d\n", events);
    printf("leave\n");
    OTLeaveNotifier(e);
    printf("events %d\n", wait_for(1));
    OTRemoveNotifier(e);
    events = 0;
    printf("unbind without a notifier %d events %d state %d\n", (int)OTUnbind(e), events, (int)OTGetEndpointState(e));
    TEndpointInfo info;
    printf("endpoint info %d %d\n", (int)OTGetEndpointInfo(e, &info), (int)info.addr);
    OTCloseProvider(e);
}

static void more_modes(void)
{
    EndpointRef l, c, w;
    printf("pair %d\n", pair(&l, &c, &w));
    char in[64];
    OTFlags flags;
    OTInstallNotifier(c, note, "client");
    OTInstallNotifier(w, note, "worker");
    printf("acks %d\n", (int)OTAckSends(w));
    events = 0;
    int sent = (int)OTSnd(w, "acked", 5, 0);
    printf("snd %d\n", sent);
    int seen = wait_for(2);
    printf("events %d\n", seen);
    printf("rcv %d %d\n", (int)OTRcv(c, in, 9, &flags), (int)OTRcv(c, in, 9, &flags));
    OTDontAckSends(w);

    events = 0;
    printf("enter %d\n", OTEnterNotifier(c));
    OTSnd(w, "held", 4, 0);
    usleep(100000);
    printf("events %d look %d\n", events, (int)OTLook(c));
    OTLeaveNotifier(c);
    printf("events %d\n", wait_for(1));
    printf("rcv %d %d\n", (int)OTRcv(c, in, 9, &flags), (int)OTRcv(c, in, 9, &flags));

    OTSetBlocking(c);
    OTUseSyncIdleEvents(c, true);
    OTRemoveNotifier(c);
    OTInstallNotifier(c, note, NULL);
    pthread_t t;
    pthread_create(&t, NULL, sender, w);
    events = 0;
    printf("rcv %d", (int)OTRcv(c, in, 9, &flags));
    printf(" idle events %d\n", events > 1);
    pthread_join(t, NULL);
    OTRemoveNotifier(c);
    OTRemoveNotifier(w);
    closed(l, c, w);
}

static volatile int ran;
static void task(void *arg)
{
    ran += (int)(intptr_t)arg;
}

static void tasks(void)
{
    OTDeferredTaskRef d = OTCreateDeferredTask(task, (void *)1);
    printf("deferred %d schedule %d\n", d != 0, OTScheduleDeferredTask(d));
    for (int k = 0; k < 100 && !ran; ++k) usleep(10000);
    printf("ran %d destroy %d\n", ran, (int)OTDestroyDeferredTask(d));
    ran = 0;
    OTTimerTask t = OTCreateTimerTask(task, (void *)2);
    printf("timer %d cancel %d schedule %d", t != 0, OTCancelTimerTask(t), OTScheduleTimerTask(t, 100));
    printf(" early %d", ran);
    for (int k = 0; k < 100 && !ran; ++k) usleep(10000);
    printf(" ran %d cancel %d\n", ran, OTCancelTimerTask(t));
    ran = 0;
    OTScheduleTimerTask(t, 50);
    printf("cancelled %d", OTCancelTimerTask(t));
    usleep(150000);
    printf(" ran %d\n", ran);
    OTDestroyTimerTask(t);
}

static void services(void)
{
    events = 0;
    printf("open services %d\n", (int)OTAsyncOpenInternetServices(kDefaultInternetServicesPath, 0, note, "services"));
    printf("events %d\n", wait_for(1));
    OSStatus err;
    InetSvcRef s = OTOpenInternetServices(kDefaultInternetServicesPath, 0, &err);
    OTInstallNotifier(s, note, "names");
    OTSetAsynchronous(s);
    InetHostInfo info;
    memset(&info, 0, sizeof(info));
    events = 0;
    printf("look up %d\n", (int)OTInetStringToAddress(s, "localhost", &info));
    printf("events %d", wait_for(1));
    printf(" %x result %d name '%s' %08x\n", (unsigned)last, last_result, info.name, (unsigned)info.addrs[0]);
    OTCloseProvider(s);
}

static void ports(void)
{
    OTPortRecord p;
    for (int k = 0; k < 20; ++k) {
        memset(&p, 0, sizeof(p));
        if (!OTGetIndexedPort(&p, k)) break;
        if (OTGetDeviceTypeFromPortRef(p.fRef) != kOTEthernetDevice) continue;
        printf("ethernet: %08x flags %x info %x caps %x kids %d name '%.2s' module '%s' slot '%s' resource '%s'\n", (unsigned)p.fRef, (unsigned)p.fPortFlags,
               (unsigned)p.fInfoFlags, (unsigned)p.fCapabilities, (int)p.fNumChildPorts, p.fPortName, p.fModuleName, p.fSlotID, p.fResourceInfo);
        break;
    }
}

int main(void)
{
    InitOpenTransport();
    refusals();
    by_name();
    data();
    modes();
    more_modes();
    tasks();
    services();
    ports();
    CloseOpenTransport();
    return 0;
}
