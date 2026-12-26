// sdk: 10.6
#include <ApplicationServices/ApplicationServices.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int option_calls;
static Boolean last_setting;

static void component(SInt32 selector, UInt32 command, Boolean *setting)
{
    ++option_calls;
    if (setting && command == kComponentDebugOption) last_setting = *setting;
    if (setting && command == kGetDebugOption) *setting = 1;
}

static int compare_names(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

int main(void)
{
    char directory[256];
    const char *tmp = getenv("TMPDIR");
    snprintf(directory, sizeof(directory), "%s/s32-enum-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(directory)) return 1;
    const char *files[] = {"alpha.txt", "beta.txt", "gamma.txt"};
    char path[512];
    for (int k = 0; k < 3; ++k) {
        snprintf(path, sizeof(path), "%s/%s", directory, files[k]);
        FILE *f = fopen(path, "w");
        if (f) fclose(f);
    }
    CFURLRef folder = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)directory, (CFIndex)strlen(directory), true);
    CFURLEnumeratorRef enumerator = CFURLEnumeratorCreateForDirectoryURL(NULL, folder, (CFURLEnumeratorOptions)0, NULL);
    char *names[8];
    int count = 0;
    CFURLRef url = NULL;
    CFErrorRef error = NULL;
    CFURLEnumeratorResult result;
    while ((result = CFURLEnumeratorGetNextURL(enumerator, &url, &error)) != kCFURLEnumeratorEnd) {
        if (result != kCFURLEnumeratorSuccess || count == 8) break;
        CFStringRef name = CFURLCopyLastPathComponent(url);
        char buffer[64] = "";
        CFStringGetCString(name, buffer, sizeof(buffer), kCFStringEncodingUTF8);
        names[count++] = strdup(buffer);
        CFRelease(name);
    }
    qsort(names, count, sizeof(names[0]), compare_names);
    printf("enumerated %d:", count);
    for (int k = 0; k < count; ++k) printf(" %s", names[k]);
    printf(" end %d\n", result == kCFURLEnumeratorEnd);
    CFRelease(enumerator);
    CFRelease(folder);
    for (int k = 0; k < 3; ++k) {
        snprintf(path, sizeof(path), "%s/%s", directory, files[k]);
        unlink(path);
    }
    rmdir(directory);

    ItemCount encodings = 0;
    OSStatus status = TECCountAvailableTextEncodings(&encodings);
    static TextEncoding available[4096];
    ItemCount actual = 0;
    if (!status) status = TECGetAvailableTextEncodings(available, 4096, &actual);
    printf("text encodings %d count %lu listed %lu\n", (int)status, (unsigned long)encodings, (unsigned long)actual);

    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 20, NULL);
    UniChar characters[3] = {'W', 'i', '.'};
    CGGlyph glyphs[3];
    CTFontGetGlyphsForCharacters(font, characters, glyphs, 3);
    CGSize advances[3];
    double total = CTFontGetAdvancesForGlyphs(font, (CTFontOrientation)1, glyphs, advances, 3);
    printf("advances %.3f %.3f %.3f total %.3f\n", advances[0].width, advances[1].width, advances[2].width, total);
    CGRect boxes[3];
    CGRect all = CTFontGetBoundingRectsForGlyphs(font, (CTFontOrientation)1, glyphs, boxes, 3);
    printf("box W %.2f %.2f %.2f %.2f all width %.2f\n", boxes[0].origin.x, boxes[0].origin.y, boxes[0].size.width,
           boxes[0].size.height, all.size.width);
    printf("no advances %.3f\n", CTFontGetAdvancesForGlyphs(font, (CTFontOrientation)1, glyphs, NULL, 3));
    CGFontRef graphics = CTFontCopyGraphicsFont(font, NULL);
    CGRect units[3];
    printf("glyph bboxes %d", CGFontGetGlyphBBoxes(graphics, glyphs, 3, units));
    for (int k = 0; k < 3; ++k) printf(" %.0f,%.0f,%.0f,%.0f", units[k].origin.x, units[k].origin.y, units[k].size.width, units[k].size.height);
    printf("\n");
    CGFontRelease(graphics);
    CFRelease(font);

    Nanoseconds ns = DurationToNanoseconds(-25);
    printf("duration -25 is %llu ns\n", (unsigned long long)UnsignedWideToUInt64(ns));
    printf("duration back %d\n", (int)NanosecondsToDuration(UInt64ToUnsignedWide(1500000ULL)));
    AbsoluteTime early = DurationToAbsolute(1), late = DurationToAbsolute(4);
    Nanoseconds delta = AbsoluteDeltaToNanoseconds(late, early);
    printf("delta %llu ns\n", (unsigned long long)UnsignedWideToUInt64(delta));
    AbsoluteTime back = SubDurationFromAbsolute(1, late);
    printf("sub duration matches %d\n", UnsignedWideToUInt64(back) == UnsignedWideToUInt64(DurationToAbsolute(3)));
    wide target = {5, 0}, source = {0xffffffffu, 1};
    wide *sum = WideAdd(&target, &source);
    printf("wide add returns target %d hi %d lo %u\n", sum == &target, (int)target.hi, (unsigned)target.lo);
    wide product;
    printf("wide multiply returns target %d", WideMultiply(100000, 300000, &product) == &product);
    printf(" hi %d lo %u\n", (int)product.hi, (unsigned)product.lo);
    decimal d;
    decform form = {FLOATDECIMAL, 0, 6};
    num2dec(&form, 3.25, &d);
    printf("decimal %d %d %.*s back %.2f\n", d.sgn, d.exp, d.sig.length, d.sig.text, dec2num(&d));

    status = NewDebugComponent('S32t', "\pgenerated test", NewDebugComponentCallbackUPP(component));
    OSStatus option = NewDebugOption('S32t', 5, "\pfirst option");
    OSStatus set = SetDebugOptionValue('S32t', 5, true);
    printf("debug component %d option %d set %d callbacks %d last %d\n", (int)status, (int)option, (int)set,
           option_calls > 0, last_setting);
    printf("dispose %d\n", (int)DisposeDebugComponent('S32t'));
    return 0;
}
