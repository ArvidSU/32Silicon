// sdk: 10.6
#include <architecture/byte_order.h>
#include <execinfo.h>
#include <libproc.h>
#include <mach-o/arch.h>
#include <mach-o/dyld.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <mach-o/ranlib.h>
#include <mach-o/reloc.h>
#include <mach-o/swap.h>
#include <mach/clock.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <servers/bootstrap.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

/* every structure is filled with 1, 2, 3 ...: what comes back shows which fields a function turns round */
static unsigned char bytes[2048];
static void fill(void) { for (unsigned k = 0; k < sizeof(bytes); ++k) bytes[k] = (unsigned char)(k + 1); }
static void sum(const char *name, unsigned size)
{
    unsigned h = 2166136261u, past = 0;
    for (unsigned k = 0; k < size; ++k) h = (h ^ bytes[k]) * 16777619u;
    for (unsigned k = size; k < size + 64; ++k) past += bytes[k] != (unsigned char)(k + 1);
    printf("%s %u %08x %02x%02x%02x%02x past %u\n", name, size, h, bytes[0], bytes[1], bytes[2], bytes[3], past);
}
#define ONE(function, type) fill(); function((type *)bytes, NX_LittleEndian); sum(#function, sizeof(type));
#define MANY(function, type) fill(); function((type *)bytes, 3, NX_LittleEndian); sum(#function, 3 * sizeof(type));

static void swaps(void)
{
    ONE(swap_fat_header, struct fat_header) MANY(swap_fat_arch, struct fat_arch) ONE(swap_mach_header, struct mach_header) ONE(swap_mach_header_64, struct mach_header_64) ONE(swap_load_command, struct load_command)
    ONE(swap_segment_command, struct segment_command) ONE(swap_segment_command_64, struct segment_command_64) MANY(swap_section, struct section) MANY(swap_section_64, struct section_64) ONE(swap_symtab_command, struct symtab_command)
    ONE(swap_dysymtab_command, struct dysymtab_command) ONE(swap_symseg_command, struct symseg_command) ONE(swap_fvmlib_command, struct fvmlib_command) ONE(swap_dylib_command, struct dylib_command) ONE(swap_sub_framework_command, struct sub_framework_command)
    ONE(swap_sub_umbrella_command, struct sub_umbrella_command) ONE(swap_sub_library_command, struct sub_library_command) ONE(swap_sub_client_command, struct sub_client_command) ONE(swap_prebound_dylib_command, struct prebound_dylib_command)
    ONE(swap_dylinker_command, struct dylinker_command) ONE(swap_fvmfile_command, struct fvmfile_command) ONE(swap_thread_command, struct thread_command) ONE(swap_ident_command, struct ident_command) ONE(swap_routines_command, struct routines_command)
    ONE(swap_routines_command_64, struct routines_command_64) ONE(swap_prebind_cksum_command, struct prebind_cksum_command) ONE(swap_uuid_command, struct uuid_command)
    MANY(swap_nlist, struct nlist) MANY(swap_nlist_64, struct nlist_64) MANY(swap_ranlib, struct ranlib) MANY(swap_relocation_info, struct relocation_info) MANY(swap_indirect_symbols, uint32_t) MANY(swap_dylib_reference, struct dylib_reference)
    MANY(swap_dylib_module, struct dylib_module) MANY(swap_dylib_module_64, struct dylib_module_64) MANY(swap_dylib_table_of_contents, struct dylib_table_of_contents)
}

static int counter;
static void *spin(void *arg) { for (;;) { ++*(volatile int *)arg; usleep(1000); } }

static void memory(void)
{
    mach_port_t me = mach_task_self();
    mach_vm_address_t a = 0, b = 0;
    mach_vm_size_t size = 0;
    vm_prot_t now = 0, max = 0;
    int r = mach_vm_allocate(me, &a, 32768, VM_FLAGS_ANYWHERE);
    strcpy((char *)(uintptr_t)a, "in the first page");
    printf("mach_vm allocate %d", r);
    r = mach_vm_remap(me, &b, 32768, 0, VM_FLAGS_ANYWHERE, me, a, FALSE, &now, &max, VM_INHERIT_NONE);
    printf(" remap %d %s", r, r ? "" : (char *)(uintptr_t)b);
    strcpy((char *)(uintptr_t)a, "changed");
    printf(" shared %d", !r && !strcmp((char *)(uintptr_t)b, "changed"));
    vm_offset_t data = 0;
    mach_msg_type_number_t count = 0;
    r = mach_vm_read(me, a, 16384, &data, &count);
    printf(" read %d %u %s", r, count, r ? "" : (char *)data);
    r = mach_vm_write(me, a + 16384, data, count);
    printf(" write %d %s", r, (char *)(uintptr_t)a + 16384);
    r = mach_vm_protect(me, a, 16384, FALSE, VM_PROT_READ);
    mach_vm_address_t at = a;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t n = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object;
    int s = mach_vm_region(me, &at, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &n, &object);
    printf(" protect %d region %d at %d protection %d\n", r, s, at == a, info.protection);
    vm_address_t old = (vm_address_t)a;
    vm_size_t old_size;
    n = VM_REGION_BASIC_INFO_COUNT_64;
    r = vm_region_64(me, &old, &old_size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &n, &object);
    printf("vm_region_64 %d %d protection %d", r, old == a, info.protection);
    natural_t depth = 0;
    vm_region_submap_info_data_64_t deep;
    n = VM_REGION_SUBMAP_INFO_COUNT_64;
    at = a;
    r = mach_vm_region_recurse(me, &at, &size, &depth, (vm_region_recurse_info_t)&deep, &n);
    printf(" recurse %d %d protection %d", r, at == a, deep.protection);
    memory_object_size_t length = 32768;
    mach_port_t entry = 0;
    r = mach_make_memory_entry_64(me, &length, b, VM_PROT_READ, &entry, MACH_PORT_NULL);
    mach_vm_address_t c = 0;
    s = mach_vm_map(me, &c, 32768, 0, VM_FLAGS_ANYWHERE, entry, 0, FALSE, VM_PROT_READ, VM_PROT_READ, VM_INHERIT_NONE);
    printf(" entry %d map %d %s", r, s, s ? "" : (char *)(uintptr_t)c);
    r = mach_vm_read_overwrite(me, b, 8, (mach_vm_address_t)(uintptr_t)&bytes, &size);
    printf(" overwrite %d %d %.7s", r, (int)size, r ? "" : (char *)bytes);
    mach_vm_read_entry_t list = {{b, 8}, {b + 16384, 8}};
    r = mach_vm_read_list(me, list, 2);
    printf(" list %d %d\n", r, !r && list[0].address != b);
    int state = VM_PURGABLE_VOLATILE;
    a = 0;
    r = vm_allocate(me, &old, 4096, VM_FLAGS_ANYWHERE | VM_FLAGS_PURGABLE);
    s = vm_purgable_control(me, old, VM_PURGABLE_SET_STATE, &state);
    printf("purgable %d %d was %d", r, s, state);
    state = VM_PURGABLE_NONVOLATILE;
    s = mach_vm_purgable_control(me, old, VM_PURGABLE_SET_STATE, &state);
    printf(" emptied %d %d", s, state == VM_PURGABLE_EMPTY);
    int page = 0, references = 0;
    static char touched[8192];
    touched[4096] = 1;
    r = vm_map_page_query(me, (vm_address_t)touched + 4096, &page, &references);
    printf(" page %d %d", r, (page & VM_PAGE_QUERY_PAGE_PRESENT) != 0);
    r = mach_vm_page_query(me, (mach_vm_address_t)(uintptr_t)touched + 4096, &page, &references);
    printf(" %d %d\n", r, (page & VM_PAGE_QUERY_PAGE_PRESENT) != 0);
    printf("inherit %d behaviour %d wire", mach_vm_inherit(me, b, 16384, VM_INHERIT_COPY), mach_vm_behavior_set(me, b, 16384, VM_BEHAVIOR_SEQUENTIAL));
    printf(" copy %d %s msync %d\n", mach_vm_copy(me, b, 16384, b + 16384), (char *)(uintptr_t)b + 16384, mach_vm_msync(me, b, 16384, VM_SYNC_SYNCHRONOUS));
}

static void ports(void)
{
    mach_port_t me = mach_task_self(), p = 0, set = 0, named = 0x4243;
    printf("task port %d", me == mach_task_self_ && me != 0);
    int r = mach_port_allocate(me, MACH_PORT_RIGHT_RECEIVE, &p);
    mach_port_urefs_t references = 99;
    int s = mach_port_get_refs(me, p, MACH_PORT_RIGHT_RECEIVE, &references);
    printf(" allocate %d refs %d %u", r, s, references);
    mach_port_limits_t limits = {9};
    r = mach_port_set_attributes(me, p, MACH_PORT_LIMITS_INFO, (mach_port_info_t)&limits, MACH_PORT_LIMITS_INFO_COUNT);
    mach_port_status_t status;
    mach_msg_type_number_t n = MACH_PORT_RECEIVE_STATUS_COUNT;
    s = mach_port_get_attributes(me, p, MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&status, &n);
    printf(" limit %d %d %u send rights %d", r, s, status.mps_qlimit, status.mps_srights);
    mach_port_insert_right(me, p, p, MACH_MSG_TYPE_MAKE_SEND);
    s = mach_port_get_srights(me, p, &references);
    printf(" now %d %u\n", s, references);
    r = mach_port_allocate(me, MACH_PORT_RIGHT_PORT_SET, &set);
    r += mach_port_insert_member(me, p, set);
    mach_port_name_array_t members;
    n = 0;
    s = mach_port_get_set_status(me, set, &members, &n);
    printf("set %d %d holds %u %d", r, s, n, n && members[0] == p);
    r = mach_port_extract_member(me, p, set);
    s = mach_port_move_member(me, p, set);
    printf(" extract %d move %d", r, s);
    r = mach_port_allocate_name(me, MACH_PORT_RIGHT_RECEIVE, named);
    printf(" named %d", r);
    r = mach_port_set_seqno(me, p, 5);
    s = mach_port_set_mscount(me, p, 3);
    printf(" seqno %d mscount %d", r, s);
    mach_port_t before = 1;
    mach_port_t other = 0;
    mach_port_allocate(me, MACH_PORT_RIGHT_RECEIVE, &other);
    r = mach_port_request_notification(me, p, MACH_NOTIFY_PORT_DESTROYED, 0, other, MACH_MSG_TYPE_MAKE_SEND_ONCE, &before);
    printf(" notification %d %u", r, before);
    r = mach_port_destroy(me, set);
    s = mach_port_get_refs(me, set, MACH_PORT_RIGHT_PORT_SET, &references);
    printf(" destroy %d then %d\n", r, s);
    mach_port_t reply = mig_get_reply_port();
    printf("reply port %d", reply != 0);
    mig_put_reply_port(reply);
    mig_dealloc_reply_port(reply);
    char text[8];
    printf(" strncpy %d %s", mig_strncpy(text, "too long for it", 8), text);
    printf(" errors: %s; %s; %s\n", mach_error_string(KERN_INVALID_ARGUMENT), mach_error_string(MACH_SEND_INVALID_DEST), mach_error_string(0x7777));
    mach_port_t service = 0;
    r = bootstrap_look_up(bootstrap_port, "org.example.nothing", &service);
    printf("look up %d %s\n", r, bootstrap_strerror(r));
}

static void threads_and_tasks(void)
{
    mach_port_t me = mach_task_self();
    semaphore_t s;
    semaphore_create(me, &s, SYNC_POLICY_FIFO, 0);
    printf("semaphore signal all %d thread %d", semaphore_signal_all(s), semaphore_signal_thread(s, MACH_PORT_NULL));
    mach_timespec_t none = {0, 0};
    printf(" wait %d %d", semaphore_timedwait(s, none), semaphore_timedwait(s, none));
    printf(" suspend %d resume %d\n", 0, task_resume(me));
    pthread_t t;
    pthread_create(&t, NULL, spin, &counter);
    thread_t thread = pthread_mach_thread_np(t);
    usleep(20000);
    int r = thread_suspend(thread);
    usleep(5000);
    int before = counter;
    usleep(10000);
    printf("suspended %d moved %d", r, counter - before);
    i386_thread_state_t state;
    mach_msg_type_number_t n = i386_THREAD_STATE_COUNT;
    r = thread_get_state(thread, i386_THREAD_STATE, (thread_state_t)&state, &n);
    printf(" state %d %u stack %d", r, n, state.__esp != 0);
    r = thread_abort_safely(thread);
    thread_resume(thread);
    usleep(20000);
    printf(" resumed %d\n", counter > before);
    thread_precedence_policy_data_t policy = {-1};
    boolean_t standard = 0;
    n = THREAD_PRECEDENCE_POLICY_COUNT;
    r = thread_policy_get(thread, THREAD_PRECEDENCE_POLICY, (thread_policy_t)&policy, &n, &standard);
    printf("precedence %d %d", r, policy.importance);
    task_category_policy_data_t role = {TASK_FOREGROUND_APPLICATION};
    r = task_policy_set(me, TASK_CATEGORY_POLICY, (task_policy_t)&role, TASK_CATEGORY_POLICY_COUNT);
    printf(" role %d", r);
    mach_port_t ports[4];
    exception_mask_t masks[EXC_TYPES_COUNT];
    mach_port_t handlers[EXC_TYPES_COUNT];
    exception_behavior_t behaviours[EXC_TYPES_COUNT];
    thread_state_flavor_t flavours[EXC_TYPES_COUNT];
    n = EXC_TYPES_COUNT;
    r = thread_get_exception_ports(thread, EXC_MASK_BAD_ACCESS, masks, &n, handlers, behaviours, flavours);
    printf(" exception ports %d", r);
    mach_port_t special = 0;
    r = thread_get_special_port(thread, THREAD_KERNEL_PORT, &special);
    printf(" special %d %d", r, special != 0);
    mach_port_array_t registered;
    n = 0;
    r = mach_ports_lookup(me, &registered, &n);
    printf(" registered %d %u\n", r, n);
    clock_serv_t clock;
    host_get_clock_service(mach_host_self(), SYSTEM_CLOCK, &clock);
    int resolution = 0;
    n = 1;
    r = clock_get_attributes(clock, CLOCK_GET_TIME_RES, (clock_attr_t)&resolution, &n);
    printf("clock %d %u resolution %d", r, n, resolution > 0);
    printf(" switch %d %d\n", swtch() >= 0, swtch_pri(0) >= 0);
}

static void processes(void)
{
    char path[PROC_PIDPATHINFO_MAXSIZE] = "";
    int n = proc_pidpath(getpid(), path, sizeof(path));
    printf("pidpath %d", n > 0 && strstr(path, "c_macho_rest") != NULL);
    pid_t all[4096];
    n = proc_listpids(PROC_ALL_PIDS, 0, all, sizeof(all));
    int mine = 0;
    for (int k = 0; k < n / (int)sizeof(pid_t); ++k) mine += all[k] == getpid();
    printf(" listed %d", mine);
    struct proc_bsdinfo info;
    n = proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, &info, sizeof(info));
    printf(" info %d %d parent %d", n == sizeof(info), (int)info.pbi_pid == getpid(), (int)info.pbi_ppid == getppid());
    struct proc_taskinfo task;
    n = proc_pidinfo(getpid(), PROC_PIDTASKINFO, 0, &task, sizeof(task));
    printf(" task %d %d", n == sizeof(task), task.pti_threadnum > 0);
    int major = 0, minor = 0;
    printf(" version %d\n", proc_libversion(&major, &minor));
    void *frames[8];
    n = backtrace(frames, 8);
    int fds[2];
    pipe(fds);
    backtrace_symbols_fd(frames, 1, fds[1]);
    char text[256] = "";
    read(fds[0], text, 255);
    printf("backtrace %d %d\n", n > 1, strstr(text, "processes") != NULL);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    swaps();
    memory();
    ports();
    threads_and_tasks();
    processes();
    return 0;
}
