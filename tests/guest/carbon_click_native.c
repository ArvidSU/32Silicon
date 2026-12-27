// A control click made from the system's own mouse event keeps the button, click count, chord and
// modifiers (CarbonEvents.h, kEventClassControl / kEventControlClick, "Parameters").
#include <stdio.h>
#include <stdint.h>

typedef struct { float x, y; } Point32;
extern void *CGEventCreateMouseEvent(void *source, uint32_t type, Point32 at, uint32_t button);
extern void CGEventSetIntegerValueField(void *event, uint32_t field, int64_t value);
extern void CGEventSetFlags(void *event, uint64_t flags);
extern int32_t CreateEventWithCGEvent(void *allocator, void *cg, uint32_t attributes, void **out);
extern void *CopyEventAs(void *allocator, void *other, uint32_t cls, uint32_t kind);
extern int32_t GetEventParameter(void *event, uint32_t name, uint32_t type, uint32_t *actual, uint32_t size,
                                 uint32_t *actual_size, void *out);

static void show(const char *label, void *event)
{
    uint16_t button = 0;
    uint32_t clicks = 0, modifiers = 0;
    int b = (int)GetEventParameter(event, 'mbtn', 'mbtn', 0, 2, 0, &button);
    int c = (int)GetEventParameter(event, 'ccnt', 'magn', 0, 4, 0, &clicks);
    int m = (int)GetEventParameter(event, 'kmod', 'magn', 0, 4, 0, &modifiers);
    printf("%s: button %d %u, clicks %d %u, option %d %u\n", label, b, button, c, (unsigned)clicks, m,
           (unsigned)(modifiers >> 11 & 1));
}

int main(void)
{
    Point32 at = {40, 50};
    void *cg = CGEventCreateMouseEvent(0, 1, at, 0), *down = 0;
    CGEventSetIntegerValueField(cg, 1, 2);
    CGEventSetFlags(cg, 0x80000);
    printf("event %d\n", (int)CreateEventWithCGEvent(0, cg, 0, &down));
    show("mouse", down);
    show("control click", CopyEventAs(0, down, 'cntl', 13));
    void *hit = CopyEventAs(0, down, 'cntl', 1);
    uint16_t button = 0;
    printf("control hit: button %d\n", (int)GetEventParameter(hit, 'mbtn', 'mbtn', 0, 2, 0, &button));
    return 0;
}
