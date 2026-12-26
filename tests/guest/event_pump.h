#pragma once

/* RunCurrentEventLoop fires timers but leaves the events it collects in the queue; these take them
   from there and send them to their targets, as an application's own event loop does. */
static inline void pump_events(EventTimeout seconds)
{
    EventTime end = GetCurrentEventTime() + seconds;
    EventRef event = NULL;
    while (ReceiveNextEvent(0, NULL, end > GetCurrentEventTime() ? end - GetCurrentEventTime() : 0, true, &event) == noErr) {
        SendEventToEventTarget(event, GetEventDispatcherTarget());
        ReleaseEvent(event);
    }
}
