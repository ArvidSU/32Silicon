// sdk: 10.6
// CoreMIDI clients with notifications, virtual destinations and input ports with read procs,
// MIDIPacketListInit/Add, MIDISend, MIDISendSysex, endpoint refcons and driver calls. Only virtual
// endpoints this program creates are used. Expected values come from the same program built
// natively for the host, where CoreMIDI's server delivers to the virtual destination; muted runs
// deliver sends to the program's own destinations inside the runtime instead, and suppress
// MIDIReceived. The packet lists, the 10.6 packet layout (contiguous packets, as the 10.6
// MIDIPacketNext macro steps) and the results of the setup calls are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreMIDI/CoreMIDI.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void show(const char *what, const MIDIPacketList *l, const MIDIPacket *cur)
{
    printf("%s: %s, %u packets:", what, cur ? "ok" : "no room", (unsigned)l->numPackets);
    const MIDIPacket *p = &l->packet[0];
    for (UInt32 k = 0; k < l->numPackets; ++k) {
        printf(" [%llu: %u bytes, %02x]", (unsigned long long)p->timeStamp, p->length, p->length ? p->data[0] : 0);
        p = MIDIPacketNext(p);
    }
    printf("\n");
}

static const Byte on[3] = {0x90, 60, 100}, off[3] = {0x80, 60, 0}, sysex[5] = {0xf0, 1, 2, 3, 0xf7};
static const Byte part[3] = {0xf0, 1, 2}, rest[3] = {3, 4, 0xf7}, clock_byte[1] = {0xf8};

static void packet_lists(void)
{
    static Byte buffer[1024];
    MIDIPacketList *l = (MIDIPacketList *)buffer;
    MIDIPacket *cur = MIDIPacketListInit(l);
    printf("init: first packet at %ld\n", (long)((Byte *)cur - buffer));
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 100, 3, on);
    show("note on", l, cur);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 100, 3, off);
    show("same time", l, cur);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 200, 3, on);
    show("later", l, cur);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 200, 5, sysex);
    show("sysex", l, cur);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 200, 3, on);
    show("after a finished sysex", l, cur);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 200, 1, clock_byte);
    show("clock", l, cur);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 300, 3, part);
    show("sysex start", l, cur);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 300, 3, rest);
    show("sysex rest", l, cur);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 50, 0, on);
    show("no bytes", l, cur);
    MIDIPacket *one = MIDIPacketListInit(l);
    one = MIDIPacketListAdd(l, 4 + 10 + 3, one, 1, 3, on);
    show("exact room", l, one);
    show("same time without room", l, MIDIPacketListAdd(l, 4 + 10 + 5, one, 1, 3, off));
    show("same time with room", l, MIDIPacketListAdd(l, 4 + 10 + 6, one, 1, 3, off));
    static Byte big[300];
    big[0] = 0xf0;
    for (int i = 1; i < 299; ++i) big[i] = (Byte)(i & 0x7f);
    big[299] = 0xf7;
    cur = MIDIPacketListInit(l);
    show("300-byte sysex", l, MIDIPacketListAdd(l, sizeof(buffer), cur, 5, 300, big));
}

static void joined(void)
{
    static const struct {
        const char *label;
        Byte length[3], data[3][6];
    } cases[] = {
        {"clock, note", {1, 3}, {{0xf8}, {0x90, 1, 2}}},
        {"note, song position, note", {3, 3, 3}, {{0x90, 1, 2}, {0xf2, 5, 6}, {0x80, 1, 2}}},
        {"note, running status", {3, 2}, {{0x90, 1, 2}, {3, 4}}},
        {"two notes, note", {6, 3}, {{0x90, 1, 2, 0x80, 1, 2}, {0x90, 3, 4}}},
        {"program, pressure, bend", {2, 2, 3}, {{0xc0, 1}, {0xd0, 1}, {0xe0, 1, 2}}},
        {"sysex start, clock, rest", {3, 1, 2}, {{0xf0, 1, 2}, {0xf8}, {3, 0xf7}}},
        {"nothing, note", {0, 3}, {{0}, {0x90, 1, 2}}},
        {"note, nothing, note", {3, 0, 3}, {{0x90, 1, 2}, {0}, {0x90, 3, 4}}},
    };
    static Byte buffer[256];
    MIDIPacketList *l = (MIDIPacketList *)buffer;
    for (unsigned k = 0; k < sizeof(cases) / sizeof(cases[0]); ++k) {
        MIDIPacket *cur = MIDIPacketListInit(l);
        for (int n = 0; n < (cases[k].length[2] ? 3 : 2); ++n)
            cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 7, cases[k].length[n], cases[k].data[n]);
        show(cases[k].label, l, cur);
    }
}

static MIDIClientRef client;
static MIDIEndpointRef destination, source;
static MIDIPortRef in_port, out_port;
static volatile unsigned added, setup_changes, properties, property_named;
static volatile unsigned read_calls, read_packets, read_bytes, read_wrong, sysex_bytes, sysex_ends;
static unsigned char read_first[8];
static volatile unsigned port_reads, port_wrong;

static void notified(const MIDINotification *m, void *refcon)
{
    if (refcon != (void *)0xc11e) return;
    if (m->messageID == kMIDIMsgObjectAdded && m->messageSize >= sizeof(MIDIObjectAddRemoveNotification)) {
        const MIDIObjectAddRemoveNotification *n = (const void *)m;
        if (n->child == destination || n->child == source || n->childType == kMIDIObjectType_Destination ||
            n->childType == kMIDIObjectType_Source)
            ++added;
    } else if (m->messageID == kMIDIMsgSetupChanged) {
        ++setup_changes;
    } else if (m->messageID == kMIDIMsgPropertyChanged &&
               m->messageSize >= sizeof(MIDIObjectPropertyChangeNotification)) {
        const MIDIObjectPropertyChangeNotification *n = (const void *)m;
        ++properties;
        if (n->object == destination && n->propertyName &&
            CFStringCompare(n->propertyName, CFSTR("org.32silicon.test"), 0) == kCFCompareEqualTo)
            ++property_named;
    }
}

static void destination_read(const MIDIPacketList *l, void *refcon, void *connection)
{
    if (refcon != (void *)0xde57 || connection != NULL) ++read_wrong;
    ++read_calls;
    const MIDIPacket *p = &l->packet[0];
    for (UInt32 k = 0; k < l->numPackets; ++k) {
        if (read_packets == 0 && p->length >= 3) memcpy(read_first, p->data, 3);
        if (p->length && p->data[0] == 0xf0) sysex_bytes += p->length;
        else if (sysex_bytes && p->length) sysex_bytes += p->length;
        if (p->length && p->data[p->length - 1] == 0xf7) ++sysex_ends;
        ++read_packets;
        read_bytes += p->length;
        p = MIDIPacketNext(p);
    }
}

static void port_read(const MIDIPacketList *l, void *refcon, void *connection)
{
    if (refcon != (void *)0x9047 || connection != (void *)0x1234) ++port_wrong;
    ++port_reads;
}

static void wait_for(volatile unsigned *value, unsigned at_least)
{
    for (int k = 0; k < 100 && *value < at_least; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
}

static volatile unsigned sysex_done;
static MIDISysexSendRequest request;

static void sysex_finished(MIDISysexSendRequest *r)
{
    if (r == &request) ++sysex_done;
}

static void endpoints(void)
{
    OSStatus s = MIDIClientCreate(CFSTR("32Silicon test client"), notified, (void *)0xc11e, &client);
    printf("client: %d\n", (int)s);
    s = MIDIDestinationCreate(client, CFSTR("32Silicon test destination"), destination_read, (void *)0xde57,
                              &destination);
    printf("virtual destination: %d\n", (int)s);
    s = MIDISourceCreate(client, CFSTR("32Silicon test source"), &source);
    printf("virtual source: %d\n", (int)s);
    wait_for(&added, 2);
    wait_for(&setup_changes, 1);
    printf("notified of new endpoints: %s, setup changed: %s\n", added ? "yes" : "no", setup_changes ? "yes" : "no");
    s = MIDIObjectSetStringProperty(destination, CFSTR("org.32silicon.test"), CFSTR("value"));
    wait_for(&property_named, 1);
    printf("property set: %d, notified with its name: %s\n", (int)s, property_named ? "yes" : "no");
    printf("set refcons: %d\n", (int)MIDIEndpointSetRefCons(destination, (void *)0x1111, (void *)0x2222));
    void *one = NULL, *two = NULL;
    s = MIDIEndpointGetRefCons(destination, &one, &two);
    printf("get refcons: %d %s\n", (int)s, one == (void *)0x1111 && two == (void *)0x2222 ? "same" : "different");
    s = MIDIInputPortCreate(client, CFSTR("in"), port_read, (void *)0x9047, &in_port);
    printf("input port: %d\n", (int)s);
    printf("connect source: %d\n", (int)MIDIPortConnectSource(in_port, source, (void *)0x1234));
    printf("output port: %d\n", (int)MIDIOutputPortCreate(client, CFSTR("out"), &out_port));

    static Byte buffer[2048];
    MIDIPacketList *l = (MIDIPacketList *)buffer;
    MIDIPacket *cur = MIDIPacketListInit(l);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 0, 3, on);
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 0, 3, off);
    static Byte big[300];
    big[0] = 0xf0;
    for (int i = 1; i < 299; ++i) big[i] = (Byte)(i & 0x7f);
    big[299] = 0xf7;
    cur = MIDIPacketListAdd(l, sizeof(buffer), cur, 0, 300, big);
    printf("send: %d\n", (int)MIDISend(out_port, destination, l));
    wait_for(&sysex_ends, 1);
    printf("destination read: wrong %u bytes %u first %02x %02x %02x sysex complete %s\n", read_wrong, read_bytes,
           read_first[0], read_first[1], read_first[2], sysex_ends ? "yes" : "no");
    read_bytes = 0;
    sysex_bytes = 0;
    sysex_ends = 0;
    static Byte message[600];
    message[0] = 0xf0;
    for (int i = 1; i < 599; ++i) message[i] = (Byte)(i % 100);
    message[599] = 0xf7;
    request.destination = destination;
    request.data = message;
    request.bytesToSend = sizeof(message);
    request.complete = false;
    request.completionProc = sysex_finished;
    request.completionRefCon = (void *)0x5e5e;
    printf("send sysex: %d\n", (int)MIDISendSysex(&request));
    wait_for(&sysex_done, 1);
    wait_for(&sysex_ends, 1);
    printf("sysex completion: %s complete %d left %u, destination got %u bytes, ended %s\n", sysex_done ? "yes" : "no",
           request.complete, (unsigned)request.bytesToSend, read_bytes, sysex_ends ? "yes" : "no");

    MIDIDeviceRef device = 0;
    s = MIDIDeviceCreate(NULL, CFSTR("32Silicon test device"), CFSTR("32Silicon"), CFSTR("Test"), &device);
    printf("device create: %d %s\n", (int)s, device ? "non-zero" : "zero");
    if (!s) printf("device dispose: %d\n", (int)MIDIDeviceDispose(device));
}

#if defined(__i386__)
static void guest_only(void)
{
    static Byte buffer[64];
    MIDIPacketList *l = (MIDIPacketList *)buffer;
    MIDIPacket *one = MIDIPacketListInit(l);
    one = MIDIPacketListAdd(l, 4 + 10 + 3, one, 1, 3, on);
    MIDIPacket *two = MIDIPacketListAdd(l, 4 + 10 + 3 + 10 + 3, one, 2, 3, off);
    show("contiguous packet in exactly enough room", l, two);
    printf("second packet follows the first directly: %s\n", (Byte *)two == (Byte *)one + 13 ? "yes" : "no");
    show("one byte short", l, MIDIPacketListAdd(l, 4 + 13 + 12, two, 3, 3, on));

    static Byte send[64];
    MIDIPacketList *sl = (MIDIPacketList *)send;
    MIDIPacket *cur = MIDIPacketListInit(sl);
    MIDIPacketListAdd(sl, sizeof(send), cur, 0, 3, on);
    printf("received (muted): %d, input port reads %u\n", (int)MIDIReceived(source, sl), port_reads);
    usleep(100000);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf("input port reads after a muted MIDIReceived: %u\n", port_reads);

    printf("restart: %d\n", (int)MIDIRestart());
    printf("serial port owner: %d\n", (int)MIDISetSerialPortOwner(CFSTR("port"), CFSTR("driver")));
    printf("setup add device: %d\n", (int)MIDISetupAddDevice((MIDIDeviceRef)1));
    printf("setup add external device: %d\n", (int)MIDISetupAddExternalDevice((MIDIDeviceRef)1));
    printf("setup install: %d\n", (int)MIDISetupInstall((MIDISetupRef)1));
    printf("setup remove device: %d\n", (int)MIDISetupRemoveDevice((MIDIDeviceRef)1));
    printf("setup remove external device: %d\n", (int)MIDISetupRemoveExternalDevice((MIDIDeviceRef)1));
    MIDIDeviceRef device = 0;
    printf("device create with a driver: %d\n",
           (int)MIDIDeviceCreate((MIDIDriverRef)buffer, CFSTR("d"), CFSTR("m"), CFSTR("x"), &device));
    printf("driver monitoring: %d\n", (int)MIDIDriverEnableMonitoring((MIDIDriverRef)buffer, true));
    printf("driver device list: %u\n", (unsigned)MIDIGetDriverDeviceList((MIDIDriverRef)buffer));
}
#endif

// Programs that wake macOS's MIDI server at the same moment can be refused (-304, -2) for as long as they run, native ones too.
static void wait_for_server(char **argv)
{
    const char *text = getenv("MIDI_TRIES");
    int tries = text ? atoi(text) : 0;
    MIDIClientRef probe = 0;
    if (!MIDIClientCreate(CFSTR("32Silicon probe"), NULL, NULL, &probe)) {
        MIDIClientDispose(probe);
        return;
    }
    if (tries >= 8) return;
    char next[2] = {(char)('1' + tries), 0};
    setenv("MIDI_TRIES", next, 1);
    usleep(300000 + getpid() % 7 * 100000);
    execv(argv[0], argv);
}

int main(int argc, char **argv)
{
    wait_for_server(argv);
    packet_lists();
    joined();
    endpoints();
#if defined(__i386__)
    guest_only();
#endif
    printf("dispose: %d\n", (int)MIDIClientDispose(client));
    return 0;
}
