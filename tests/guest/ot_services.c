// sdk: 10.6
#include "open_transport.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static OTConfigurationRef config(const char *path) { return OTCreateConfiguration(path); }

static const char *kind(OTConfigurationRef c)
{
    return c == kOTInvalidConfigurationPtr ? "invalid" : c == kOTNoMemoryConfigurationPtr ? "no memory" : "made";
}

static EndpointRef udp(InetPort port, InetHost host, InetAddress *got)
{
    OSStatus err;
    EndpointRef e = OTOpenEndpoint(config(kUDPName), 0, NULL, &err);
    InetAddress wanted;
    OTInitInetAddress(&wanted, port, host);
    TBind request = {{0, sizeof(wanted), (UInt8 *)&wanted}, 0}, answer = {{sizeof(*got), 0, (UInt8 *)got}, 0};
    printf("udp open %d bind %d queue %d\n", (int)err, (int)OTBind(e, &request, &answer), (int)answer.qlen);
    return e;
}

static void datagrams(void)
{
    OSStatus err;
    TEndpointInfo i;
    EndpointRef e = OTOpenEndpoint(config(kUDPName), 0, &i, &err);
    printf("udp: addr %d options %d tsdu %d etsdu %d connect %d discon %d service %u flags %x\n", (int)i.addr, (int)i.options,
           (int)i.tsdu, (int)i.etsdu, (int)i.connect, (int)i.discon, (unsigned)i.servtype, (unsigned)i.flags);
    TUnitData u;
    memset(&u, 0, sizeof(u));
    printf("unbound: snd %d rcv %d\n", (int)OTSndUData(e, &u), (int)OTRcvUData(e, &u, NULL));
    OTCloseProvider(e);

    InetAddress a, b, from;
    e = udp(0, 0x7f000001, &a);
    EndpointRef other = udp(0, 0x7f000001, &b);
    printf("states %d %d, host %08x\n", (int)OTGetEndpointState(e), (int)OTGetEndpointState(other), (unsigned)a.fHost);
    char data[64] = "a datagram";
    u.addr.len = sizeof(b);
    u.addr.buf = (UInt8 *)&b;
    u.udata.len = 10;
    u.udata.buf = (UInt8 *)data;
    printf("snd %d\n", (int)OTSndUData(e, &u));
    memcpy(data, "second one", 10);
    u.udata.len = 6;
    printf("snd %d\n", (int)OTSndUData(e, &u));
    for (int k = 0; k < 100 && OTLook(other) != T_DATA; ++k) usleep(10000);
    printf("look %d\n", (int)OTLook(other));
    OTByteCount count = 0;
    err = OTCountDataBytes(other, &count);
    printf("count %d %d\n", (int)err, (int)count);
    char in[64] = {0};
    TUnitData r;
    memset(&r, 0, sizeof(r));
    r.addr.maxlen = sizeof(from);
    r.addr.buf = (UInt8 *)&from;
    r.udata.maxlen = 4;
    r.udata.buf = (UInt8 *)in;
    OTFlags flags = 0x77;
    err = OTRcvUData(other, &r, &flags);
    printf("rcv %d: '%s' %d flags %x address %d from %d\n", (int)err, in, (int)r.udata.len, (unsigned)flags, (int)r.addr.len, from.fPort == a.fPort);
    memset(in, 0, sizeof(in));
    r.udata.maxlen = sizeof(in);
    err = OTRcvUData(other, &r, &flags);
    printf("rcv %d: '%s' %d flags %x\n", (int)err, in, (int)r.udata.len, (unsigned)flags);
    memset(in, 0, sizeof(in));
    err = OTRcvUData(other, &r, &flags);
    printf("rcv %d: '%s' %d flags %x\n", (int)err, in, (int)r.udata.len, (unsigned)flags);
    printf("rcv %d look %d\n", (int)OTRcvUData(other, &r, &flags), (int)OTLook(other));
    printf("wrong kind: snd %d connect %d listen %d orderly %d\n", (int)OTSnd(e, data, 3, 0), (int)OTConnect(e, NULL, NULL),
           (int)OTListen(e, NULL), (int)OTSndOrderlyDisconnect(e));
    TUDErr uderr;
    memset(&uderr, 0, sizeof(uderr));
    printf("rcv error %d\n", (int)OTRcvUDErr(e, &uderr));
    b.fPort = 1;
    u.udata.len = 0;
    printf("snd nothing %d\n", (int)OTSndUData(e, &u));
    printf("close %d %d\n", (int)OTCloseProvider(e), (int)OTCloseProvider(other));
}

static void option(EndpointRef e, const char *name, UInt32 level, UInt32 option, UInt32 size, UInt32 value, OTFlags how)
{
    UInt8 in[64] = {0}, out[512] = {0};
    TOption *o = (TOption *)in, *p = (TOption *)out;
    o->len = kOTOptionHeaderSize + size;
    o->level = level;
    o->name = option;
    o->value[0] = value;
    TOptMgmt request = {{0, o->len, in}, how}, result = {{sizeof(out), 0, out}, 0};
    OSStatus err = OTOptionManagement(e, &request, &result);
    printf("%s: %d flags %x length %d", name, (int)err, (unsigned)result.flags, (int)result.opt.len);
    if (!err && result.opt.len) printf(" option %d %x %x status %x value %x", (int)p->len, (unsigned)p->level, (unsigned)p->name,
                                       (unsigned)p->status, (unsigned)p->value[0]);
    printf("\n");
}

static void options(void)
{
    OSStatus err;
    EndpointRef e = OTOpenEndpoint(config(kTCPName), 0, NULL, &err);
    option(e, "nodelay now", INET_TCP, TCP_NODELAY, 4, 0, T_CURRENT);
    option(e, "nodelay on", INET_TCP, TCP_NODELAY, 4, T_YES, T_NEGOTIATE);
    option(e, "nodelay now", INET_TCP, TCP_NODELAY, 4, 0, T_CURRENT);
    option(e, "nodelay default", INET_TCP, TCP_NODELAY, 4, 0, T_DEFAULT);
    option(e, "nodelay check", INET_TCP, TCP_NODELAY, 4, T_YES, T_CHECK);
    option(e, "reuse on", INET_IP, kIP_REUSEADDR, 4, T_YES, T_NEGOTIATE);
    option(e, "reuse now", INET_IP, kIP_REUSEADDR, 4, 0, T_CURRENT);
    option(e, "ttl on", INET_IP, kIP_TTL, 1, 33, T_NEGOTIATE);
    option(e, "ttl now", INET_IP, kIP_TTL, 1, 0, T_CURRENT);
    option(e, "keepalive now", INET_TCP, TCP_KEEPALIVE, 8, 0, T_CURRENT);
    option(e, "linger on", XTI_GENERIC, XTI_LINGER, 8, T_YES, T_NEGOTIATE);
    option(e, "send buffer", XTI_GENERIC, XTI_SNDBUF, 4, 30000, T_NEGOTIATE);
    option(e, "send buffer now", XTI_GENERIC, XTI_SNDBUF, 4, 0, T_CURRENT);
    option(e, "unknown", INET_TCP, 0x7777, 4, 1, T_NEGOTIATE);
    option(e, "unknown level", 0x4444, 1, 4, 1, T_NEGOTIATE);
    option(e, "broadcast on tcp", INET_IP, kIP_BROADCAST, 4, T_YES, T_NEGOTIATE);
    OTCloseProvider(e);
    e = OTOpenEndpoint(config(kUDPName), 0, NULL, &err);
    option(e, "broadcast on", INET_IP, kIP_BROADCAST, 4, T_YES, T_NEGOTIATE);
    option(e, "broadcast now", INET_IP, kIP_BROADCAST, 4, 0, T_CURRENT);
    option(e, "udp checksum", INET_UDP, UDP_CHECKSUM, 4, T_NO, T_NEGOTIATE);
    OTCloseProvider(e);
}

static void configurations(void)
{
    const char *paths[] = {"tcp", "udp", "tcp,ip", "tcp(NoDelay=1)", "nonsense", "", "rawip", "adsp,ddp", "ddp", "serialA", "nbp", "TCP", "tcp,"};
    for (int k = 0; k < sizeof(paths) / sizeof(paths[0]); ++k) {
        OSStatus err = 1;
        OTConfigurationRef c = config(paths[k]);
        printf("'%s': %s", paths[k], kind(c));
        EndpointRef e = OTOpenEndpoint(c, 0, NULL, &err);
        printf(" open %d %d\n", (int)err, e != NULL);
        if (e) OTCloseProvider(e);
    }
    OTConfigurationRef c = config("tcp"), clone = OTCloneConfiguration(c);
    printf("clone %s, another %d\n", kind(clone), clone != c);
    OTDestroyConfiguration(c);
    OSStatus err = 1;
    EndpointRef e = OTOpenEndpoint(clone, 0, NULL, &err);
    printf("open the clone %d\n", (int)err);
    OTCloseProvider(e);
    err = 1;
    e = OTOpenEndpoint(kOTInvalidConfigurationPtr, 0, NULL, &err);
    printf("open invalid %d %d", (int)err, e != NULL);
    e = OTOpenEndpoint(kOTNoMemoryConfigurationPtr, 0, NULL, &err);
    printf(" no memory %d %d\n", (int)err, e != NULL);
}

static void allocations(void)
{
    OSStatus err;
    EndpointRef e = OTOpenEndpoint(config(kTCPName), 0, NULL, &err);
    TBind *bind = OTAlloc(e, T_BIND, T_ADDR, &err);
    printf("bind %d: %d %d %d queue %d\n", (int)err, (int)bind->addr.maxlen, (int)bind->addr.len, bind->addr.buf != NULL, (int)bind->qlen);
    TCall *call = OTAlloc(e, T_CALL, T_ALL, &err);
    printf("call %d: %d %d, %d %d, %d %d\n", (int)err, (int)call->addr.maxlen, call->addr.buf != NULL, (int)call->opt.maxlen,
           call->opt.buf != NULL, (int)call->udata.maxlen, call->udata.buf != NULL);
    TDiscon *discon = OTAlloc(e, T_DIS, 0, &err);
    printf("discon %d: %d %d\n", (int)err, (int)discon->udata.maxlen, discon->udata.buf != NULL);
    TOptMgmt *opt = OTAlloc(e, T_OPTMGMT, T_OPT, &err);
    printf("options %d: %d %d\n", (int)err, (int)opt->opt.maxlen, opt->opt.buf != NULL);
    TEndpointInfo *info = OTAlloc(e, T_INFO, 0, &err);
    printf("info %d: %d\n", (int)err, info != NULL);
    void *bad = OTAlloc(e, 99, T_ALL, &err);
    printf("bad kind %d: %d\n", (int)err, bad != NULL);
    printf("free %d %d %d %d %d", (int)OTFree(bind, T_BIND), (int)OTFree(call, T_CALL), (int)OTFree(discon, T_DIS), (int)OTFree(opt, T_OPTMGMT), (int)OTFree(info, T_INFO));
    printf(" nothing %d\n", (int)OTFree(NULL, T_BIND));
    OTCloseProvider(e);
    e = OTOpenEndpoint(config(kUDPName), 0, NULL, &err);
    TUnitData *u = OTAlloc(e, T_UNITDATA, T_ALL, &err);
    printf("unitdata %d: %d %d %d\n", (int)err, (int)u->addr.maxlen, (int)u->opt.maxlen, (int)u->udata.maxlen);
    printf("free %d\n", (int)OTFree(u, T_UNITDATA));
    OTCloseProvider(e);
}

static void names(void)
{
    OSStatus err = 1;
    InetSvcRef services = OTOpenInternetServices(kDefaultInternetServicesPath, 0, &err);
    printf("services %d %d sync %d blocking %d\n", (int)err, services != NULL, OTIsSynchronous(services), OTIsBlocking(services));
    InetHostInfo info;
    const char *hosts[] = {"127.0.0.1", "localhost", "no such host.invalid", "", "10.1.2"};
    for (int k = 0; k < 5; ++k) {
        memset(&info, 0, sizeof(info));
        err = OTInetStringToAddress(services, (char *)hosts[k], &info);
        printf("'%s': %d", hosts[k], (int)err);
        if (!err) printf(" name '%s' %08x %08x", info.name, (unsigned)info.addrs[0], (unsigned)info.addrs[1]);
        printf("\n");
    }
    InetSysInfo sys;
    memset(&sys, 0, sizeof(sys));
    printf("sys info %d\n", (int)OTInetSysInfo(services, "localhost", &sys));
    UInt16 count = 3;
    InetMailExchange mx[3];
    printf("mail exchange %d\n", (int)OTInetMailExchange(services, "localhost", &count, mx));
    printf("close %d\n", (int)OTCloseProvider(services));

    InetInterfaceInfo i;
    memset(&i, 0xee, sizeof(i));
    err = OTInetGetInterfaceInfo(&i, kDefaultInetInterface);
    printf("interface %d: address %d mask %d broadcast %d gateway %d dns %d version %d hardware %d %d mtu %d domain %d secondary %d\n", (int)err,
           i.fAddress != 0 && i.fAddress != 0xeeeeeeee, (i.fNetmask >> 24) == 0xff, (i.fAddress | ~i.fNetmask) == i.fBroadcastAddr,
           (i.fDefaultGatewayAddr & i.fNetmask) == (i.fAddress & i.fNetmask), i.fDNSAddr != 0xeeeeeeee, i.fVersion, i.fHWAddrLen, i.fHWAddr != NULL,
           (int)i.fIfMTU, (int)strlen(i.fDomainName) < 256, (int)i.fIPSecondaryCount);
    printf("interface 50: %d\n", (int)OTInetGetInterfaceInfo(&i, 50));
    InetHost secondary[4];
    UInt32 n = 4;
    printf("secondary %d\n", (int)OTInetGetSecondaryAddresses(secondary, &n, kDefaultInetInterface));
}

static void others(void)
{
    OSStatus err = 1;
    MapperRef mapper = OTOpenMapper(config("nbp"), 0, &err);
    printf("nbp mapper %d %d\n", (int)err, mapper != NULL);
    mapper = OTOpenMapper(config("tcp"), 0, &err);
    printf("tcp mapper %d %d\n", (int)err, mapper != NULL);
    ATSvcRef talk = OTOpenAppleTalkServices(kDefaultAppleTalkServicesPath, 0, &err);
    printf("appletalk %d %d\n", (int)err, talk != NULL);
    OTPortRecord port;
    int ports = 0;
    memset(&port, 0, sizeof(port));
    while (ports < 100 && OTGetIndexedPort(&port, ports)) ++ports;
    printf("ports %d\n", ports > 0);
    printf("find port %d %d\n", OTFindPort(&port, "enet0"), OTFindPortByRef(&port, OTCreatePortRef(1, 10, 0, 0)));
    printf("find no port %d\n", OTFindPort(&port, "nothing"));
    printf("register %d", (int)OTRegisterAsClient((UInt8 *)"\004Test", NULL));
    printf(" %d\n", (int)OTUnregisterAsClient());
    OTClientContextPtr context = (OTClientContextPtr)1;
    printf("another init %d", (int)InitOpenTransportInContext(kInitOTForExtensionMask, &context));
    printf(" context %d\n", context != NULL && context != (OTClientContextPtr)1);
    CloseOpenTransportInContext(context);
}

int main(void)
{
    OSStatus err = 1;
    EndpointRef e = OTOpenEndpoint(config(kTCPName), 0, NULL, &err);
    printf("before init: %d %d\n", (int)err, e != NULL);
    printf("init %d %d\n", (int)InitOpenTransport(), (int)InitOpenTransport());
    datagrams();
    options();
    configurations();
    allocations();
    names();
    others();
    CloseOpenTransport();
    return 0;
}
