// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <CoreMIDI/CoreMIDI.h>
#include <DiskArbitration/DiskArbitration.h>
#include <IOKit/IOKitLib.h>
#include <IOSurface/IOSurface.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __i386__
int SecRandomCopyBytes(const void *rnd, size_t count, uint8_t *bytes);
#else
#include <Security/SecRandom.h>
#endif

static void show(const char *label, CFStringRef text)
{
    char buffer[256] = "(null)";
    if (text) CFStringGetCString(text, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf("%s %s\n", label, buffer);
}

static void show_type(const char *label, OSType type)
{
    printf("%s %c%c%c%c\n", label, (char)(type >> 24), (char)(type >> 16), (char)(type >> 8), (char)type);
}

static CFNumberRef number(int value) { return CFNumberCreate(NULL, kCFNumberIntType, &value); }

int main(void)
{
    CFStringRef s = UTCreateStringForOSType('TEXT');
    show("ostype string", s);
    CFRelease(s);
    show_type("ostype from string", UTGetOSTypeFromString(CFSTR("8BIM")));
    printf("status %s\n", GetMacOSStatusErrorString(-43));

    CFMutableBitVectorRef bits = CFBitVectorCreateMutable(NULL, 0);
    CFBitVectorSetCount(bits, 16);
    CFBitVectorSetBitAtIndex(bits, 3, 1);
    CFBitVectorSetBits(bits, CFRangeMake(8, 4), 1);
    CFRange all = CFRangeMake(0, 16);
    printf("bits %ld first %ld last %ld at9 %u at4 %u contains0 %d\n", (long)CFBitVectorGetCountOfBit(bits, all, 1),
           (long)CFBitVectorGetFirstIndexOfBit(bits, all, 1), (long)CFBitVectorGetLastIndexOfBit(bits, all, 1),
           (unsigned)CFBitVectorGetBitAtIndex(bits, 9), (unsigned)CFBitVectorGetBitAtIndex(bits, 4),
           CFBitVectorContainsBit(bits, all, 0));
    CFBitVectorSetAllBits(bits, 0);
    printf("cleared %ld\n", (long)CFBitVectorGetCountOfBit(bits, all, 1));
    CFRelease(bits);

    printf("windows code %u\n", (unsigned)CFLocaleGetWindowsLocaleCodeFromLocaleIdentifier(CFSTR("en_US")));
    s = CFLocaleCreateLocaleIdentifierFromWindowsLocaleCode(NULL, 1031);
    show("from windows code", s);
    CFRelease(s);
    s = CFLocaleCreateCanonicalLocaleIdentifierFromScriptManagerCodes(NULL, 1, 1);
    show("from script codes", s);
    CFRelease(s);
    CFDictionaryRef parts = CFLocaleCreateComponentsFromLocaleIdentifier(NULL, CFSTR("de_CH"));
    show("language", CFDictionaryGetValue(parts, CFSTR("kCFLocaleLanguageCodeKey")));
    s = CFLocaleCreateLocaleIdentifierFromComponents(NULL, parts);
    show("rebuilt", s);
    CFRelease(s);
    CFRelease(parts);
    CFCalendarRef calendar = CFCalendarCreateWithIdentifier(NULL, CFSTR("gregorian"));
    show("calendar", CFCalendarGetIdentifier(calendar));
    CFRelease(calendar);

    TECObjectRef converter = NULL;
    TextEncoding utf8 = CreateTextEncoding(kTextEncodingUnicodeDefault, kTextEncodingDefaultVariant, kUnicodeUTF8Format);
    OSStatus status = TECCreateConverter(&converter, kTextEncodingMacRoman, utf8);
    unsigned char out[32] = {0};
    ByteCount read = 0, written = 0;
    if (!status) status = TECConvertText(converter, (ConstTextPtr) "caf\x8e!", 5, &read, out, sizeof(out), &written);
    printf("tec %d converter %d read %lu wrote %lu:", (int)status, converter != NULL, (unsigned long)read,
           (unsigned long)written);
    for (ByteCount k = 0; k < written; ++k) printf(" %02x", out[k]);
    printf("\n");
    printf("tec dispose %d\n", (int)TECDisposeConverter(converter));
    ScriptCode script = -1;
    LangCode language = -1;
    printf("script info %d %d %d\n", (int)RevertTextEncodingToScriptInfo(kTextEncodingMacJapanese, &script, &language, NULL),
           script, language);

    CollatorRef collator = NULL;
    status = UCCreateCollator(NULL, 0, kUCCollateStandardOptions, &collator);
    UniChar a[] = {'a', 'b', 'c'}, b[] = {'a', 'b', 'd'};
    Boolean equivalent = 1;
    SInt32 order = 0;
    if (!status) status = UCCompareText(collator, a, 3, b, 3, &equivalent, &order);
    printf("collate %d equivalent %d order %d\n", (int)status, equivalent, order < 0 ? -1 : order > 0);
    status = UCDisposeCollator(&collator);
    printf("collator disposed %d cleared %d\n", (int)status, collator == NULL);

    s = SCDynamicStoreKeyCreateNetworkGlobalEntity(NULL, CFSTR("State:"), CFSTR("IPv4"));
    show("sc global", s);
    CFRelease(s);
    s = SCDynamicStoreKeyCreateNetworkInterfaceEntity(NULL, CFSTR("Setup:"), CFSTR("en0"), CFSTR("AirPort"));
    show("sc interface", s);
    CFRelease(s);
    s = SCDynamicStoreKeyCreateComputerName(NULL);
    show("sc computer name key", s);
    CFRelease(s);
    printf("sc error %s\n", SCErrorString(kSCStatusNoKey));

    io_registry_entry_t root = IORegistryGetRootEntry(MACH_PORT_NULL);
    io_name_t name = "";
    printf("root %d name %d %s same %d\n", root != 0, (int)IORegistryEntryGetNameInPlane(root, kIOServicePlane, name),
           name, (int)IOObjectIsEqualTo(root, root));
    io_service_t platform = IOServiceGetMatchingService(MACH_PORT_NULL, IOServiceMatching("IOPlatformExpertDevice"));
    s = IOObjectCopyClass(platform);
    show("platform class", s);
    CFRelease(s);
    io_iterator_t children = 0;
    printf("children %d", (int)IORegistryEntryGetChildIterator(root, kIOServicePlane, &children));
    io_object_t child = IOIteratorNext(children);
    printf(" first is platform %d\n", (int)IOObjectIsEqualTo(child, platform));
    IOObjectRelease(child);
    IOObjectRelease(children);
    IOObjectRelease(platform);
    IOObjectRelease(root);

    DASessionRef session = DASessionCreate(NULL);
    DADiskRef disk = DADiskCreateFromBSDName(NULL, session, "disk0");
    printf("disk %s\n", disk ? DADiskGetBSDName(disk) : "(none)");
    CFDictionaryRef description = disk ? DADiskCopyDescription(disk) : NULL;
    show("disk media name", description ? CFDictionaryGetValue(description, CFSTR("DAMediaBSDName")) : NULL);
    if (description) CFRelease(description);
    DADiskRef whole = disk ? DADiskCopyWholeDisk(disk) : NULL;
    printf("whole %s type ok %d\n", whole ? DADiskGetBSDName(whole) : "(none)",
           disk && CFGetTypeID(disk) == DADiskGetTypeID());
    if (whole) CFRelease(whole);
    if (disk) CFRelease(disk);
    CFRelease(session);

    uint8_t random[32];
    memset(random, 0, sizeof(random));
    int nonzero = 0;
    status = SecRandomCopyBytes(NULL, sizeof(random), random);
    for (unsigned k = 0; k < sizeof(random); ++k) nonzero |= random[k];
    printf("random %d nonzero %d\n", (int)status, nonzero != 0);

    ItemCount devices = MIDIGetNumberOfDevices(), present = 0;
    for (ItemCount k = 0; k < devices; ++k) present += MIDIGetDevice(k) != 0;
    printf("midi devices consistent %d\n", present == devices && devices < 10000);

    CFMutableDictionaryRef properties = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                                                  &kCFTypeDictionaryValueCallBacks);
    CFNumberRef w = number(64), h = number(32), bpe = number(4);
    CFDictionarySetValue(properties, CFSTR("IOSurfaceWidth"), w);
    CFDictionarySetValue(properties, CFSTR("IOSurfaceHeight"), h);
    CFDictionarySetValue(properties, CFSTR("IOSurfaceBytesPerElement"), bpe);
    IOSurfaceRef surface = IOSurfaceCreate(properties);
    printf("surface %d %lu x %lu, %lu bytes per element, row covers %d\n", surface != NULL,
           (unsigned long)IOSurfaceGetWidth(surface), (unsigned long)IOSurfaceGetHeight(surface),
           (unsigned long)IOSurfaceGetBytesPerElement(surface), IOSurfaceGetBytesPerRow(surface) >= 256);
    IOSurfaceSetValue(surface, CFSTR("s32.test"), w);
    CFTypeRef value = IOSurfaceCopyValue(surface, CFSTR("s32.test"));
    printf("surface value %d\n", value && CFEqual(value, w));
    if (value) CFRelease(value);
    CFRelease(surface);
    CFRelease(properties);
    CFRelease(w);
    CFRelease(h);
    CFRelease(bpe);
    return 0;
}
