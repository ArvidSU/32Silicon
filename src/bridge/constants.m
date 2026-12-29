/* public constants this Mac lacks or keeps in another size, as Mac OS X 10.7.5 has them */
#import <Foundation/Foundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <DiskArbitration/DiskArbitration.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

#include "bridge.h"
#include "cf.h"
#include "objc.h"
#include "objc_internal.h"
#include "constants.h"
#include "../gmem.h"

static uint32_t host_object(const char *name)
{
    if (!strncmp(name, "kMIDI", 5)) MIDIGetNumberOfDevices();
    if (strstr(name, "MergePolicy")) [NSClassFromString(@"NSMergePolicy") performSelector:@selector(errorMergePolicy)];
    if (!strncmp(name, "kSC", 3)) SCNetworkInterfaceGetTypeID();
    if (!strncmp(name, "kDA", 3)) {
        DASessionRef session = DASessionCreate(NULL);
        if (session) CFRelease(session);
    }
    void *const *symbol = dlsym(RTLD_DEFAULT, name);
    return symbol ? objc_to_guest((id)*symbol) : 0;
}

static const struct recorded_constant *find_recorded(const char *symbol)
{
    size_t low = 0, high = sizeof(recorded_constants) / sizeof(recorded_constants[0]);
    if (symbol[0] != '_') return NULL;
    while (low < high) {
        size_t middle = (low + high) / 2;
        int order = strcmp(symbol + 1, recorded_constants[middle].name);
        if (!order) return &recorded_constants[middle];
        if (order < 0) high = middle;
        else low = middle + 1;
    }
    return NULL;
}

int s32_is_recorded_constant(const char *symbol)
{
    return find_recorded(symbol) != NULL;
}

uint32_t s32_recorded_constant(const char *symbol)
{
    const struct recorded_constant *r = find_recorded(symbol);
    if (!r) return 0;
    static uint32_t cells[sizeof(recorded_constants) / sizeof(recorded_constants[0])];
    uint32_t *cell = &cells[r - recorded_constants];
    if (*cell) return *cell;
    uint32_t made = bridge_data_alloc(r->kind == 'x' ? (uint32_t)strlen(r->value) / 2 : 8);
    switch (r->kind) {
    case 's': gw32(made, objc_to_guest([[NSString alloc] initWithUTF8String:r->value])); break;
    case 'h': gw32(made, host_object(r->name)); break;
    case 'i': gw32(made, (uint32_t)strtol(r->value, NULL, 10)); break;
    case 'f': {
        float value = strtof(r->value, NULL);
        memcpy(g2h(made), &value, 4);
        break;
    }
    case 'd': {
        double value = strtod(r->value, NULL);
        memcpy(g2h(made), &value, 8);
        break;
    }
    case 'x':
        for (uint32_t k = 0; r->value[2 * k]; ++k) {
            const char digits[] = {r->value[2 * k], r->value[2 * k + 1], 0};
            gw8(made + k, (uint8_t)strtoul(digits, NULL, 16));
        }
        break;
    }
    return *cell = made;
}
