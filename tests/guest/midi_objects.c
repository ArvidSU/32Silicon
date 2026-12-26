// sdk: 10.6
// Properties of virtual MIDI endpoints that this program makes, finding them, the ports between them, wrong objects, and
// the default values of a thru connection. No device, setup or connection of the machine is changed.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreMIDI/CoreMIDI.h>
#include <stdio.h>
#include <string.h>

static void reader(const MIDIPacketList *l, void *user, void *connection) { }
static const char *text(CFStringRef s)
{
    static char out[3][100];
    static int turn;
    char *t = out[turn++ % 3];
    strcpy(t, "NULL");
    if (s) CFStringGetCString(s, t, 100, kCFStringEncodingUTF8);
    return t;
}
static int yes(CFTypeRef a, CFTypeRef b) { return a && b && CFEqual(a, b); }

int main(void)
{
    MIDIClientRef client = 0;
    MIDIEndpointRef source = 0, destination = 0;
    MIDIPortRef in = 0, out = 0;
    printf("client %d", (int)MIDIClientCreate(CFSTR("32Silicon test"), NULL, NULL, &client));
    printf(" source %d", (int)MIDISourceCreate(client, CFSTR("Test source"), &source));
    printf(" destination %d", (int)MIDIDestinationCreate(client, CFSTR("Test destination"), reader, NULL, &destination));
    printf(" ports %d %d\n", (int)MIDIInputPortCreate(client, CFSTR("in"), reader, NULL, &in), (int)MIDIOutputPortCreate(client, CFSTR("out"), &out));

    ItemCount sources = MIDIGetNumberOfSources(), destinations = MIDIGetNumberOfDestinations();
    int found = 0, found_destination = 0;
    for (ItemCount k = 0; k < sources; ++k) found += MIDIGetSource(k) == source;
    for (ItemCount k = 0; k < destinations; ++k) found_destination += MIDIGetDestination(k) == destination;
    printf("listed %d %d past the end %d %d devices past the end %d %d\n", found, found_destination, (int)MIDIGetSource(sources + 5), (int)MIDIGetDestination(destinations + 5), (int)MIDIGetDevice(MIDIGetNumberOfDevices() + 5), (int)MIDIGetExternalDevice(MIDIGetNumberOfExternalDevices() + 5));

    CFStringRef s = NULL;
    OSStatus err = MIDIObjectGetStringProperty(source, kMIDIPropertyName, &s);
    printf("name %d %s", (int)err, text(s));
    s = NULL;
    err = MIDIObjectGetStringProperty(source, kMIDIPropertyDisplayName, &s);
    printf(" display %d %s", (int)err, text(s));
    s = NULL;
    err = MIDIObjectGetStringProperty(source, kMIDIPropertyModel, &s);
    printf(" model %d %s", (int)err, text(s));
    SInt32 id = 0, value = -77;
    err = MIDIObjectGetIntegerProperty(source, kMIDIPropertyUniqueID, &id);
    printf(" id %d %d\n", (int)err, id != 0);
    MIDIObjectRef object = 0;
    MIDIObjectType type = -9;
    err = MIDIObjectFindByUniqueID(id, &object, &type);
    printf("find source %d %d type %d", (int)err, object == source, (int)type);
    MIDIObjectGetIntegerProperty(destination, kMIDIPropertyUniqueID, &id);
    err = MIDIObjectFindByUniqueID(id, &object, &type);
    printf(" destination %d %d type %d", (int)err, object == destination, (int)type);
    object = (MIDIObjectRef)5, type = 5;
    err = MIDIObjectFindByUniqueID(id ^ 0x5a5a5a5a, &object, &type);
    printf(" nothing %d %d %d\n", (int)err, (int)object, (int)type);

    printf("set integer %d", (int)MIDIObjectSetIntegerProperty(source, CFSTR("test integer"), -42));
    err = MIDIObjectGetIntegerProperty(source, CFSTR("test integer"), &value);
    printf(" %d %d", (int)err, (int)value);
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)"bytes", 5), data_back = NULL;
    printf(" data %d", (int)MIDIObjectSetDataProperty(source, CFSTR("test data"), data));
    err = MIDIObjectGetDataProperty(source, CFSTR("test data"), &data_back);
    printf(" %d %d", (int)err, yes(data, data_back));
    const void *key = CFSTR("k"), *v = CFSTR("v");
    CFDictionaryRef d = CFDictionaryCreate(NULL, &key, &v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks), d_back = NULL;
    printf(" dictionary %d", (int)MIDIObjectSetDictionaryProperty(source, CFSTR("test dictionary"), d));
    err = MIDIObjectGetDictionaryProperty(source, CFSTR("test dictionary"), &d_back);
    printf(" %d %d", (int)err, yes(d, d_back));
    printf(" string %d", (int)MIDIObjectSetStringProperty(source, CFSTR("test string"), CFSTR("words")));
    s = NULL;
    err = MIDIObjectGetStringProperty(source, CFSTR("test string"), &s);
    printf(" %d %s\n", (int)err, text(s));
    s = NULL, value = -77, data_back = NULL;
    err = MIDIObjectGetStringProperty(source, CFSTR("test integer"), &s);
    printf("wrong kinds %d", (int)err);
    err = MIDIObjectGetIntegerProperty(source, CFSTR("test string"), &value);
    printf(" %d", (int)err);
    err = MIDIObjectGetDataProperty(source, CFSTR("test string"), &data_back);
    printf(" %d", (int)err);
    printf(" unknown %d", (int)MIDIObjectGetIntegerProperty(source, CFSTR("test nothing"), &value));
    printf(" remove %d", (int)MIDIObjectRemoveProperty(source, CFSTR("test integer")));
    printf(" gone %d again %d\n", (int)MIDIObjectGetIntegerProperty(source, CFSTR("test integer"), &value), (int)MIDIObjectRemoveProperty(source, CFSTR("test integer")));
    CFPropertyListRef all = NULL;
    err = MIDIObjectGetProperties(source, &all, true);
    printf("all %d", (int)err);
    if (all) printf(" dictionary %d name %s string %s integer %d", CFGetTypeID(all) == CFDictionaryGetTypeID(), text(CFDictionaryGetValue(all, kMIDIPropertyName)), text(CFDictionaryGetValue(all, CFSTR("test string"))), CFDictionaryGetValue(all, CFSTR("test integer")) != NULL);
    printf("\n");

    MIDIEntityRef entity = (MIDIEntityRef)5;
    err = MIDIEndpointGetEntity(source, &entity);
    printf("entity %d %d", (int)err, (int)entity);
    MIDIDeviceRef device = (MIDIDeviceRef)5;
    err = MIDIEntityGetDevice(0, &device);
    printf(" device of none %d %d", (int)err, (int)device);
    printf(" sources of none %d %d %d %d", (int)MIDIEntityGetNumberOfSources(0), (int)MIDIEntityGetSource(0, 0), (int)MIDIEntityGetNumberOfDestinations(0), (int)MIDIEntityGetDestination(0, 0));
    printf(" entities of none %d %d\n", (int)MIDIDeviceGetNumberOfEntities(0), (int)MIDIDeviceGetEntity(0, 0));
    printf("connect %d disconnect %d again %d", (int)MIDIPortConnectSource(in, source, NULL), (int)MIDIPortDisconnectSource(in, source), (int)MIDIPortDisconnectSource(in, source));
    printf(" flush %d all %d", (int)MIDIFlushOutput(destination), (int)MIDIFlushOutput(0));
    printf(" name of nothing %d", (int)MIDIObjectGetStringProperty(0, kMIDIPropertyName, &s));
    printf(" to a source %d\n", (int)MIDIPortConnectSource(in, 0, NULL));

    MIDIThruConnectionParams p;
    memset(&p, 0x55, sizeof(p));
    MIDIThruConnectionParamsInitialize(&p);
    printf("thru version %d sources %d destinations %d map", (int)p.version, (int)p.numSources, (int)p.numDestinations);
    for (int k = 0; k < 16; ++k) printf(" %d", p.channelMap[k]);
    printf("\nvelocity %d-%d notes %d-%d transforms %d %d %d %d %d %d filters %d %d %d %d %d tables %d %d size %d\n", p.lowVelocity, p.highVelocity, p.lowNote, p.highNote, p.noteNumber.transform, p.velocity.transform, p.keyPressure.transform, p.channelPressure.transform, p.programChange.transform, p.pitchBend.transform, p.filterOutSysEx,
           p.filterOutMTC, p.filterOutBeatClock, p.filterOutTuneRequest, p.filterOutAllControls, p.numControlTransforms, p.numMaps, (int)sizeof(p));
    printf("dispose ports %d %d endpoints %d %d", (int)MIDIPortDispose(in), (int)MIDIPortDispose(out), (int)MIDIEndpointDispose(source), (int)MIDIEndpointDispose(destination));
    printf(" again %d client %d\n", (int)MIDIEndpointDispose(source), (int)MIDIClientDispose(client));
    return 0;
}
