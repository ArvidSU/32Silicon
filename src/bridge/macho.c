/* reading and turning round Mach-O files, code that a program makes itself, and the search path folders */
#include "bridge.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <libkern/OSByteOrder.h>
#include <limits.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* most take (struct *, byte order), the others (struct *, count, byte order) */
#define SWAPS(X) \
    X(dylib_command) X(dylib_module) X(dylib_module_64) X(dylib_reference) X(dylib_table_of_contents) X(dylinker_command) \
    X(dysymtab_command) X(fat_arch) X(fat_header) X(fvmfile_command) X(fvmlib_command) X(i386_exception_state) X(i386_float_state) \
    X(i386_thread_state) X(ident_command) X(indirect_symbols) X(load_command) X(mach_header) X(mach_header_64) X(nlist) X(nlist_64) \
    X(prebind_cksum_command) X(prebound_dylib_command) X(ranlib) X(relocation_info) X(routines_command) X(routines_command_64) \
    X(section) X(section_64) X(segment_command) X(segment_command_64) X(sub_client_command) X(sub_framework_command) \
    X(sub_library_command) X(sub_umbrella_command) X(symseg_command) X(symtab_command) X(thread_command) X(uuid_command) \
    X(x86_debug_state) X(x86_debug_state32) X(x86_debug_state64) X(x86_exception_state) X(x86_exception_state64) X(x86_float_state) \
    X(x86_float_state64) X(x86_state_hdr) X(x86_thread_state) X(x86_thread_state64)

#define SWAP(name) \
    BRIDGE(b_swap_##name) \
    { \
        static void (*host)(void *, uint32_t, uint32_t); \
        if (!host) *(void **)&host = dlsym(RTLD_DEFAULT, "swap_" #name); \
        if (host && A(c, 0)) host(AP(c, 0), A(c, 1), A(c, 2)); \
    }
SWAPS(SWAP)

static void swap_words(uint32_t at, uint32_t count)
{
    for (uint32_t k = 0; k < count; ++k) gw32(at + 4 * k, OSSwapInt32(gr32(at + 4 * k)));
}

BRIDGE(b_swap_ppc_thread_state_t) { swap_words(A(c, 0), 40); }
BRIDGE(b_swap_ppc_exception_state_t) { swap_words(A(c, 0), 8); }
BRIDGE(b_swap_ppc_float_state_t)
{
    for (uint32_t k = 0; k < 32; ++k) gw64(A(c, 0) + 8 * k, OSSwapInt64(gr64(A(c, 0) + 8 * k)));
    swap_words(A(c, 0) + 256, 2);
}

static uint32_t section_64(uint32_t header, const char *segment, const char *section)
{
    if (!header || gr32(header) != MH_MAGIC_64) return 0;
    uint32_t at = header + sizeof(struct mach_header_64);
    for (uint32_t k = 0; k < gr32(header + 16); ++k, at += gr32(at + 4)) {
        if (gr32(at) != LC_SEGMENT_64) continue;
        uint32_t s = at + sizeof(struct segment_command_64);
        for (uint32_t n = 0; n < gr32(at + 64); ++n, s += sizeof(struct section_64))
            if (!strncmp(g2h(s), section, 16) && !strncmp(g2h(s + 16), segment, 16)) return s;
    }
    return 0;
}

BRIDGE(b_getsectbynamefromheader_64) { R32(c, section_64(A(c, 0), AS(c, 1), AS(c, 2))); }

BRIDGE(b_getsectdatafromheader_64)
{
    uint32_t s = section_64(A(c, 0), AS(c, 1), AS(c, 2));
    gw64(A(c, 3), s ? gr32(s + 40) : 0);
    R32(c, s ? (uint32_t)gr64(s + 32) : 0);
}

static const uint8_t *i386_slice(const uint8_t *file, size_t *size)
{
    const struct fat_header *fat = (const void *)file;
    if (*size >= sizeof(*fat) && fat->magic == FAT_CIGAM) {
        const struct fat_arch *arch = (const void *)(fat + 1);
        uint32_t count = OSSwapInt32(fat->nfat_arch);
        for (uint32_t k = 0; k < count && (const uint8_t *)(arch + k + 1) <= file + *size; ++k) {
            uint32_t at = OSSwapInt32(arch[k].offset), length = OSSwapInt32(arch[k].size);
            if (OSSwapInt32(arch[k].cputype) != CPU_TYPE_I386 || at > *size || length > *size - at) continue;
            *size = length;
            return file + at;
        }
        return NULL;
    }
    return file;
}

BRIDGE(b_nlist)
{
    enum { NAME = 0, TYPE = 4, SECT = 5, DESC = 6, VALUE = 8, ENTRY = 12 };
    uint32_t list = A(c, 1), wanted = 0;
    int fd = open(AS(c, 0), O_RDONLY);
    struct stat st;
    uint8_t *file = fd >= 0 && !fstat(fd, &st) && st.st_size > 0 ? mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0) : MAP_FAILED;
    if (fd < 0) guest_set_errno(errno);
    if (fd >= 0) close(fd);
    size_t size = file == MAP_FAILED ? 0 : (size_t)st.st_size;
    const uint8_t *slice = size ? i386_slice(file, &size) : NULL;
    const struct mach_header *header = (const void *)slice;
    if (!slice || size < sizeof(*header) || header->magic != MH_MAGIC || header->sizeofcmds > size - sizeof(*header)) {
        if (file != MAP_FAILED) munmap(file, (size_t)st.st_size);
        R32(c, (uint32_t)-1);
        return;
    }
    for (uint32_t e = list; gr32(e + NAME) && gr8(gr32(e + NAME)); e += ENTRY, ++wanted) {
        memset(g2h(e + TYPE), 0, 4);
        gw32(e + VALUE, 0);
    }
    const uint8_t *command = (const uint8_t *)(header + 1), *end = command + header->sizeofcmds;
    for (uint32_t k = 0; k < header->ncmds && command + 8 <= end; ++k, command += ((const struct load_command *)command)->cmdsize) {
        const struct symtab_command *symbols = (const void *)command;
        if (symbols->cmd != LC_SYMTAB) continue;
        if (symbols->symoff > size || symbols->nsyms > (size - symbols->symoff) / 12 || symbols->stroff > size || symbols->strsize > size - symbols->stroff) break;
        for (uint32_t n = 0; n < symbols->nsyms; ++n) {
            uint32_t s[3];
            memcpy(s, slice + symbols->symoff + 12 * n, 12);
            if ((s[1] & 0xff) & N_STAB || s[0] >= symbols->strsize) continue;
            const char *name = (const char *)slice + symbols->stroff + s[0];
            for (uint32_t e = list; gr32(e + NAME) && gr8(gr32(e + NAME)); e += ENTRY) {
                if (gr8(e + TYPE) || strncmp(name, g2h(gr32(e + NAME)), symbols->strsize - s[0])) continue;
                gw32(e + TYPE, s[1]);
                gw32(e + VALUE, s[2]);
                --wanted;
            }
        }
        break;
    }
    munmap(file, (size_t)st.st_size);
    R32(c, wanted);
}

BRIDGE(b_sys_icache_invalidate) { cpu_flush_code(A(c, 0), A(c, 1)); }
BRIDGE(b_sys_dcache_flush) { (void)c; }

BRIDGE(b_sys_cache_control)
{
    if (A(c, 0) == 1) cpu_flush_code(A(c, 1), A(c, 2));
    R32(c, A(c, 0) == 1 || A(c, 0) == 2 ? 0 : ENOTSUP);
}

/* the folders of each search path directory for the user, local, network and system domains */
static const struct folder {
    uint16_t which;
    uint8_t domains;
    const char *path;
} folders[] = {
    {1, 7, "/Applications"}, {2, 7, "/Applications/Demos"}, {3, 7, "/Developer/Applications"}, {4, 7, "/Applications/Utilities"},
    {5, 15, "/Library"}, {6, 7, "/Developer"}, {7, 6, "/Users"}, {8, 15, "/Library/Documentation"}, {9, 1, "/Documents"},
    {10, 8, "/Library/CoreServices"}, {11, 1, "/Library/Autosave Information"}, {12, 1, "/Desktop"}, {13, 11, "/Library/Caches"},
    {14, 15, "/Library/Application Support"}, {15, 1, "/Downloads"}, {16, 15, "/Library/Input Methods"}, {17, 1, "/Movies"}, {18, 1, "/Music"},
    {19, 1, "/Pictures"}, {20, 8, "/Library/Printers/PPDs"}, {21, 1, "/Public"}, {22, 11, "/Library/PreferencePanes"},
    {100, 7, "/Applications"}, {100, 7, "/Applications/Utilities"}, {100, 7, "/Developer/Applications"}, {100, 7, "/Applications/Demos"},
    {101, 15, "/Library"}, {101, 7, "/Developer"}, {101, 8, "//Developer"},
};
enum { FOLDERS = sizeof(folders) / sizeof(folders[0]) };

/* the state: the directory in bits 0 to 7, the domains left in 8 to 11, what is next in the first of them in 16 to 23 */
BRIDGE(b_NSStartSearchPathEnumeration) { R32(c, 1u << 31 | (A(c, 1) & 15) << 8 | (A(c, 0) < 256 ? A(c, 0) : 255)); }

BRIDGE(b_NSGetNextSearchPathEnumeration)
{
    static const char *const roots[] = {"~", "", "/Network", "/System"};
    uint32_t state = A(c, 0), which = state & 255, domains = state >> 8 & 15, next = state >> 16 & 255;
    for (unsigned domain = 0; domain < 4; ++domain) {
        if (!(domains & 1u << domain)) continue;
        for (; next < FOLDERS; ++next) {
            if (folders[next].which != which || !(folders[next].domains & 1u << domain)) continue;
            const char *path = folders[next].path;
            snprintf(AP(c, 1), PATH_MAX, "%s%s", path[1] == '/' ? "" : roots[domain], path[1] == '/' ? path + 1 : path);
            R32(c, 1u << 31 | (next + 1) << 16 | domains << 8 | which);
            return;
        }
        domains &= ~(1u << domain);
        next = 0;
    }
    R32(c, 0);
}

static const struct bridge_def defs[] = {
#define D(name) BFN("_" #name, b_##name)
#define DS(name) D(swap_##name),
    SWAPS(DS) D(swap_ppc_exception_state_t), D(swap_ppc_float_state_t), D(swap_ppc_thread_state_t), D(getsectbynamefromheader_64),
    D(getsectdatafromheader_64), D(nlist), D(sys_icache_invalidate), D(sys_dcache_flush), D(sys_cache_control), D(NSStartSearchPathEnumeration),
    D(NSGetNextSearchPathEnumeration),
};

void bridge_macho_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
