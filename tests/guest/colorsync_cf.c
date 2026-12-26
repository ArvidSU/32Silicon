// sdk: 10.6
// The CF ColorSync API of ColorSyncProfile.h, ColorSyncTransform.h, ColorSyncCMM.h and
// ColorSyncDevice.h: named profiles, their data, header, tags, digest and description,
// mutable copies, verification, gamma, a transform converting pixels, the installed
// profiles and CMMs, and, under 32Silicon only, device registration, custom profiles and
// device information in the per-process device table (nothing reaches the host's ColorSync
// settings, so the host cannot run that part) and the old display calibrator (no
// calibrator runs: noErr and isGood false, as when the user cancels). The first part's expected output is the host
// running the program natively (clang -arch arm64); the second part's follows
// ColorSyncDevice.h. See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#ifdef __i386__
#include <Carbon/Carbon.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>

static int profiles, cmms, device_profiles, own_profiles;

static bool each_profile(CFDictionaryRef info, void *user)
{
    ++profiles;
    return true;
}

static bool each_cmm(ColorSyncCMMRef cmm, void *user)
{
    ++cmms;
    return cmms < 100;
}

static bool each_device_profile(CFDictionaryRef info, void *user)
{
    ++device_profiles;
    CFUUIDRef id = CFDictionaryGetValue(info, kColorSyncDeviceID);
    if (id && CFEqual(id, user)) {
        ++own_profiles;
        char pid[64] = "", mode[64] = "";
        CFStringGetCString(CFDictionaryGetValue(info, kColorSyncDeviceProfileID), pid, sizeof(pid), kCFStringEncodingUTF8);
        CFStringRef m = CFDictionaryGetValue(info, kColorSyncDeviceModeDescription);
        if (m) CFStringGetCString(m, mode, sizeof(mode), kCFStringEncodingUTF8);
        printf("device profile %s mode %s factory %d default %d current %d url %d\n", pid, mode,
               CFDictionaryGetValue(info, kColorSyncDeviceProfileIsFactory) == kCFBooleanTrue,
               CFDictionaryGetValue(info, kColorSyncDeviceProfileIsDefault) == kCFBooleanTrue,
               CFDictionaryGetValue(info, kColorSyncDeviceProfileIsCurrent) == kCFBooleanTrue,
               CFDictionaryGetValue(info, kColorSyncDeviceProfileURL) != kCFNull);
    }
    return true;
}

static CFDictionaryRef dict(const void **keys, const void **values, CFIndex n)
{
    return CFDictionaryCreate(NULL, keys, values, n, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    ColorSyncProfileRef rgb = ColorSyncProfileCreateWithName(kColorSyncGenericRGBProfile);
    ColorSyncProfileRef gray = ColorSyncProfileCreateWithName(kColorSyncGenericGrayProfile);
    printf("named %d %d type %d\n", rgb != NULL, gray != NULL, CFGetTypeID(rgb) == ColorSyncProfileGetTypeID());
    CFErrorRef err = NULL;
    CFDataRef data = ColorSyncProfileCopyData(rgb, &err);
    printf("data %d error %d\n", data && CFDataGetLength(data) > 128, err != NULL);
    ColorSyncProfileRef again = ColorSyncProfileCreate(data, &err);
    printf("from data %d\n", again != NULL);
    CFDataRef header = ColorSyncProfileCopyHeader(rgb);
    const UInt8 *h = CFDataGetBytePtr(header);
    printf("header %d space %.4s pcs %.4s\n", (int)CFDataGetLength(header), (const char *)h + 16, (const char *)h + 20);
    ColorSyncMD5 a = ColorSyncProfileGetMD5(rgb), b = ColorSyncProfileGetMD5(again);
    int zero = 1;
    for (int k = 0; k < 16; ++k) zero &= a.digest[k] == 0;
    printf("md5 same %d zero %d\n", !memcmp(&a, &b, sizeof(a)), zero);
    CFStringRef desc = ColorSyncProfileCopyDescriptionString(rgb);
    printf("description %d\n", desc && CFStringGetLength(desc) > 0);
    CFArrayRef tags = ColorSyncProfileCopyTagSignatures(rgb);
    printf("tags %d has desc %d has none %d\n", tags && CFArrayGetCount(tags) > 3, ColorSyncProfileContainsTag(rgb, CFSTR("desc")),
           ColorSyncProfileContainsTag(rgb, CFSTR("zzzz")));
    CFDataRef wtpt = ColorSyncProfileCopyTag(rgb, CFSTR("wtpt"));
    printf("wtpt %d\n", wtpt ? (int)CFDataGetLength(wtpt) : -1);
    ColorSyncMutableProfileRef m = ColorSyncProfileCreateMutableCopy(rgb);
    CFDataRef blob = CFDataCreate(NULL, (const UInt8 *)"zzzz\0\0\0\0abcd", 12);
    ColorSyncProfileSetTag(m, CFSTR("zzzz"), blob);
    printf("set tag %d", ColorSyncProfileContainsTag(m, CFSTR("zzzz")));
    ColorSyncProfileRemoveTag(m, CFSTR("zzzz"));
    printf(" removed %d\n", ColorSyncProfileContainsTag(m, CFSTR("zzzz")));
    CFErrorRef errors = NULL, warnings = NULL;
    printf("verify %d\n", ColorSyncProfileVerify(rgb, &errors, &warnings));
    float gamma = ColorSyncProfileEstimateGamma(rgb, &err);
    printf("gamma %.1f\n", (double)gamma);
    CFURLRef url = ColorSyncProfileGetURL(rgb, &err);
    printf("url %d\n", url != NULL);
    ColorSyncMutableProfileRef empty = ColorSyncProfileCreateMutable();
    printf("mutable %d\n", empty != NULL);

    const void *keys[] = {kColorSyncProfile, kColorSyncRenderingIntent, kColorSyncTransformTag};
    const void *src_values[] = {rgb, kColorSyncRenderingIntentPerceptual, kColorSyncTransformDeviceToPCS};
    const void *dst_values[] = {gray, kColorSyncRenderingIntentPerceptual, kColorSyncTransformPCSToDevice};
    CFDictionaryRef s = dict(keys, src_values, 3), d = dict(keys, dst_values, 3);
    const void *steps[] = {s, d};
    CFArrayRef seq = CFArrayCreate(NULL, steps, 2, &kCFTypeArrayCallBacks);
    ColorSyncTransformRef t = ColorSyncTransformCreate(seq, NULL);
    printf("transform %d type %d\n", t != NULL, t && CFGetTypeID(t) == ColorSyncTransformGetTypeID());
    uint8_t in[6] = {255, 255, 255, 0, 0, 0}, out[2] = {7, 7};
    bool ok = ColorSyncTransformConvert(t, 2, 1, out, kColorSync8BitInteger, kColorSyncByteOrderDefault, 2, in,
                                        kColorSync8BitInteger, kColorSyncByteOrderDefault, 6, NULL);
    printf("convert %d white %d black %d\n", ok, out[0] > 250, out[1] < 5);
    CFTypeRef prop = ColorSyncTransformCopyProperty(t, kColorSyncTransformFullConversionData, NULL);
    printf("property %d\n", prop != NULL);

    uint32_t seed = 0;
    ColorSyncIterateInstalledProfiles(each_profile, &seed, NULL, &err);
    printf("installed %d seed %d\n", profiles > 0, seed != 0);
    ColorSyncIterateInstalledCMMs(each_cmm, NULL);
    printf("cmms %d\n", cmms > 0);

    struct utsname os;
    uname(&os);
    if (!getenv("S32_HEADLESS") && strncmp(os.release, "11.", 3)) return 0;
    CFUUIDRef id = CFUUIDCreateFromString(NULL, CFSTR("5E1F7A00-3232-4C1C-8F00-000000000032"));
    const void *name_keys[] = {CFSTR("en_US")};
    const void *name_values[] = {CFSTR("Test Printer")};
    CFDictionaryRef names = dict(name_keys, name_values, 1);
    const void *mode_values[] = {CFSTR("Glossy")};
    CFDictionaryRef modes = dict(name_keys, mode_values, 1);
    const void *pkeys[] = {kColorSyncDeviceProfileURL, kColorSyncDeviceModeDescriptions};
    const void *pvalues[] = {url, modes};
    CFDictionaryRef profile1 = dict(pkeys, pvalues, 2);
    const void *pvalues2[] = {ColorSyncProfileGetURL(gray, NULL), modes};
    CFDictionaryRef profile2 = dict(pkeys, pvalues2, 2);
    const void *fkeys[] = {CFSTR("1"), CFSTR("2"), kColorSyncDeviceDefaultProfileID};
    const void *fvalues[] = {profile1, profile2, CFSTR("1")};
    CFDictionaryRef factory = dict(fkeys, fvalues, 3);
    const void *ikeys[] = {kColorSyncDeviceDescriptions, kColorSyncFactoryProfiles};
    const void *ivalues[] = {names, factory};
    CFDictionaryRef info = dict(ikeys, ivalues, 2);
    const void *bad_values[] = {names, names};
    CFDictionaryRef bad = dict(ikeys, bad_values, 1);
    printf("register bad %d", ColorSyncRegisterDevice(kColorSyncPrinterDeviceClass, id, bad));
    printf(" register %d\n", ColorSyncRegisterDevice(kColorSyncPrinterDeviceClass, id, info));
    CFDictionaryRef got = ColorSyncDeviceCopyDeviceInfo(kColorSyncPrinterDeviceClass, id);
    char text[64] = "";
    CFStringRef dn = got ? CFDictionaryGetValue(got, kColorSyncDeviceDescription) : NULL;
    if (dn) CFStringGetCString(dn, text, sizeof(text), kCFStringEncodingUTF8);
    CFDictionaryRef gf = got ? CFDictionaryGetValue(got, kColorSyncFactoryProfiles) : NULL;
    printf("info %d name %s factory %d default %d\n", got != NULL, text, gf ? (int)CFDictionaryGetCount(gf) : -1,
           gf && CFEqual(CFDictionaryGetValue(gf, kColorSyncDeviceDefaultProfileID), CFSTR("1")));
    ColorSyncIterateDeviceProfiles(each_device_profile, (void *)id);
    printf("own profiles %d\n", own_profiles);
    const void *ckeys[] = {CFSTR("2")};
    const void *cvalues[] = {url};
    CFDictionaryRef custom = dict(ckeys, cvalues, 1);
    const void *xkeys[] = {CFSTR("9")};
    CFDictionaryRef unknown = dict(xkeys, cvalues, 1);
    printf("custom unknown id %d", ColorSyncDeviceSetCustomProfiles(kColorSyncPrinterDeviceClass, id, unknown));
    printf(" custom %d\n", ColorSyncDeviceSetCustomProfiles(kColorSyncPrinterDeviceClass, id, custom));
    got = ColorSyncDeviceCopyDeviceInfo(kColorSyncPrinterDeviceClass, id);
    CFDictionaryRef gc = CFDictionaryGetValue(got, kColorSyncCustomProfiles);
    printf("custom in info %d\n", gc ? (int)CFDictionaryGetCount(gc) : -1);
    own_profiles = 0;
    ColorSyncIterateDeviceProfiles(each_device_profile, (void *)id);
    ColorSyncProfileRef dp = ColorSyncProfileCreateDeviceProfile(kColorSyncPrinterDeviceClass, id, CFSTR("2"));
    printf("device profile from custom %d\n", dp != NULL);
    printf("unregister %d again %d\n", ColorSyncUnregisterDevice(kColorSyncPrinterDeviceClass, id),
           ColorSyncUnregisterDevice(kColorSyncPrinterDeviceClass, id));
    printf("info after %d\n", ColorSyncDeviceCopyDeviceInfo(kColorSyncPrinterDeviceClass, id) == NULL);
#ifdef __i386__
    CalibratorInfo cal = {sizeof(cal), 0, 0, NULL, NULL, true};
    printf("calibrate %d good %d\n", (int)CMCalibrateDisplay(&cal), cal.isGood);
#endif
    return 0;
}
