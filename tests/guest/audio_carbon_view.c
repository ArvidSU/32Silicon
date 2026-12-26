// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioUnit/AudioUnit.h>
#include <AudioUnit/AudioUnitCarbonView.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>

static AudioUnit unit = (AudioUnit)0x1111;
static WindowRef window = (WindowRef)0x2222;
static ControlRef parent = (ControlRef)0x3333, made = (ControlRef)0x4444;
static AudioUnitCarbonViewEventListener listener;
static void *listener_data;

static void listen(void *data, AudioUnitCarbonView view, const AudioUnitParameter *parameter, AudioUnitCarbonViewEventID event,
                   const void *event_data)
{
    printf("  listener: data %lx, view %d, parameter %lu, event %d\n", (unsigned long)data, view != NULL,
           (unsigned long)parameter->mParameterID, (int)event);
}

static ComponentResult view_component(ComponentParameters *params, Handle storage)
{
    long *p = params->params;
    switch (params->what) {
    case kComponentOpenSelect:
        return noErr;
    case kComponentCloseSelect:
        printf("  closed\n");
        return noErr;
    case kComponentCanDoSelect:
        return (short)p[1] == kAudioUnitCarbonViewCreateSelect || (short)p[1] == kAudioUnitCarbonViewSetEventListenerSelect;
    case kAudioUnitCarbonViewCreateSelect: {
        const Float32Point *location = (const Float32Point *)p[2], *size = (const Float32Point *)p[1];
        printf("  create: %d bytes, unit %d, window %d, parent %d, at %g %g, size %g %g\n", params->paramSize,
               p[5] == (long)unit, p[4] == (long)window, p[3] == (long)parent, location->x, location->y, size->x, size->y);
        *(ControlRef *)p[0] = made;
        return noErr;
    }
    case kAudioUnitCarbonViewSetEventListenerSelect: {
        listener = (AudioUnitCarbonViewEventListener)p[1];
        listener_data = (void *)p[0];
        printf("  set listener: %d bytes\n", params->paramSize);
        AudioUnitParameter parameter = {unit, 42, 0, 0};
        listener(listener_data, (AudioUnitCarbonView)p[2], &parameter, kAudioUnitCarbonViewEvent_MouseDownInControl, NULL);
        return noErr;
    }
    }
    return badComponentSelector;
}

int main(void)
{
    ComponentDescription desc = {kAudioUnitCarbonViewComponentType, 'tstv', 'S32t', 0, 0};
    Component component = RegisterComponent(&desc, NewComponentRoutineUPP(view_component), 0, NULL, NULL, NULL);
    printf("registered %d\n", component != NULL);
    ComponentDescription looking = {kAudioUnitCarbonViewComponentType, 'tstv', 0, 0, 0};
    printf("found it %d\n", FindNextComponent(NULL, &looking) == component);
    AudioUnitCarbonView view = NULL;
    printf("open %d\n", (int)OpenAComponent(component, &view));
    Float32Point location = {10, 20.5f}, size = {300, 150};
    ControlRef control = NULL;
    printf("create %d\n", (int)AudioUnitCarbonViewCreate(view, unit, window, parent, &location, &size, &control));
    printf("control %d\n", control == made);
    printf("listener %d\n", (int)AudioUnitCarbonViewSetEventListener(view, listen, (void *)0x5678));
    printf("close %d\n", (int)CloseComponent(view));
    return 0;
}
