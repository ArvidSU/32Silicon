#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreFoundation/CoreFoundation.h>
#include <mach-o/dyld.h>
#include <stdio.h>

int main(void)
{
    const uint32_t quiet = NSADDIMAGE_OPTION_RETURN_ON_ERROR;
    const struct mach_header *system = NSAddImage("/usr/lib/libSystem.B.dylib", quiet);
    printf("libSystem %d magic %d\n", system != NULL, system && system->magic == MH_MAGIC);
    printf("same header %d\n", NSAddImage("/usr/lib/libSystem.B.dylib", quiet) == system);
    printf("already loaded %d\n", NSAddImage("/usr/lib/libSystem.B.dylib", quiet | NSADDIMAGE_OPTION_RETURN_ONLY_IF_LOADED) != NULL);
    const char *partial = "CoreFoundation.framework/CoreFoundation";
    printf("partial path without searching %d\n", NSAddImage(partial, quiet) != NULL);
    const struct mach_header *cf = NSAddImage(partial, quiet | NSADDIMAGE_OPTION_WITH_SEARCHING);
    printf("partial path with searching %d\n", cf != NULL);
    printf("missing %d\n", NSAddImage("/nonexistent-32silicon/libmissing.dylib", quiet) != NULL);
    NSSymbol symbol = cf ? NSLookupSymbolInImage(cf, "_CFStringGetLength", NSLOOKUPSYMBOLINIMAGE_OPTION_RETURN_ON_ERROR) : NULL;
    printf("symbol %d\n", symbol != NULL);
    if (symbol) {
        CFIndex (*length)(CFStringRef) = (CFIndex (*)(CFStringRef))NSAddressOfSymbol(symbol);
        printf("call %ld\n", (long)length(CFSTR("hello")));
    }
    printf("defined %d undefined %d\n", cf && NSIsSymbolNameDefinedInImage(cf, "_CFStringGetLength"),
           cf && NSIsSymbolNameDefinedInImage(cf, "_NoSuchFunction32Silicon"));
    printf("missing symbol %d\n",
           cf && NSLookupSymbolInImage(cf, "_NoSuchFunction32Silicon", NSLOOKUPSYMBOLINIMAGE_OPTION_RETURN_ON_ERROR) != NULL);
    const struct mach_header *qc = NSAddImage("/System/Library/Frameworks/QuartzCore.framework/QuartzCore", quiet);
    NSSymbol format = qc ? NSLookupSymbolInImage(qc, "_kCIFormatARGB8", NSLOOKUPSYMBOLINIMAGE_OPTION_RETURN_ON_ERROR) : NULL;
    printf("integer constant %d\n", format && *(const int *)NSAddressOfSymbol(format) > 0);
    NSSymbol key = qc ? NSLookupSymbolInImage(qc, "_kCIInputImageKey", NSLOOKUPSYMBOLINIMAGE_OPTION_RETURN_ON_ERROR) : NULL;
    CFStringRef image_key = key ? *(CFStringRef *)NSAddressOfSymbol(key) : NULL;
    printf("string constant %d\n", image_key && CFEqual(image_key, CFSTR("inputImage")));
    printf("dyld present %d\n", _dyld_present());
    return 0;
}
