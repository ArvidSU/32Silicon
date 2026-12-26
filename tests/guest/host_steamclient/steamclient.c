#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define CONTROLLER 0x0123456789abcdefull

typedef struct {
    bool state, active;
} digital_t;

typedef struct {
    int mode;
    float x, y;
    bool active;
} analog_t;

typedef struct {
    float values[10];
} motion_t;

static int connected(void *self, uint64_t *out)
{
    out[0] = CONTROLLER;
    return 1;
}

static digital_t digital(void *self, uint64_t controller, uint64_t action)
{
    return (digital_t){controller == CONTROLLER && action == 7, controller == CONTROLLER && action == 8};
}

static analog_t analog(void *self, uint64_t controller, uint64_t action)
{
    return (analog_t){(int)action, 0.5f, -0.25f, controller == CONTROLLER};
}

static motion_t motion(void *self, uint64_t controller)
{
    motion_t m;
    for (int k = 0; k < 10; ++k) m.values[k] = controller == CONTROLLER ? (float)(k + 1) : -1.0f;
    return m;
}

static void *methods[48] = {[6] = connected, [17] = digital, [21] = analog, [29] = motion};
static struct {
    void **vtable;
} input = {methods};

void *CreateInterface(const char *version, int *status)
{
    int found = version && !strcmp(version, "SteamInput006");
    if (status) *status = !found;
    return found ? &input : NULL;
}
