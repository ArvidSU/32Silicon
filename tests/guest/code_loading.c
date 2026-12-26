// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <NSSystemDirectories.h>
#include <errno.h>
#include <limits.h>
#include <libkern/OSCacheControl.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

__attribute__((used, section("__DATA,__s32words"))) static int words[4] = {1, 2, 3, 4};
int a_global_word = 5;
__attribute__((noinline)) int a_global_function(int x) { return x * 3; }

static void folders(const char *title, NSSearchPathDirectory which, NSSearchPathDomainMask mask)
{
    char path[PATH_MAX];
    printf("%s:", title);
    NSSearchPathEnumerationState state = NSStartSearchPathEnumeration(which, mask);
    for (int k = 0; k < 20 && (state = NSGetNextSearchPathEnumeration(state, path)); ++k) printf(" %s", path);
    printf("\n");
}

int main(int argc, char **argv)
{
    unsigned char *code = mmap(0, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
    static const unsigned char returns[] = {0xb8, 1, 0, 0, 0, 0xc3};
    memcpy(code, returns, sizeof(returns));
    sys_icache_invalidate(code, sizeof(returns));
    int total = 0;
    for (int k = 1; k <= 200; ++k) {
        code[1] = (unsigned char)k;
        sys_icache_invalidate(code, sizeof(returns));
        total += ((int (*)(void))code)();
    }
    printf("made code %d\n", total);
    sys_dcache_flush(code, 64);
    errno = 0;
    printf("cache %d", sys_cache_control(kCacheFunctionPrepareForExecution, code, 64));
    printf(" %d", sys_cache_control(kCacheFunctionFlushDcache, code, 64));
    printf(" %d", sys_cache_control(99, code, 64));
    printf(" %d\n", errno);

    printf("system %d %d", NSVersionOfRunTimeLibrary("System") >> 16 > 100, NSVersionOfLinkTimeLibrary("System") > 0);
    printf(" %d %d\n", (int)NSVersionOfRunTimeLibrary("Nothing"), (int)NSVersionOfLinkTimeLibrary("Nothing"));
    printf("full names %d %d %d\n", (int)NSVersionOfRunTimeLibrary("libSystem.B.dylib") == -1, (int)NSVersionOfRunTimeLibrary("/usr/lib/libSystem.B.dylib") == -1,
           (int)NSVersionOfRunTimeLibrary("libSystem") == -1);
    printf("add library %d", NSAddLibrary("/usr/lib/libz.1.dylib"));
    printf(" %d", NSAddLibrary("/nonexistent/libnothing.dylib"));
    printf(" %d", NSAddLibraryWithSearching("/usr/lib/libz.1.dylib"));
    printf(" %d\n", NSVersionOfRunTimeLibrary("z") >= 0x10203);
    static const NSLinkEditErrorHandlers handlers;
    NSInstallLinkEditErrorHandlers(&handlers);

    unsigned long size = 0;
    char *data = getsectdatafromFramework("Nothing", "__TEXT", "__text", &size);
    printf("framework %d\n", data != 0);

    struct {
        struct mach_header_64 header;
        struct segment_command_64 text;
        struct section_64 sections[2];
        struct segment_command_64 empty;
    } image;
    memset(&image, 0, sizeof(image));
    image.header.magic = MH_MAGIC_64;
    image.header.ncmds = 2;
    image.header.sizeofcmds = sizeof(image) - sizeof(image.header);
    image.text.cmd = image.empty.cmd = LC_SEGMENT_64;
    image.text.cmdsize = sizeof(image.text) + sizeof(image.sections);
    image.empty.cmdsize = sizeof(image.empty);
    strcpy(image.text.segname, "__TEXT");
    image.text.nsects = 2;
    strcpy(image.sections[0].segname, "__TEXT"), strcpy(image.sections[0].sectname, "__text");
    strcpy(image.sections[1].segname, "__TEXT"), memcpy(image.sections[1].sectname, "__sixteen_chars_", 16);
    image.sections[1].addr = 0x12345678, image.sections[1].size = 0x100000005ull;
    uint64_t length = 9;
    char *at = getsectdatafromheader_64(&image.header, "__TEXT", "__sixteen_chars_", &length);
    printf("64-bit section %p %llx", at, length);
    printf(" %d %d\n", getsectbynamefromheader_64(&image.header, "__TEXT", "__text") == &image.sections[0],
           getsectbynamefromheader_64(&image.header, "__TEXT", "__none") == 0);
    at = getsectdatafromheader_64(&image.header, "__DATA", "__none", &length);
    printf("missing 64-bit section %p %llx\n", at, length);

    char self[PATH_MAX];
    uint32_t room = sizeof(self);
    _NSGetExecutablePath(self, &room);
    struct nlist list[5];
    memset(list, 0, sizeof(list));
    list[0].n_un.n_name = "_a_global_function";
    list[1].n_un.n_name = "_no_such_symbol";
    list[2].n_un.n_name = "_a_global_word";
    list[3].n_un.n_name = "_main";
    int missing = nlist(self, list);
    printf("nlist %d", missing);
    for (int k = 0; k < 4; ++k) printf(" [%d %d]", list[k].n_type & N_TYPE, list[k].n_value != 0);
    printf(" distance %d\n", (int)(list[0].n_value - list[3].n_value) == (int)((char *)a_global_function - (char *)main));
    printf("nlist without a file %d\n", nlist("/nonexistent/file", list));

    folders("applications", NSApplicationDirectory, NSAllDomainsMask);
    folders("library", NSLibraryDirectory, NSAllDomainsMask);
    folders("user library", NSLibraryDirectory, NSUserDomainMask);
    folders("support", NSApplicationSupportDirectory, NSUserDomainMask | NSLocalDomainMask);
    folders("caches", NSCachesDirectory, NSSystemDomainMask | NSLocalDomainMask);
    folders("documents", NSDocumentDirectory, NSAllDomainsMask);
    folders("desktop", NSDesktopDirectory, NSUserDomainMask);
    folders("users", NSUserDirectory, NSAllDomainsMask);
    folders("documentation", NSDocumentationDirectory, NSAllDomainsMask);
    folders("core services", NSCoreServiceDirectory, NSAllDomainsMask);
    folders("autosaved", NSAutosavedInformationDirectory, NSAllDomainsMask);
    folders("downloads", NSDownloadsDirectory, NSAllDomainsMask);
    folders("input methods", NSInputMethodsDirectory, NSAllDomainsMask);
    folders("media", NSMoviesDirectory, NSAllDomainsMask);
    folders("music", NSMusicDirectory, NSAllDomainsMask);
    folders("pictures", NSPicturesDirectory, NSAllDomainsMask);
    folders("printers", NSPrinterDescriptionDirectory, NSAllDomainsMask);
    folders("public", NSSharedPublicDirectory, NSAllDomainsMask);
    folders("panes", NSPreferencePanesDirectory, NSAllDomainsMask);
    folders("demos", NSDemoApplicationDirectory, NSAllDomainsMask);
    folders("developer", NSDeveloperApplicationDirectory, NSAllDomainsMask);
    folders("developer tools", NSDeveloperDirectory, NSAllDomainsMask);
    folders("admin", NSAdminApplicationDirectory, NSAllDomainsMask);
    folders("all applications", NSAllApplicationsDirectory, NSAllDomainsMask);
    folders("all libraries", NSAllLibrariesDirectory, NSAllDomainsMask);
    folders("unknown", 77, NSAllDomainsMask);
    printf("%d %d\n", words[0], a_global_word);
    return 0;
}
