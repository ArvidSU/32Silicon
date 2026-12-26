// sdk: 10.6
// AUGraph state and errors: calls made too early, nodes and connections added, refused, removed and
// changed while the graph runs, and what AUGraphUpdate then reports. The answers are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile unsigned calls;

static OSStatus silence(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                        UInt32 frames, AudioBufferList *io)
{
    ++calls;
    for (UInt32 k = 0; k < io->mNumberBuffers; ++k) memset(io->mBuffers[k].mData, 0, io->mBuffers[k].mDataByteSize);
    return noErr;
}

static int rendering(void)
{
    unsigned before = calls;
    for (int k = 0; k < 100 && calls == before; ++k) usleep(10000);
    return calls != before;
}

static void state(AUGraph g, const char *when)
{
    Boolean open = 9, ready = 9, running = 9;
    UInt32 nodes = 99, interactions = 99;
    AUGraphIsOpen(g, &open);
    AUGraphIsInitialized(g, &ready);
    AUGraphIsRunning(g, &running);
    AUGraphGetNodeCount(g, &nodes);
    AUGraphGetNumberOfInteractions(g, &interactions);
    printf("%s: open %d initialized %d running %d nodes %u interactions %u\n", when, open, ready, running, (unsigned)nodes,
           (unsigned)interactions);
}

static int update(AUGraph g)
{
    Boolean updated = 9;
    int s = (int)AUGraphUpdate(g, &updated);
    return s ? s : updated;
}

static void empty(void)
{
    AUGraph g = NULL;
    printf("new: %d, into nothing %d\n", (int)NewAUGraph(&g), (int)NewAUGraph(NULL));
    printf("no graph: start %d dispose %d\n", (int)AUGraphStart(NULL), (int)DisposeAUGraph(NULL));
    printf("empty: initialize %d start %d stop %d uninitialize %d close %d update %d\n", (int)AUGraphInitialize(g),
           (int)AUGraphStart(g), (int)AUGraphStop(g), (int)AUGraphUninitialize(g), (int)AUGraphClose(g), update(g));
    state(g, "empty");
    printf("dispose: %d\n", (int)DisposeAUGraph(g));
}

int main(void)
{
    empty();
    AUGraph g = NULL;
    NewAUGraph(&g);
    AudioComponentDescription output = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, 'appl', 0, 0};
    AudioComponentDescription mix = {kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer, 'appl', 0, 0};
    AudioComponentDescription convert = {kAudioUnitType_FormatConverter, kAudioUnitSubType_AUConverter, 'appl', 0, 0};
    AUNode out = 0, mixer = 0, converter = 0, other = 0;
    AUGraphAddNode(g, &output, &out);
    AUGraphAddNode(g, &mix, &mixer);
    printf("add: %d, second output %d\n", (int)AUGraphAddNode(g, &convert, &converter),
           (int)AUGraphAddNode(g, &output, &other));
    printf("nodes are numbered from %d: %d\n", (int)out, mixer == out + 1 && converter == out + 2);
    printf("remove an unknown node: %d\n", (int)AUGraphRemoveNode(g, 77));
    printf("node at 0: %d", (int)AUGraphGetIndNode(g, 0, &other));
    printf(" the first %d, past the end %d\n", other == out, (int)AUGraphGetIndNode(g, 10, &other));

    AudioUnit unit = (AudioUnit)1;
    AudioComponentDescription got = {0};
    printf("node info before open: %d", (int)AUGraphNodeInfo(g, mixer, &got, &unit));
    printf(" unit %s mixer %d, unknown node %d\n", unit ? "set" : "null", got.componentSubType == mix.componentSubType,
           (int)AUGraphNodeInfo(g, 77, &got, &unit));
    printf("connect: %d %d\n", (int)AUGraphConnectNodeInput(g, converter, 0, mixer, 0),
           (int)AUGraphConnectNodeInput(g, mixer, 0, out, 0));
    printf("connect again %d, unknown node %d, to itself %d, to a taken input %d\n",
           (int)AUGraphConnectNodeInput(g, mixer, 0, out, 0), (int)AUGraphConnectNodeInput(g, 77, 0, out, 0),
           (int)AUGraphConnectNodeInput(g, converter, 0, converter, 0),
           (int)AUGraphConnectNodeInput(g, converter, 0, out, 0));
    state(g, "connected");
    printf("before open: start %d initialize %d\n", (int)AUGraphStart(g), (int)AUGraphInitialize(g));
    printf("open: %d again %d\n", (int)AUGraphOpen(g), (int)AUGraphOpen(g));
    printf("node info: %d", (int)AUGraphNodeInfo(g, mixer, NULL, &unit));
    printf(" unit %s\n", unit ? "set" : "null");
    AURenderCallbackStruct callback = {silence, NULL};
    printf("callback on a connected input %d, on a free one %d\n",
           (int)AUGraphSetNodeInputCallback(g, mixer, 0, &callback),
           (int)AUGraphSetNodeInputCallback(g, converter, 0, &callback));
    printf("start before initialize: %d\n", (int)AUGraphStart(g));
    printf("initialize: %d again %d\n", (int)AUGraphInitialize(g), (int)AUGraphInitialize(g));
    state(g, "initialized");
    printf("update with nothing to do: %d\n", update(g));
    printf("start: %d again %d\n", (int)AUGraphStart(g), (int)AUGraphStart(g));
    state(g, "started");
    printf("rendering: %d\n", rendering());
    Float32 load = -1, most = -1;
    printf("load: %d %d", (int)AUGraphGetCPULoad(g, &load), (int)AUGraphGetMaxCPULoad(g, &most));
    printf(" in range %d %d\n", load >= 0, most >= 0);

    printf("disconnect: %d\n", (int)AUGraphDisconnectNodeInput(g, mixer, 0));
    state(g, "not updated yet");
    printf("update while running: %d\n", (int)AUGraphUpdate(g, NULL));
    for (int k = 0; k < 100 && update(g) == 0; ++k) usleep(10000);
    state(g, "disconnected");
    usleep(50000);
    unsigned before = calls;
    usleep(100000);
    printf("still rendering: %d\n", calls != before);
    printf("disconnect again: %d, unknown node %d\n", (int)AUGraphDisconnectNodeInput(g, mixer, 0),
           (int)AUGraphDisconnectNodeInput(g, 77, 0));
    printf("clear: %d update %d\n", (int)AUGraphClearConnections(g), (int)AUGraphUpdate(g, NULL));
    printf("stop: %d again %d\n", (int)AUGraphStop(g), (int)AUGraphStop(g));
    state(g, "stopped");
    printf("remove: %d\n", (int)AUGraphRemoveNode(g, converter));
    state(g, "removed");
    printf("uninitialize: %d\n", (int)AUGraphUninitialize(g));
    state(g, "uninitialized");
    printf("close: %d again %d\n", (int)AUGraphClose(g), (int)AUGraphClose(g));
    state(g, "closed");
    printf("dispose: %d\n", (int)DisposeAUGraph(g));
    return 0;
}
