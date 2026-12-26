// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <ForceFeedback/ForceFeedback.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void s32_ff_test_convert(int kind, void *structure, char *out, unsigned size);

int main(void)
{
    printf("is ff 0 %08x\n", (unsigned)FFIsForceFeedback(MACH_PORT_NULL));
    FFDeviceObjectReference device = (FFDeviceObjectReference)0x55;
    printf("create 0 %08x device %p\n", (unsigned)FFCreateDevice(MACH_PORT_NULL, &device), device);

    DWORD axes[2] = {FFJOFS_X, FFJOFS_Y};
    LONG direction[2] = {4500, 0};
    FFENVELOPE envelope = {sizeof(FFENVELOPE), 1000, 200, 3000, 400};
    FFCONSTANTFORCE constant = {5000};
    FFEFFECT effect;
    memset(&effect, 0, sizeof(effect));
    effect.dwSize = sizeof(FFEFFECT);
    effect.dwFlags = FFEFF_CARTESIAN | FFEFF_OBJECTOFFSETS;
    effect.dwDuration = 2 * FF_SECONDS;
    effect.dwSamplePeriod = 1000;
    effect.dwGain = 9000;
    effect.dwTriggerButton = FFEB_NOTRIGGER;
    effect.dwTriggerRepeatInterval = 0;
    effect.cAxes = 2;
    effect.rgdwAxes = axes;
    effect.rglDirection = direction;
    effect.lpEnvelope = &envelope;
    effect.cbTypeSpecificParams = sizeof(constant);
    effect.lpvTypeSpecificParams = &constant;
    effect.dwStartDelay = 25;
    printf("guest effect size %u custom size %u escape size %u\n", (unsigned)sizeof(FFEFFECT), (unsigned)sizeof(FFCUSTOMFORCE),
           (unsigned)sizeof(FFEFFESCAPE));

    FFEffectObjectReference ref = (FFEffectObjectReference)0x66;
    printf("create effect null device %08x ref %p\n",
           (unsigned)FFDeviceCreateEffect(NULL, kFFEffectType_ConstantForce_ID, &effect, &ref), ref);
    FFCAPABILITIES caps;
    UInt32 gain = 0;
    FFState state = 0;
    FFEFFESCAPE escape;
    memset(&escape, 0, sizeof(escape));
    printf("null device caps %08x property %08x state %08x escape %08x command %08x\n",
           (unsigned)FFDeviceGetForceFeedbackCapabilities(NULL, &caps),
           (unsigned)FFDeviceGetForceFeedbackProperty(NULL, FFPROP_FFGAIN, &gain, sizeof(gain)),
           (unsigned)FFDeviceGetForceFeedbackState(NULL, &state), (unsigned)FFDeviceEscape(NULL, &escape),
           (unsigned)FFDeviceSendForceFeedbackCommand(NULL, FFSFFC_RESET));
    printf("null effect start %08x get %08x release %08x release device %08x\n", (unsigned)FFEffectStart(NULL, 1, 0),
           (unsigned)FFEffectGetParameters(NULL, &effect, FFEP_ALLPARAMS), (unsigned)FFDeviceReleaseEffect(NULL, NULL),
           (unsigned)FFReleaseDevice(NULL));

    char text[512];
    s32_ff_test_convert(0, &effect, text, sizeof(text));
    printf("constant: %s\n", text);
    printf("constant back gain %u envelope %p axes %d params %u/%d delay %u\n", (unsigned)effect.dwGain, (void *)effect.lpEnvelope,
           effect.rgdwAxes == axes, (unsigned)effect.cbTypeSpecificParams, effect.lpvTypeSpecificParams == &constant,
           (unsigned)effect.dwStartDelay);

    LONG samples[4] = {1, -1, 2, -2};
    FFCUSTOMFORCE custom = {2, 500, 4, samples};
    effect.lpEnvelope = &envelope;
    effect.cbTypeSpecificParams = sizeof(custom);
    effect.lpvTypeSpecificParams = &custom;
    s32_ff_test_convert(1, &effect, text, sizeof(text));
    printf("custom: %s\n", text);
    printf("custom back params %u/%d channels %u samples %u data %d\n", (unsigned)effect.cbTypeSpecificParams,
           effect.lpvTypeSpecificParams == &custom, (unsigned)custom.cChannels, (unsigned)custom.cSamples,
           custom.rglForceData == samples);

    effect.dwSize = sizeof(FFEFFECT) - sizeof(DWORD);
    effect.dwStartDelay = 77;
    effect.lpvTypeSpecificParams = &constant;
    effect.cbTypeSpecificParams = sizeof(constant);
    s32_ff_test_convert(0, &effect, text, sizeof(text));
    printf("short: %s\n", text);
    printf("short back delay %u\n", (unsigned)effect.dwStartDelay);

    char in[8] = "ping", out[16] = "";
    escape.dwSize = sizeof(FFEFFESCAPE);
    escape.dwCommand = 42;
    escape.lpvInBuffer = in;
    escape.cbInBuffer = 4;
    escape.lpvOutBuffer = out;
    escape.cbOutBuffer = sizeof(out);
    s32_ff_test_convert(2, &escape, text, sizeof(text));
    printf("escape: %s\n", text);
    printf("escape back out %u in %d\n", (unsigned)escape.cbOutBuffer, escape.lpvInBuffer == in);
    return 0;
}
