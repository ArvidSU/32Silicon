// sdk: 10.6
// AudioUnitUtilities.h: parameter and event listeners on a run loop and on dispatch queues,
// AUParameterSet and the notify calls with their sending-object rules, and the parameter value
// utilities, on a multichannel mixer's input volume. Expected values come from the same program
// built natively for the host.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioToolbox/AudioUnitUtilities.h>
#include <AudioUnit/AudioUnit.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <string.h>

static AudioUnit mixer;
static unsigned heard, wrong;
static Float32 last_value;
static void *last_object;

static void parameter_listener(void *user, void *object, const AudioUnitParameter *p, Float32 value)
{
    if (user != (void *)0x1111 || p->mAudioUnit != mixer || p->mParameterID != kMultiChannelMixerParam_Volume ||
        p->mScope != kAudioUnitScope_Input || p->mElement != 0)
        ++wrong;
    ++heard;
    last_value = value;
    last_object = object;
}

static unsigned events, event_wrong, property_events, value_events;
static Float32 event_value;

static void event_listener(void *user, void *object, const AudioUnitEvent *e, UInt64 time, Float32 value)
{
    ++events;
    if (user != (void *)0x4444 || object != (void *)0x3333) ++event_wrong;
    if (e->mEventType == kAudioUnitEvent_PropertyChange) {
        if (e->mArgument.mProperty.mAudioUnit != mixer || e->mArgument.mProperty.mPropertyID != kAudioUnitProperty_StreamFormat ||
            e->mArgument.mProperty.mScope != kAudioUnitScope_Input || e->mArgument.mProperty.mElement != 1)
            ++event_wrong;
        ++property_events;
    } else if (e->mEventType == kAudioUnitEvent_ParameterValueChange) {
        if (e->mArgument.mParameter.mAudioUnit != mixer || e->mArgument.mParameter.mParameterID != kMultiChannelMixerParam_Volume)
            ++event_wrong;
        if (time == 0) ++event_wrong;
        ++value_events;
        event_value = value;
    }
}

static OSStatus touch_format(Float64 rate)
{
    AudioStreamBasicDescription f = {rate, kAudioFormatLinearPCM,
                                     kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved,
                                     4, 1, 4, 2, 32, 0};
    return AudioUnitSetProperty(mixer, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 1, &f, sizeof(f));
}

static void spin(void)
{
    for (int k = 0; k < 4; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
}

int main(void)
{
    AudioComponentDescription d = {kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer, kAudioUnitManufacturer_Apple,
                                   0, 0};
    AudioComponentInstanceNew(AudioComponentFindNext(NULL, &d), &mixer);
    printf("mixer: %s\n", mixer ? "yes" : "no");
    if (!mixer) return 0;
    AudioUnitInitialize(mixer);
    AUParameterListenerRef listener = NULL;
    OSStatus s = AUListenerCreate(parameter_listener, (void *)0x1111, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode, 0,
                                  &listener);
    printf("listener create: %d %s\n", (int)s, listener ? "non-null" : "null");
    AudioUnitParameter volume = {mixer, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0};
    printf("add parameter: %d\n", (int)AUListenerAddParameter(listener, (void *)0x2222, &volume));
    printf("set: %d\n", (int)AUParameterSet(NULL, NULL, &volume, 0.25f, 0));
    spin();
    printf("heard %u wrong %u value %.3f object matches %s\n", heard, wrong, last_value,
           last_object == (void *)0x2222 ? "yes" : "no");
    Float32 now = -1;
    AudioUnitGetParameter(mixer, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0, &now);
    printf("unit value: %.3f\n", now);
    heard = 0;
    printf("set from the listener's own object: %d\n", (int)AUParameterSet(NULL, (void *)0x2222, &volume, 0.5f, 0));
    spin();
    printf("heard %u\n", heard);
    heard = 0;
    printf("set from the listener itself: %d\n", (int)AUParameterSet(listener, (void *)0x9999, &volume, 0.75f, 0));
    spin();
    printf("heard %u\n", heard);
    heard = 0;
    printf("notify: %d\n", (int)AUParameterListenerNotify(NULL, NULL, &volume));
    spin();
    printf("heard %u value %.3f\n", heard, last_value);
    printf("remove parameter: %d\n", (int)AUListenerRemoveParameter(listener, (void *)0x2222, &volume));
    heard = 0;
    AUParameterSet(NULL, NULL, &volume, 0.125f, 0);
    spin();
    printf("heard after remove %u\n", heard);

    printf("to linear 0.5: %.4f\n", AUParameterValueToLinear(0.5f, &volume));
    printf("from linear 0.5: %.4f\n", AUParameterValueFromLinear(0.5f, &volume));
    char text[64];
    memset(text, 'x', sizeof(text));
    text[63] = 0;
    char *r = AUParameterFormatValue(0.123456, &volume, text, 3);
    printf("format: %s returns the buffer %s\n", text, r == text ? "yes" : "no");

    AUEventListenerRef ev = NULL;
    s = AUEventListenerCreate(event_listener, (void *)0x4444, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode, 0, 0, &ev);
    printf("event listener create: %d\n", (int)s);
    AudioUnitEvent property;
    memset(&property, 0, sizeof(property));
    property.mEventType = kAudioUnitEvent_PropertyChange;
    property.mArgument.mProperty.mAudioUnit = mixer;
    property.mArgument.mProperty.mPropertyID = kAudioUnitProperty_StreamFormat;
    property.mArgument.mProperty.mScope = kAudioUnitScope_Input;
    property.mArgument.mProperty.mElement = 1;
    printf("add property event: %d\n", (int)AUEventListenerAddEventType(ev, (void *)0x3333, &property));
    AudioUnitEvent change;
    memset(&change, 0, sizeof(change));
    change.mEventType = kAudioUnitEvent_ParameterValueChange;
    change.mArgument.mParameter = volume;
    printf("add value event: %d\n", (int)AUEventListenerAddEventType(ev, (void *)0x3333, &change));
    printf("event notify of a property: %d\n", (int)AUEventListenerNotify(NULL, NULL, &property));
    printf("change the stream format: %d\n", (int)touch_format(22050));
    AUParameterSet(NULL, NULL, &volume, 0.625f, 0);
    spin();
    printf("events %u property %u value %u wrong %u value %.3f\n", events, property_events, value_events, event_wrong,
           event_value);
    printf("remove property event: %d\n", (int)AUEventListenerRemoveEventType(ev, (void *)0x3333, &property));
    events = 0;
    touch_format(32000);
    spin();
    printf("events after remove %u\n", events);

    dispatch_queue_t queue = dispatch_queue_create("listeners", NULL);
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    __block unsigned block_heard = 0;
    __block Float32 block_value = 0;
    AUParameterListenerRef dl = NULL;
    s = AUListenerCreateWithDispatchQueue(&dl, 0, queue, ^(void *object, const AudioUnitParameter *p, Float32 value) {
        if (object == (void *)0x5555 && p->mAudioUnit == mixer) {
            ++block_heard;
            block_value = value;
        }
        dispatch_semaphore_signal(done);
    });
    printf("dispatch listener create: %d\n", (int)s);
    AUListenerAddParameter(dl, (void *)0x5555, &volume);
    AUParameterSet(NULL, NULL, &volume, 0.375f, 0);
    long timed_out = dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 2000000000LL));
    printf("dispatch heard %u value %.3f timed out %s\n", block_heard, block_value, timed_out ? "yes" : "no");
    __block unsigned block_events = 0;
    AUEventListenerRef de = NULL;
    s = AUEventListenerCreateWithDispatchQueue(&de, 0, 0, queue,
                                               ^(void *object, const AudioUnitEvent *e, UInt64 t, Float32 value) {
        if (e->mEventType == kAudioUnitEvent_PropertyChange && e->mArgument.mProperty.mAudioUnit == mixer)
            ++block_events;
        dispatch_semaphore_signal(done);
    });
    printf("dispatch event listener create: %d\n", (int)s);
    AUEventListenerAddEventType(de, NULL, &property);
    touch_format(48000);
    timed_out = dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 2000000000LL));
    printf("dispatch events %u timed out %s\n", block_events, timed_out ? "yes" : "no");
    printf("dispose: %d %d %d %d\n", (int)AUListenerDispose(listener), (int)AUListenerDispose(ev),
           (int)AUListenerDispose(dl), (int)AUListenerDispose(de));
    AudioComponentInstanceDispose(mixer);
    return 0;
}
