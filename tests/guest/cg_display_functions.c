// sdk: 10.6
// Quartz Display Services: looking displays up, their size and mode, numbers that belong to no
// display, window levels, the gamma table and formula, fades and reconfiguration callbacks. Expected
// results are those of Mac OS X 10.7.5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { UNKNOWN = 12345 };

static CGDirectDisplayID display;

static void changed(CGDirectDisplayID which, CGDisplayChangeSummaryFlags flags, void *user)
{
    printf(" [%s %d %x]", (const char *)user, which == display, (unsigned)flags);
}

static void found(const char *label, CGError err, uint32_t count, const CGDirectDisplayID *list)
{
    printf("%s: %d, %u%s\n", label, (int)err, (unsigned)count, count && list[0] == display ? " main" : "");
}

static void lookups(void)
{
    CGDirectDisplayID list[8] = {0};
    uint32_t n = 9, mask = CGDisplayIDToOpenGLDisplayMask(display);
    CGRect bounds = CGDisplayBounds(display);
    CGError err = CGGetOnlineDisplayList(8, list, &n);
    found("online", err, n, list);
    n = 9;
    err = CGGetOnlineDisplayList(0, NULL, &n);
    printf("only the count: %d, %u\n", (int)err, (unsigned)n);
    err = CGGetDisplaysWithRect(bounds, 8, list, &n);
    found("in its own bounds", err, n, list);
    n = 9;
    err = CGGetDisplaysWithRect(CGRectMake(-5000, -5000, 10, 10), 8, list, &n);
    found("off the screen", err, n, list);
    err = CGGetDisplaysWithOpenGLDisplayMask(mask, 8, list, &n);
    found("with its opengl mask", err, n, list);
    n = 9;
    err = CGGetDisplaysWithOpenGLDisplayMask(0, 8, list, &n);
    found("with no mask", err, n, list);
    printf("one bit in the mask %d, display of the mask %d, of no mask %u, of another %u\n", __builtin_popcount(mask) == 1,
           CGOpenGLDisplayMaskToDisplayID(mask) == display, (unsigned)CGOpenGLDisplayMaskToDisplayID(0),
           (unsigned)CGOpenGLDisplayMaskToDisplayID(0x80000000));
}

static void facts(const char *label, CGDirectDisplayID id)
{
    CGRect r = CGDisplayBounds(id);
    CGSize size = CGDisplayScreenSize(id);
    printf("%s: active %d online %d main %d asleep %d", label, (int)CGDisplayIsActive(id), (int)CGDisplayIsOnline(id),
           (int)CGDisplayIsMain(id), (int)CGDisplayIsAsleep(id));
    printf(", mirrored %d %d %d of %d\n", (int)CGDisplayIsInMirrorSet(id), (int)CGDisplayIsAlwaysInMirrorSet(id),
           (int)CGDisplayIsInHWMirrorSet(id), (int)CGDisplayMirrorsDisplay(id));
    printf("  size %d %d %d, millimetres %d, %d bits, %d bytes a row\n", CGRectIsEmpty(r),
           r.size.width == CGDisplayPixelsWide(id), r.size.height == CGDisplayPixelsHigh(id), size.width > 0 && size.height > 0,
           (int)CGDisplayBitsPerPixel(id), CGDisplayBytesPerRow(id) >= CGDisplayPixelsWide(id) * 4);
    printf("  mode %d, modes %d, best mode %d, mask %d, vendor %d, model %d\n", CGDisplayCurrentMode(id) != NULL,
           CGDisplayAvailableModes(id) != NULL,
           CGDisplayBestModeForParameters(id, 32, CGDisplayPixelsWide(display), CGDisplayPixelsHigh(display), NULL) != NULL,
           CGDisplayIDToOpenGLDisplayMask(id) != 0, CGDisplayVendorNumber(id) != 0xffffffff,
           CGDisplayModelNumber(id) != 0xffffffff);
}

static void modes(void)
{
    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(display), same;
    char encoding[64] = "";
    CFStringRef name = CGDisplayModeCopyPixelEncoding(mode);
    CFStringGetCString(name, encoding, sizeof(encoding), kCFStringEncodingUTF8);
    CFRelease(name);
    printf("valid and safe %d, address of the screen %d\n", (int)(CGDisplayModeGetIOFlags(mode) & 3),
           CGDisplayBaseAddress(display) != NULL);
    printf("mode: size %d %d, pixels %s, for the desktop %d, type %d", CGDisplayModeGetWidth(mode) == CGDisplayPixelsWide(display),
           CGDisplayModeGetHeight(mode) == CGDisplayPixelsHigh(display), encoding, CGDisplayModeIsUsableForDesktopGUI(mode),
           CFGetTypeID(mode) == CGDisplayModeGetTypeID());
    long before = CFGetRetainCount(mode);
    same = CGDisplayModeRetain(mode);
    printf(", retained %d %ld", same == mode, CFGetRetainCount(mode) - before);
    CGDisplayModeRelease(same);
    CGDisplayModeRelease(NULL);
    printf(" %ld", CFGetRetainCount(mode) - before);
    printf(", of an unknown display %d, of nothing %d\n", CGDisplayCopyDisplayMode(UNKNOWN) != NULL,
           CGDisplayModeRetain(NULL) != NULL);
    CGDisplayModeRelease(mode);
    printf("switch to no mode %d, on an unknown display %d\n", (int)CGDisplaySwitchToMode(display, NULL),
           (int)CGDisplaySwitchToMode(UNKNOWN, CGDisplayCurrentMode(display)));
    printf("samples %d of %d bits, palette %d, set %d\n", (int)CGDisplaySamplesPerPixel(display),
           (int)CGDisplayBitsPerSample(display), CGDisplayCanSetPalette(display), (int)CGDisplaySetPalette(display, NULL));
    CGColorSpaceRef space = CGDisplayCopyColorSpace(display);
    printf("colour space %d, %d components\n", CGColorSpaceGetModel(space), (int)CGColorSpaceGetNumberOfComponents(space));
    CGColorSpaceRelease(space);
}

static void levels(void)
{
    printf("window levels");
    for (int key = kCGBaseWindowLevelKey; key < kCGNumberOfWindowLevelKeys; ++key) printf(" %d", (int)CGWindowLevelForKey(key));
    printf(", unknown %d %d\n", (int)CGWindowLevelForKey(-1), (int)CGWindowLevelForKey(99));
}

static void table(const char *label)
{
    CGGammaValue red[256] = {0}, green[256] = {0}, blue[256] = {0};
    uint32_t n = 0;
    CGError err = CGGetDisplayTransferByTable(display, 256, red, green, blue, &n);
    printf("%s: table %d %u", label, (int)err, (unsigned)n);
    if (n) printf(", red %.2f %.2f %.2f", red[0], red[n / 4], red[n - 1]);
    if (n) printf(", green %.2f %.2f %.2f", green[0], green[n / 4], green[n - 1]);
    if (n) printf(", blue %.2f %.2f %.2f", blue[0], blue[n / 4], blue[n - 1]);
    printf("\n");
}

static void gamma_functions(void)
{
    CGGammaValue ramp[256], few[4] = {9, 9, 9, 9}, two[2] = {1, 0}, f[9];
    uint32_t n = 0;
    printf("gamma table of %u, of an unknown display %u\n", (unsigned)CGDisplayGammaTableCapacity(display),
           (unsigned)CGDisplayGammaTableCapacity(UNKNOWN));
    printf("set the formula %d\n", (int)CGSetDisplayTransferByFormula(display, 0, 0.5, 2, 0.25, 1, 1, 0, 1, 0.5));
    table("formula");
    for (int k = 0; k < 256; ++k) ramp[k] = 1 - k / 255.0f;
    printf("set a table %d\n", (int)CGSetDisplayTransferByTable(display, 256, ramp, ramp, ramp));
    table("inverted");
    CGError err = CGGetDisplayTransferByFormula(display, f, f + 1, f + 2, f + 3, f + 4, f + 5, f + 6, f + 7, f + 8);
    printf("formula after a table %d\n", (int)err);
    err = CGGetDisplayTransferByTable(display, 4, few, few, few, &n);
    printf("four entries: %d %u, %.2f %.2f %.2f %.2f\n", (int)err, (unsigned)n, few[0], few[1], few[2], few[3]);
    printf("set two entries %d\n", (int)CGSetDisplayTransferByTable(display, 2, two, two, two));
    table("two entries");
    printf("set no entries %d, no colour %d, on an unknown display %d\n",
           (int)CGSetDisplayTransferByTable(display, 0, ramp, ramp, ramp),
           (int)CGSetDisplayTransferByTable(display, 256, NULL, ramp, ramp),
           (int)CGSetDisplayTransferByTable(UNKNOWN, 256, ramp, ramp, ramp));
    printf("formula out of order %d, out of range %d, without gamma %d, on an unknown display %d\n",
           (int)CGSetDisplayTransferByFormula(display, 1, 0, 1, 0, 1, 1, 0, 1, 1),
           (int)CGSetDisplayTransferByFormula(display, -1, 2, 1, 0, 1, 1, 0, 1, 1),
           (int)CGSetDisplayTransferByFormula(display, 0, 1, 0, 0, 1, 1, 0, 1, 1),
           (int)CGSetDisplayTransferByFormula(UNKNOWN, 0, 1, 1, 0, 1, 1, 0, 1, 1));
    CGDisplayRestoreColorSyncSettings();
    CGGammaValue red[256];
    err = CGGetDisplayTransferByTable(display, 256, red, red, red, &n);
    printf("restored: %d, from %.2f to %.2f\n", (int)err, red[0], red[n - 1]);
}

static void fades(void)
{
    CGDisplayFadeReservationToken token = 0, second = 0;
    printf("reserve %d", (int)CGAcquireDisplayFadeReservation(15, &token));
    printf(" %d, again %d", token != 0, (int)CGAcquireDisplayFadeReservation(5, &second));
    printf(", running %d", (int)CGDisplayFadeOperationInProgress());
    printf(", fade %d", (int)CGDisplayFade(token, 0.1, 0, 0.1, 0, 0, 0, true));
    printf(", running %d", (int)CGDisplayFadeOperationInProgress());
    printf(", fade without waiting %d", (int)CGDisplayFade(token, 2, 0.1, 0, 0, 0, 0, false));
    printf(", running %d", (int)CGDisplayFadeOperationInProgress());
    printf(", another %d", (int)CGDisplayFade(token, 0.1, 0.1, 0, 0, 0, 0, false));
    printf(", release %d", (int)CGReleaseDisplayFadeReservation(token));
    printf(", again %d", (int)CGReleaseDisplayFadeReservation(token));
    printf(", running %d, reserve while it runs %d\n", (int)CGDisplayFadeOperationInProgress(),
           (int)CGAcquireDisplayFadeReservation(5, &second));
    usleep(2500000);
    printf("fade over, running %d\n", (int)CGDisplayFadeOperationInProgress());
    printf("fade with a released token %d, with none %d\n", (int)CGDisplayFade(token, 0, 0, 0, 0, 0, 0, false),
           (int)CGDisplayFade(kCGDisplayFadeReservationInvalidToken, 0, 0, 0, 0, 0, 0, false));
    printf("reserve for no time %d, without a token %d\n", (int)CGAcquireDisplayFadeReservation(0, &token),
           (int)CGAcquireDisplayFadeReservation(5, NULL));
    printf("reserve for a moment %d", (int)CGAcquireDisplayFadeReservation(0.3, &token));
    usleep(600000);
    printf(", fade afterwards %d", (int)CGDisplayFade(token, 0, 0, 0, 0, 0, 0, false));
    printf(", reserve %d", (int)CGAcquireDisplayFadeReservation(5, &token));
    printf(", release %d\n", (int)CGReleaseDisplayFadeReservation(token));
}

static void callbacks(void)
{
    CFDictionaryRef old = CGDisplayCurrentMode(display), other = NULL;
    CFArrayRef list = CGDisplayAvailableModes(display);
    for (CFIndex k = 0; k < CFArrayGetCount(list) && !other; ++k) {
        CFDictionaryRef mode = CFArrayGetValueAtIndex(list, k);
        int width = 0;
        CFNumberGetValue(CFDictionaryGetValue(mode, kCGDisplayWidth), kCFNumberIntType, &width);
        if (width != (int)CGDisplayPixelsWide(display)) other = mode;
    }
    printf("callback %d, none %d\n", (int)CGDisplayRegisterReconfigurationCallback(changed, "changed"),
           (int)CGDisplayRegisterReconfigurationCallback(NULL, NULL));
    printf("switch");
    printf(" %d", (int)CGDisplaySwitchToMode(display, other));
    printf(", the same again %d", (int)CGDisplaySwitchToMode(display, other));
    printf(", back %d\n", (int)CGDisplaySwitchToMode(display, old));
    printf("removed %d", (int)CGDisplayRemoveReconfigurationCallback(changed, "changed"));
    printf(", again %d\n", (int)CGDisplayRemoveReconfigurationCallback(changed, "changed"));
}

int main(void)
{
    display = CGMainDisplayID();
    lookups();
    facts("main display", display);
    facts("display 0", 0);
    facts("unknown display", UNKNOWN);
    modes();
    levels();
    gamma_functions();
    fades();
    callbacks();
    return 0;
}
