// sdk: 10.6
// Display identifiers, capture, fades, gamma tables and configurations.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <string.h>

static CGDirectDisplayID main_id;

static void describe(const char *label, CGDirectDisplayID id)
{
    CGRect b = CGDisplayBounds(id);
    printf("%s: active %d online %d main %d wide %d high %d depth %d sample %d samples %d row %d\n", label, CGDisplayIsActive(id),
           CGDisplayIsOnline(id), CGDisplayIsMain(id), CGDisplayPixelsWide(id) > 0, CGDisplayPixelsHigh(id) > 0,
           (int)CGDisplayBitsPerPixel(id), (int)CGDisplayBitsPerSample(id), (int)CGDisplaySamplesPerPixel(id),
           CGDisplayBytesPerRow(id) > 0);
    printf("%s: mode %d modes %d best %d bounds %d mask %d gamma entries %u primary is main %d\n", label,
           CGDisplayCurrentMode(id) != NULL, CGDisplayAvailableModes(id) != NULL,
           CGDisplayBestModeForParameters(id, 32, 800, 600, NULL) != NULL, b.size.width > 0,
           CGDisplayIDToOpenGLDisplayMask(id) != 0, (unsigned)CGDisplayGammaTableCapacity(id),
           CGDisplayPrimaryDisplay(id) == main_id);
}

static void lists(void)
{
    CGDirectDisplayID list[3] = {9, 9, 9};
    uint32_t n = 77;
    CGError e = CGGetActiveDisplayList(0, NULL, &n);
    printf("count displays %d some %d\n", e, n >= 1 && n < 77);
    n = 77;
    e = CGGetActiveDisplayList(0, list, &n);
    printf("no room %d some %d list %u\n", e, n >= 1 && n < 77, (unsigned)list[0]);
    n = 77;
    e = CGGetDisplaysWithPoint(CGPointMake(5, 5), 3, list, &n);
    printf("at 5,5 %d %u main %d\n", e, (unsigned)n, list[0] == main_id);
    n = 77;
    list[0] = 9;
    e = CGGetDisplaysWithPoint(CGPointMake(-5000, 5), 3, list, &n);
    printf("outside %d %u %u\n", e, (unsigned)n, (unsigned)list[0]);
    n = 77;
    e = CGGetDisplaysWithRect(CGRectMake(1, 1, 50, 50), 3, list, &n);
    printf("in a rect %d %u main %d\n", e, (unsigned)n, list[0] == main_id);
    printf("no mask is display %u\n", (unsigned)CGOpenGLDisplayMaskToDisplayID(0));
}

static void capture(CGDirectDisplayID other)
{
    printf("release before capture %d all %d\n", CGDisplayRelease(main_id), CGReleaseAllDisplays());
    printf("capture %d", CGDisplayCapture(main_id));
    printf(" captured %d shield %d", CGDisplayIsCaptured(main_id), CGShieldingWindowID(main_id) != 0);
    printf(" release %d", CGDisplayRelease(main_id));
    printf(" captured %d shield %d again %d\n", CGDisplayIsCaptured(main_id), CGShieldingWindowID(main_id) != 0,
           CGDisplayRelease(main_id));
    printf("capture all %d twice %d", CGCaptureAllDisplays(), CGCaptureAllDisplays());
    printf(" release all %d again %d\n", CGReleaseAllDisplays(), CGReleaseAllDisplays());
    printf("capture unknown %d", CGDisplayCapture(other));
    printf(" captured %d %d release %d\n", CGDisplayIsCaptured(other), CGDisplayIsCaptured(main_id), CGDisplayRelease(other));
    printf("move the pointer there %d\n", CGDisplayMoveCursorToPoint(other, CGPointMake(3, 3)));
}

static void fades(void)
{
    CGDisplayFadeReservationToken token = 7, second = 7;
    printf("reserve 0 s %d", CGAcquireDisplayFadeReservation(0, &token));
    printf(" nowhere %d", CGAcquireDisplayFadeReservation(1, NULL));
    printf(" 5 s %d token %d", CGAcquireDisplayFadeReservation(5, &token), token != kCGDisplayFadeReservationInvalidToken);
    CGError e = CGAcquireDisplayFadeReservation(5, &second);
    printf(" second %d token %u\n", e, (unsigned)second);
    printf("fade %d", CGDisplayFade(token, 0, 0, 0, 0, 0, 0, true));
    printf(" without a reservation %d", CGDisplayFade(kCGDisplayFadeReservationInvalidToken, 0, 0, 0, 0, 0, 0, true));
    printf(" release %d again %d\n", CGReleaseDisplayFadeReservation(token), CGReleaseDisplayFadeReservation(token));
}

static void gamma_state(const char *label, CGError e)
{
    CGGammaValue f[9], r[256], g[256], b[256];
    memset(f, 0, sizeof(f));
    CGError got = CGGetDisplayTransferByFormula(main_id, f, f + 1, f + 2, f + 3, f + 4, f + 5, f + 6, f + 7, f + 8);
    uint32_t n = 0;
    CGGetDisplayTransferByTable(main_id, 256, r, g, b, &n);
    printf("%s: %d, formula %d %.3f %.3f %.3f, %u entries %.3f %.3f %.3f %.3f\n", label, e, got, f[0], f[1], f[2], (unsigned)n,
           r[0], r[64], g[128], b[255]);
}

static CGError formula(float low, float high, float power)
{
    return CGSetDisplayTransferByFormula(main_id, low, high, power, low, high, power, low, high, power);
}

static void gamma_tables(CGDirectDisplayID other)
{
    CGGammaValue four[4] = {0, .1f, .2f, .5f}, two[2] = {1, 0}, one = .5f, r[4], g[4], b[4];
    uint8_t bytes[4] = {0, 85, 170, 255};
    uint32_t n = 77;
    gamma_state("start", 0);
    CGGetDisplayTransferByTable(main_id, 4, r, g, b, &n);
    printf("first 4 entries: %u %.3f %.3f %.3f\n", (unsigned)n, r[1], g[2], b[3]);
    gamma_state("four entries", CGSetDisplayTransferByTable(main_id, 4, four, four, four));
    gamma_state("two entries", CGSetDisplayTransferByTable(main_id, 2, two, two, two));
    gamma_state("one entry", CGSetDisplayTransferByTable(main_id, 1, &one, &one, &one));
    gamma_state("four bytes", CGSetDisplayTransferByByteTable(main_id, 4, bytes, bytes, bytes));
    gamma_state("half as bright", formula(0, .5f, 1));
    gamma_state("gamma 2", formula(.25f, .75f, 2));
    gamma_state("low above high", formula(.5f, .2f, 1));
    gamma_state("above 1", formula(0, 1.5f, 1));
    gamma_state("below 0", formula(-.1f, 1, 1));
    gamma_state("gamma 0", formula(0, 1, 0));
    gamma_state("identity", formula(0, 1, 1));
    printf("no entries: set %d get %d\n", CGSetDisplayTransferByTable(main_id, 0, four, four, four),
           CGGetDisplayTransferByTable(main_id, 0, r, g, b, &n));
    printf("no tables: set %d get %d\n", CGSetDisplayTransferByTable(main_id, 4, NULL, four, four),
           CGGetDisplayTransferByTable(main_id, 4, NULL, NULL, NULL, &n));
    printf("unknown display: set %d get %d formula %d\n", CGSetDisplayTransferByTable(other, 4, four, four, four),
           CGGetDisplayTransferByTable(other, 4, r, g, b, &n), CGSetDisplayTransferByFormula(other, 0, 1, 1, 0, 1, 1, 0, 1, 1));
}

static void configurations(CGDirectDisplayID other)
{
    CGDisplayConfigRef config = NULL;
    CGBeginDisplayConfiguration(&config);
    printf("mirror itself %d unknown %d nothing %d\n", CGConfigureDisplayMirrorOfDisplay(config, main_id, main_id),
           CGConfigureDisplayMirrorOfDisplay(config, main_id, other),
           CGConfigureDisplayMirrorOfDisplay(config, main_id, kCGNullDirectDisplay));
    printf("origin of unknown %d mode of unknown %d\n", CGConfigureDisplayOrigin(config, other, 5, 5),
           CGConfigureDisplayMode(config, other, CGDisplayCurrentMode(main_id)));
    printf("cancel %d\n", CGCancelDisplayConfiguration(config));
    CGBeginDisplayConfiguration(&config);
    printf("stereo %d", CGConfigureDisplayStereoOperation(config, main_id, true, false));
    printf(" complete %d\n", CGCompleteDisplayConfiguration(config, kCGConfigureForAppOnly));
    CGBeginDisplayConfiguration(&config);
    printf("nothing to do %d\n", CGCompleteDisplayConfiguration(config, kCGConfigureForAppOnly));
    printf("no mode %d %d unknown display %d %d\n", CGDisplaySwitchToMode(main_id, NULL), CGDisplaySetDisplayMode(main_id, NULL, NULL),
           CGDisplaySwitchToMode(other, CGDisplayCurrentMode(main_id)), CGDisplaySetDisplayMode(other, NULL, NULL));
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    main_id = CGMainDisplayID();
    CGDirectDisplayID other = main_id + 1000;
    describe("main display", main_id);
    describe("no display", kCGNullDirectDisplay);
    describe("unknown display", other);
    lists();
    capture(other);
    fades();
    gamma_tables(other);
    configurations(other);
    return 0;
}
