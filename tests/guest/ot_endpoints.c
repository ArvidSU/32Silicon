// sdk: 10.6
#include "open_transport.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *event(OTEventCode code)
{
    static char text[16];
    switch (code) {
    case T_LISTEN: return "T_LISTEN";
    case T_CONNECT: return "T_CONNECT";
    case T_DATA: return "T_DATA";
    case T_DISCONNECT: return "T_DISCONNECT";
    case T_ORDREL: return "T_ORDREL";
    case T_GODATA: return "T_GODATA";
    case T_PASSCON: return "T_PASSCON";
    case T_BINDCOMPLETE: return "T_BINDCOMPLETE";
    case T_UNBINDCOMPLETE: return "T_UNBINDCOMPLETE";
    case T_ACCEPTCOMPLETE: return "T_ACCEPTCOMPLETE";
    case T_DISCONNECTCOMPLETE: return "T_DISCONNECTCOMPLETE";
    case T_OPENCOMPLETE: return "T_OPENCOMPLETE";
    case T_GETPROTADDRCOMPLETE: return "T_GETPROTADDRCOMPLETE";
    case T_GETINFOCOMPLETE: return "T_GETINFOCOMPLETE";
    case T_OPTMGMTCOMPLETE: return "T_OPTMGMTCOMPLETE";
    case T_DNRSTRINGTOADDRCOMPLETE: return "T_DNRSTRINGTOADDRCOMPLETE";
    }
    snprintf(text, sizeof(text), "%08x", (unsigned)code);
    return text;
}

static void show_info(const char *name, const TEndpointInfo *i)
{
    printf("%s: addr %d options %d tsdu %d etsdu %d connect %d discon %d service %u flags %x\n", name, (int)i->addr, (int)i->options,
           (int)i->tsdu, (int)i->etsdu, (int)i->connect, (int)i->discon, (unsigned)i->servtype, (unsigned)i->flags);
}

static OSStatus bind_to(EndpointRef e, InetPort port, InetHost host, UInt32 queue, InetAddress *got, UInt32 *got_queue)
{
    InetAddress wanted;
    OTInitInetAddress(&wanted, port, host);
    TBind request = {{0, sizeof(wanted), (UInt8 *)&wanted}, queue}, answer = {{sizeof(*got), 0, (UInt8 *)got}, 0};
    memset(got, 0, sizeof(*got));
    OSStatus err = OTBind(e, &request, &answer);
    if (got_queue) *got_queue = answer.qlen;
    return err;
}

static void state(const char *when, EndpointRef e)
{
    printf("%s: state %d look %d\n", when, (int)OTGetEndpointState(e), (int)OTLook(e));
}

static void synchronous(void)
{
    OSStatus err = 1;
    TEndpointInfo info;
    memset(&info, 0xee, sizeof(info));
    EndpointRef listener = OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, &info, &err);
    printf("open %d %d\n", (int)err, listener != NULL);
    show_info("tcp", &info);
    printf("sync %d blocking %d acking %d\n", OTIsSynchronous(listener), OTIsBlocking(listener), OTIsAckingSends(listener));
    state("opened", listener);

    InetAddress address;
    UInt32 queue = 0;
    err = bind_to(listener, 0, 0, 5, &address, &queue);
    printf("bind %d: type %d port %d host %08x queue %d\n", (int)err, address.fAddressType, address.fPort != 0,
           (unsigned)address.fHost, (int)queue);
    state("bound", listener);
    InetPort port = address.fPort;

    EndpointRef client = OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, NULL, &err);
    printf("client open %d, bind %d\n", (int)err, (int)OTBind(client, NULL, NULL));
    TCall call;
    memset(&call, 0, sizeof(call));
    char data[64];
    OTFlags flags = 0;
    printf("too early: rcv %d snd %d", (int)OTRcv(client, data, sizeof(data), &flags), (int)OTSnd(client, data, 1, 0));
    printf(" listen %d rcvconnect %d rcvdisconnect %d\n", (int)OTListen(client, &call), (int)OTRcvConnect(client, NULL),
           (int)OTRcvDisconnect(client, NULL));

    OTSetNonBlocking(listener);
    InetAddress from;
    call.addr.maxlen = sizeof(from);
    call.addr.buf = (UInt8 *)&from;
    printf("nobody yet: listen %d\n", (int)OTListen(listener, &call));

    TCall out;
    InetAddress to;
    OTInitInetAddress(&to, port, 0x7f000001);
    memset(&out, 0, sizeof(out));
    out.addr.len = sizeof(to);
    out.addr.buf = (UInt8 *)&to;
    OTSetNonBlocking(client);
    err = OTConnect(client, &out, NULL);
    printf("connect without waiting %d state %d\n", (int)err, (int)OTGetEndpointState(client));
    for (int k = 0; k < 100 && OTLook(listener) != T_LISTEN; ++k) usleep(10000);
    state("listener has a caller", listener);
    err = OTListen(listener, &call);
    printf("listen %d: length %d type %d host %08x port %d\n", (int)err, (int)call.addr.len, from.fAddressType, (unsigned)from.fHost,
           from.fPort != 0);
    state("listener has listened", listener);
    EndpointRef worker = OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, NULL, &err);
    OTSetBlocking(listener);
    err = OTAccept(listener, worker, &call);
    printf("accept %d\n", (int)err);
    state("listener has accepted", listener);
    state("worker", worker);
    for (int k = 0; k < 100 && OTLook(client) != T_CONNECT; ++k) usleep(10000);
    state("client is called back", client);
    InetAddress peer;
    memset(&peer, 0, sizeof(peer));
    TCall back;
    memset(&back, 0, sizeof(back));
    back.addr.maxlen = sizeof(peer);
    back.addr.buf = (UInt8 *)&peer;
    err = OTRcvConnect(client, &back);
    printf("rcvconnect %d: length %d host %08x port %d\n", (int)err, (int)back.addr.len, (unsigned)peer.fHost, peer.fPort == port);
    state("client is connected", client);

    InetAddress mine, theirs;
    memset(&mine, 0, sizeof(mine));
    memset(&theirs, 0, sizeof(theirs));
    TBind local = {{sizeof(mine), 0, (UInt8 *)&mine}, 0}, remote = {{sizeof(theirs), 0, (UInt8 *)&theirs}, 0};
    err = OTGetProtAddress(client, &local, &remote);
    printf("addresses %d: mine %08x %d, theirs %08x %d\n", (int)err, (unsigned)mine.fHost, mine.fPort == from.fPort,
           (unsigned)theirs.fHost, theirs.fPort == port);

    printf("no data: rcv %d", (int)OTRcv(client, data, sizeof(data), &flags));
    OTByteCount waiting = 77;
    err = OTCountDataBytes(client, &waiting);
    printf(" count %d %d\n", (int)err, err ? 0 : (int)waiting);
    printf("snd %d\n", (int)OTSnd(worker, "hello, transport", 16, 0));
    for (int k = 0; k < 100 && OTLook(client) != T_DATA; ++k) usleep(10000);
    state("client has data", client);
    err = OTCountDataBytes(client, &waiting);
    printf("count %d %d\n", (int)err, (int)waiting);
    memset(data, 0, sizeof(data));
    flags = 0x77;
    int got = (int)OTRcv(client, data, 5, &flags);
    printf("rcv %d '%s' flags %x\n", got, data, (unsigned)flags);
    memset(data, 0, sizeof(data));
    got = (int)OTRcv(client, data, sizeof(data), &flags);
    printf("rcv %d '%s' flags %x\n", got, data, (unsigned)flags);
    printf("rcv %d\n", (int)OTRcv(client, data, sizeof(data), &flags));

    printf("orderly %d\n", (int)OTSndOrderlyDisconnect(client));
    state("client has closed", client);
    printf("snd after closing %d\n", (int)OTSnd(client, "x", 1, 0));
    for (int k = 0; k < 100 && OTLook(worker) != T_ORDREL; ++k) usleep(10000);
    state("worker sees it", worker);
    printf("worker rcv %d\n", (int)OTRcv(worker, data, sizeof(data), &flags));
    printf("worker rcv orderly %d\n", (int)OTRcvOrderlyDisconnect(worker));
    state("worker knows", worker);
    printf("worker orderly %d\n", (int)OTSndOrderlyDisconnect(worker));
    state("worker is done", worker);
    for (int k = 0; k < 100 && OTLook(client) != T_ORDREL; ++k) usleep(10000);
    state("client sees it", client);
    printf("client rcv orderly %d\n", (int)OTRcvOrderlyDisconnect(client));
    state("client is done", client);
    printf("unbind %d\n", (int)OTUnbind(client));
    state("client is unbound", client);
    printf("close %d %d %d\n", (int)OTCloseProvider(client), (int)OTCloseProvider(worker), (int)OTCloseProvider(listener));
}

#include <pthread.h>
static pthread_t main_thread;
static volatile int events;
static EndpointRef cookie_of;

static pthread_mutex_t lines_lock = PTHREAD_MUTEX_INITIALIZER;
static char lines[16][80];
static int line_count;

/* completions arrive inside the call; the others whenever the thread that watches the connections gets to them */
static pascal void note(void *context, OTEventCode code, OTResult result, void *cookie)
{
    if (code >= 0x20000000) {
        printf("  event %s %s result %d cookie %d main %d\n", (char *)context, event(code), (int)result, cookie != NULL, pthread_self() == main_thread);
    } else {
        pthread_mutex_lock(&lines_lock);
        snprintf(lines[line_count++], 80, "  event %s %s result %d cookie %d", (char *)context, event(code), (int)result, cookie != NULL);
        pthread_mutex_unlock(&lines_lock);
    }
    if (code == T_OPENCOMPLETE) cookie_of = cookie;
    events++;
}

static int order(const void *a, const void *b) { return strcmp(a, b); }

static void wait_events(int n, const char *what)
{
    int k;
    for (k = 0; k < 50 && events < n; ++k) usleep(10000);
    printf("  after sleeping: %d\n", events >= n);
    if (events < n) {
        for (k = 0; k < 50 && events < n; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, false);
        printf("  after run loop: %d\n", events >= n);
    }
    pthread_mutex_lock(&lines_lock);
    qsort(lines, line_count, 80, order);
    for (k = 0; k < line_count; ++k) puts(lines[k]);
    line_count = 0;
    pthread_mutex_unlock(&lines_lock);
    events = 0;
}

static void asynchronous(void)
{
    main_thread = pthread_self();
    OSStatus err;
    printf("async open %d\n", (int)OTAsyncOpenEndpoint(OTCreateConfiguration(kTCPName), 0, NULL, note, "client"));
    printf("  (returned)\n");
    wait_events(1, "open");
    EndpointRef client = cookie_of;
    printf("sync %d blocking %d state %d\n", OTIsSynchronous(client), OTIsBlocking(client), (int)OTGetEndpointState(client));
    EndpointRef listener = OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, NULL, &err);
    InetAddress address;
    printf("listener bind %d\n", (int)bind_to(listener, 0, 0x7f000001, 1, &address, NULL));
    printf("install %d\n", (int)OTInstallNotifier(listener, note, "listener"));
    printf("again %d\n", (int)OTInstallNotifier(listener, note, "listener"));
    printf("set async %d\n", (int)OTSetAsynchronous(listener));

    printf("async bind %d\n", (int)OTBind(client, NULL, NULL));
    printf("  (returned) state %d\n", (int)OTGetEndpointState(client));
    wait_events(1, "bind");
    printf("state %d\n", (int)OTGetEndpointState(client));
    TCall out;
    memset(&out, 0, sizeof(out));
    out.addr.len = sizeof(address);
    out.addr.buf = (UInt8 *)&address;
    printf("async connect %d state %d\n", (int)OTConnect(client, &out, NULL), (int)OTGetEndpointState(client));
    wait_events(2, "connect");
    printf("look: client %d listener %d\n", (int)OTLook(client), (int)OTLook(listener));
    printf("states: client %d listener %d\n", (int)OTGetEndpointState(client), (int)OTGetEndpointState(listener));
    printf("rcvconnect %d state %d\n", (int)OTRcvConnect(client, NULL), (int)OTGetEndpointState(client));
    InetAddress from;
    TCall call;
    memset(&call, 0, sizeof(call));
    call.addr.maxlen = sizeof(from);
    call.addr.buf = (UInt8 *)&from;
    printf("listen %d\n", (int)OTListen(listener, &call));
    EndpointRef worker = OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, NULL, &err);
    OTInstallNotifier(worker, note, "worker");
    OTSetAsynchronous(worker);
    printf("accept %d\n", (int)OTAccept(listener, worker, &call));
    wait_events(2, "accept");
    printf("states: worker %d listener %d\n", (int)OTGetEndpointState(worker), (int)OTGetEndpointState(listener));
    printf("snd %d\n", (int)OTSnd(client, "abc", 3, 0));
    wait_events(1, "data");
    char data[32] = {0};
    OTFlags flags;
    printf("more snd %d\n", (int)OTSnd(client, "def", 3, 0));
    wait_events(1, "more data without having read");
    printf("rcv %d\n", (int)OTRcv(worker, data, sizeof(data), &flags));
    printf("rcv %d\n", (int)OTRcv(worker, data, sizeof(data), &flags));
    printf("more snd %d\n", (int)OTSnd(client, "def", 3, 0));
    wait_events(1, "more data");
    printf("rcv %d\n", (int)OTRcv(worker, data, sizeof(data), &flags));
    printf("rcv %d\n", (int)OTRcv(worker, data, sizeof(data), &flags));
    TBind a = {{sizeof(from), 0, (UInt8 *)&from}, 0};
    printf("prot address %d\n", (int)OTGetProtAddress(worker, &a, NULL));
    wait_events(1, "prot address");
    printf("orderly %d\n", (int)OTSndOrderlyDisconnect(client));
    wait_events(1, "orderly");
    printf("rcv %d look %d\n", (int)OTRcv(worker, data, sizeof(data), &flags), (int)OTLook(worker));
    printf("rcv orderly %d state %d\n", (int)OTRcvOrderlyDisconnect(worker), (int)OTGetEndpointState(worker));
    printf("abort %d state %d\n", (int)OTSndDisconnect(worker, NULL), (int)OTGetEndpointState(worker));
    wait_events(2, "abort");
    printf("states: client %d %d worker %d %d\n", (int)OTGetEndpointState(client), (int)OTLook(client), (int)OTGetEndpointState(worker), (int)OTLook(worker));
    printf("unbind %d\n", (int)OTUnbind(worker));
    wait_events(1, "unbind");
    printf("state worker %d\n", (int)OTGetEndpointState(worker));
    printf("close %d %d %d\n", (int)OTCloseProvider(client), (int)OTCloseProvider(worker), (int)OTCloseProvider(listener));
    wait_events(1, "close");
}

int main(void)
{
    printf("init %d\n", (int)InitOpenTransport());
    synchronous();
    asynchronous();
    CloseOpenTransport();
    return 0;
}
