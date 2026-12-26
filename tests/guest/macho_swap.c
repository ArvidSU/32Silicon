// sdk: 10.6
// every swap function of mach-o/swap.h: which bytes change places
#include <architecture/byte_order.h>
#include <mach-o/fat.h>
#include <mach-o/i386/swap.h>
#include <mach-o/ppc/swap.h>
#include <mach-o/ranlib.h>
#include <mach-o/swap.h>
#include <stdio.h>
#include <string.h>

static union {
    unsigned char b[2048];
    double align;
} data;

static void fill(int size)
{
    for (int k = 0; k < (int)sizeof(data.b); ++k) data.b[k] = k < size ? (unsigned char)(k * 37 + (k >> 8) + 11) : 0xee;
}

static int same(int at, int n, int reversed)
{
    for (int k = 0; k < n; ++k) {
        int from = reversed ? at + n - 1 - k : at + k;
        if (data.b[at + k] != (unsigned char)(from * 37 + (from >> 8) + 11)) return 0;
    }
    return 1;
}

static void show(const char *name, int size)
{
    printf("%s %d:", name, size);
    int last = 0, count = 0;
    for (int at = 0; at <= size;) {
        int kind = 0;
        if (at < size) {
            if (at + 8 <= size && same(at, 8, 1)) kind = 8;
            else if (at + 4 <= size && same(at, 4, 1)) kind = 4;
            else if (at + 2 <= size && same(at, 2, 1)) kind = 2;
            else if (same(at, 1, 0)) kind = 1;
            else kind = -1;
        }
        if (kind != last || kind == -1) {
            if (count) printf(" %dx%d", count, last);
            count = 0;
        }
        if (at == size) break;
        if (kind == -1) {
            printf(" [%02x at %d]", data.b[at], at);
            ++at;
        } else {
            ++count;
            at += kind;
        }
        last = kind;
    }
    int past = 0;
    for (int k = size; k < (int)sizeof(data.b); ++k) past += data.b[k] != 0xee;
    printf(past ? " and %d after\n" : "\n", past);
}

#define TWO(name, type) fill(sizeof(type)), swap_##name((void *)data.b, NX_BigEndian), show(#name, sizeof(type));
#define THREE(name, type) fill(2 * sizeof(type)), swap_##name((void *)data.b, 2, NX_BigEndian), show(#name, 2 * sizeof(type));
#define TAGGED(name, type, kind, words) \
    for (int k = 0; k < 2; ++k) { \
        fill(sizeof(type)); \
        x86_state_hdr_t *h = (void *)data.b; \
        h->flavor = k ? NXSwapInt(kind) : kind, h->count = k ? NXSwapInt(words) : words; \
        swap_##name((void *)data.b, k ? NX_LittleEndian : NX_BigEndian); \
        printf("%d %d ", (int)(k ? h->flavor : NXSwapInt(h->flavor)) == kind, (int)(k ? h->count : NXSwapInt(h->count)) == (int)words); \
        for (int n = 0; n < 8; ++n) data.b[n] = (unsigned char)(n * 37 + 11); \
        show(#name " " #kind, sizeof(type)); \
    }

int main(void)
{
    TWO(fat_header, struct fat_header)
    TWO(mach_header, struct mach_header)
    TWO(mach_header_64, struct mach_header_64)
    TWO(load_command, struct load_command)
    TWO(segment_command, struct segment_command)
    TWO(segment_command_64, struct segment_command_64)
    TWO(symtab_command, struct symtab_command)
    TWO(dysymtab_command, struct dysymtab_command)
    TWO(symseg_command, struct symseg_command)
    TWO(fvmlib_command, struct fvmlib_command)
    TWO(dylib_command, struct dylib_command)
    TWO(sub_framework_command, struct sub_framework_command)
    TWO(sub_umbrella_command, struct sub_umbrella_command)
    TWO(sub_library_command, struct sub_library_command)
    TWO(sub_client_command, struct sub_client_command)
    TWO(prebound_dylib_command, struct prebound_dylib_command)
    TWO(dylinker_command, struct dylinker_command)
    TWO(fvmfile_command, struct fvmfile_command)
    TWO(thread_command, struct thread_command)
    TWO(ident_command, struct ident_command)
    TWO(routines_command, struct routines_command)
    TWO(routines_command_64, struct routines_command_64)
    TWO(prebind_cksum_command, struct prebind_cksum_command)
    TWO(uuid_command, struct uuid_command)
    struct dylib_command command = {LC_LOAD_DYLIB, 24};
    swap_dylib_command(&command, NX_LittleEndian);
    printf("little %08x %08x\n", command.cmd, command.cmdsize);
    THREE(fat_arch, struct fat_arch)
    THREE(section, struct section)
    THREE(section_64, struct section_64)
    THREE(nlist, struct nlist)
    THREE(nlist_64, struct nlist_64)
    THREE(ranlib, struct ranlib)
    THREE(relocation_info, struct relocation_info)
    THREE(indirect_symbols, uint32_t)
    THREE(dylib_reference, struct dylib_reference)
    THREE(dylib_module, struct dylib_module)
    THREE(dylib_module_64, struct dylib_module_64)
    THREE(dylib_table_of_contents, struct dylib_table_of_contents)
    TWO(i386_thread_state, i386_thread_state_t)
    TWO(i386_float_state, i386_float_state_t)
    TWO(i386_exception_state, i386_exception_state_t)
    TWO(x86_thread_state64, x86_thread_state64_t)
    TWO(x86_state_hdr, x86_state_hdr_t)
    TWO(x86_float_state64, x86_float_state64_t)
    TWO(x86_exception_state64, x86_exception_state64_t)
    TWO(x86_debug_state32, x86_debug_state32_t)
    TWO(x86_debug_state64, x86_debug_state64_t)
    TWO(ppc_thread_state_t, ppc_thread_state_t)
    TWO(ppc_float_state_t, ppc_float_state_t)
    TWO(ppc_exception_state_t, ppc_exception_state_t)
    TAGGED(x86_thread_state, x86_thread_state_t, x86_THREAD_STATE32, x86_THREAD_STATE32_COUNT)
    TAGGED(x86_thread_state, x86_thread_state_t, x86_THREAD_STATE64, x86_THREAD_STATE64_COUNT)
    TAGGED(x86_float_state, x86_float_state_t, x86_FLOAT_STATE32, x86_FLOAT_STATE32_COUNT)
    TAGGED(x86_float_state, x86_float_state_t, x86_FLOAT_STATE64, x86_FLOAT_STATE64_COUNT)
    TAGGED(x86_exception_state, x86_exception_state_t, x86_EXCEPTION_STATE32, x86_EXCEPTION_STATE32_COUNT)
    TAGGED(x86_exception_state, x86_exception_state_t, x86_EXCEPTION_STATE64, x86_EXCEPTION_STATE64_COUNT)
    TAGGED(x86_debug_state, x86_debug_state_t, x86_DEBUG_STATE32, x86_DEBUG_STATE32_COUNT)
    TAGGED(x86_debug_state, x86_debug_state_t, x86_DEBUG_STATE64, x86_DEBUG_STATE64_COUNT)
    fill(64);
    swap_nlist((void *)data.b, 0, NX_BigEndian);
    show("none", 64);
    return 0;
}
