// sdk: 10.6
// How the nodes of an audio graph are said to interact, components counted and named, and an audio unit's listeners and scheduled parameters. Nothing is started.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <stdio.h>
#include <string.h>

static OSStatus silence(void *user, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *at, UInt32 bus, UInt32 frames, AudioBufferList *data)
{
    for (UInt32 k = 0; k < data->mNumberBuffers; ++k) memset(data->mBuffers[k].mData, 0, data->mBuffers[k].mDataByteSize);
    return noErr;
}
static int changes;
static void changed(void *user, AudioUnit unit, AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element)
{
    ++changes;
    printf(" [changed %d scope %d element %d user %d]", (int)id, (int)scope, (int)element, (int)(long)user);
}
static AUNode nodes[3];
static int which(AUNode n)
{
    for (int k = 0; k < 3; ++k) if (nodes[k] == n) return k;
    return -1;
}
static void show(const AUNodeInteraction *i)
{
    if (i->nodeInteractionType == kAUNodeInteraction_Connection) printf(" %d.%d->%d.%d", which(i->nodeInteraction.connection.sourceNode), (int)i->nodeInteraction.connection.sourceOutputNumber, which(i->nodeInteraction.connection.destNode), (int)i->nodeInteraction.connection.destInputNumber);
    else printf(" callback(%d.%d proc %d user %d)", which(i->nodeInteraction.inputCallback.destNode), (int)i->nodeInteraction.inputCallback.destInputNumber, i->nodeInteraction.inputCallback.cback.inputProc == silence, (int)(long)i->nodeInteraction.inputCallback.cback.inputProcRefCon);
}
static void interactions(AUGraph g, const char *label)
{
    UInt32 n = 99;
    OSStatus err = AUGraphGetNumberOfInteractions(g, &n);
    printf("%s: %d all %d", label, (int)err, (int)n);
    for (UInt32 k = 0; k < n && k < 8; ++k) {
        AUNodeInteraction i;
        memset(&i, 0, sizeof(i));
        err = AUGraphGetInteractionInfo(g, k, &i);
        if (err) printf(" %d", (int)err);
        else show(&i);
    }
    for (int k = 0; k < 3; ++k) {
        err = AUGraphCountNodeInteractions(g, nodes[k], &n);
        printf("; node %d: %d %d", k, (int)err, (int)n);
        AUNodeInteraction list[8];
        memset(list, 0, sizeof(list));
        n = 8;
        err = AUGraphGetNodeInteractions(g, nodes[k], &n, list);
        printf(" list %d %d", (int)err, (int)n);
        for (UInt32 i = 0; !err && i < n && i < 8; ++i) show(&list[i]);
    }
    printf("\n");
}

int main(void)
{
    AUGraph g = NULL;
    NewAUGraph(&g);
    AudioComponentDescription mixer = {kAudioUnitType_Mixer, kAudioUnitSubType_StereoMixer, kAudioUnitManufacturer_Apple, 0, 0}, effect = {kAudioUnitType_Effect, kAudioUnitSubType_LowPassFilter, kAudioUnitManufacturer_Apple, 0, 0},
                              out = {kAudioUnitType_Output, kAudioUnitSubType_GenericOutput, kAudioUnitManufacturer_Apple, 0, 0};
    AUGraphAddNode(g, (const void *)&mixer, &nodes[0]);
    AUGraphAddNode(g, (const void *)&effect, &nodes[1]);
    AUGraphAddNode(g, (const void *)&out, &nodes[2]);
    interactions(g, "empty");
    printf("connect %d %d", (int)AUGraphConnectNodeInput(g, nodes[0], 0, nodes[1], 0), (int)AUGraphConnectNodeInput(g, nodes[1], 0, nodes[2], 0));
    AURenderCallbackStruct cb = {silence, (void *)7};
    printf(" callback %d %d\n", (int)AUGraphSetNodeInputCallback(g, nodes[0], 0, &cb), (int)AUGraphSetNodeInputCallback(g, nodes[0], 3, &cb));
    interactions(g, "joined");
    AUNodeInteraction past;
    UInt32 n = 0, small = 1;
    printf("past the end %d", (int)AUGraphGetInteractionInfo(g, 40, &past));
    printf(" unknown node %d", (int)AUGraphCountNodeInteractions(g, 12345, &n));
    OSStatus err = AUGraphGetNodeInteractions(g, nodes[0], &small, &past);
    printf(" too little room %d %d\n", (int)err, (int)small);
    printf("disconnect %d\n", (int)AUGraphDisconnectNodeInput(g, nodes[1], 0));
    interactions(g, "apart");
    printf("remove %d\n", (int)AUGraphRemoveNode(g, nodes[0]));
    interactions(g, "removed");

    printf("open %d", (int)AUGraphOpen(g));
    AudioUnit unit = NULL;
    ComponentDescription found;
    memset(&found, 0, sizeof(found));
    err = AUGraphNodeInfo(g, nodes[1], (void *)&found, &unit);
    printf(" info %d %d unit %d\n", (int)err, found.componentSubType == kAudioUnitSubType_LowPassFilter, unit != NULL);
    AudioComponent c = AudioComponentInstanceGetComponent(unit);
    CFStringRef name = NULL;
    char text[100] = "";
    err = AudioComponentCopyName(c, &name);
    if (name) CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    printf("component %d name %d %s", c != NULL, (int)err, text);
    AudioComponentDescription d;
    memset(&d, 0, sizeof(d));
    err = AudioComponentGetDescription(c, &d);
    printf(" description %d %d", (int)err, !memcmp(&d, &effect, 12));
    UInt32 version = 0;
    err = AudioComponentGetVersion(c, &version);
    printf(" version %d %d", (int)err, version > 0);
    AudioComponentDescription any = {0, 0, 0, 0, 0}, none = {'none', 'none', 'none', 0, 0};
    printf(" same as the first found %d count %d all %d none %d null %d\n", AudioComponentFindNext(NULL, &effect) == c, (int)AudioComponentCount(&effect), AudioComponentCount(&any) > 20, (int)AudioComponentCount(&none), AudioComponentInstanceGetComponent(NULL) == NULL);

    printf("listener %d %d", (int)AudioUnitAddPropertyListener(unit, kAudioUnitProperty_MaximumFramesPerSlice, changed, (void *)5), (int)AudioUnitAddPropertyListener(unit, kAudioUnitProperty_MaximumFramesPerSlice, changed, (void *)6));
    UInt32 frames = 256;
    AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &frames, 4);
    err = AudioUnitRemovePropertyListenerWithUserData(unit, kAudioUnitProperty_MaximumFramesPerSlice, changed, (void *)5);
    printf(" one removed %d", (int)err);
    frames = 128;
    AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &frames, 4);
    err = AudioUnitRemovePropertyListener(unit, kAudioUnitProperty_MaximumFramesPerSlice, changed);
    printf(" all removed %d", (int)err);
    frames = 64;
    AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &frames, 4);
    printf(" changes %d\n", changes);
    AudioUnitInitialize(unit);
    AudioUnitParameterEvent now;
    memset(&now, 0, sizeof(now));
    now.scope = kAudioUnitScope_Global, now.parameter = kLowPassParam_CutoffFrequency, now.eventType = kParameterEvent_Immediate;
    now.eventValues.immediate.value = 1234;
    err = AudioUnitScheduleParameters(unit, &now, 1);
    Float32 value = 0;
    AudioUnitGetParameter(unit, kLowPassParam_CutoffFrequency, kAudioUnitScope_Global, 0, &value);
    printf("scheduled %d value %.0f\n", (int)err, value);
    printf("dispose %d\n", (int)DisposeAUGraph(g));
    return 0;
}
