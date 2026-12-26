// sdk: 10.6
#include <mach/clock.h>
extern kern_return_t host_get_io_master(host_t, mach_port_t *);
#include <mach/mach.h>
#include <mach/mach_error.h>
#include <mach/mig_errors.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct small_message {
    mach_msg_header_t header;
    int value;
};

struct received {
    mach_msg_header_t header;
    int value;
    mach_msg_trailer_t trailer;
};

static int served;

static boolean_t demux(mach_msg_header_t *request, mach_msg_header_t *reply)
{
    mig_reply_setup(request, reply);
    served = ((struct small_message *)request)->value;
    ((mig_reply_error_t *)reply)->RetCode = MIG_NO_REPLY;
    return TRUE;
}

static semaphore_t parked;

static void *park(void *unused)
{
    semaphore_wait(parked);
    return NULL;
}

int main(void)
{
    vm_size_t page = 0;
    printf("_host_page_size: %d %lu\n", _host_page_size(mach_host_self(), &page), (unsigned long)page);

    host_basic_info_data_t basic;
    mach_msg_type_number_t count = HOST_BASIC_INFO_COUNT;
    kern_return_t r = host_info(mach_host_self(), HOST_BASIC_INFO, (host_info_t)&basic, &count);
    printf("host_info: %d count %u cpus %d type %d\n", r, count, basic.max_cpus > 0, basic.cpu_type);

    vm_statistics64_data_t vm;
    count = HOST_VM_INFO64_COUNT;
    r = host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm, &count);
    printf("host_statistics64: %d count %u free %d\n", r, count, vm.free_count > 0);

    natural_t cpus = 0;
    processor_info_array_t load = NULL;
    mach_msg_type_number_t load_count = 0;
    r = host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &cpus, &load, &load_count);
    printf("host_processor_info: %d cpus %d count matches %d\n", r, cpus > 0, load_count == cpus * CPU_STATE_MAX);
    printf("vm_deallocate info: %d\n", vm_deallocate(mach_task_self(), (vm_address_t)load, load_count * sizeof(int)));

    mach_port_t io = MACH_PORT_NULL;
    printf("host_get_io_master: %d %d\n", host_get_io_master(mach_host_self(), &io), io != MACH_PORT_NULL);

    printf("mach_error_type: %s\n", mach_error_type(KERN_INVALID_ARGUMENT));
    char *name = NULL, *subname = NULL;
    slot_name(CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL, &name, &subname);
    printf("slot_name: %s %s\n", name ? name : "(null)", subname ? subname : "(null)");

    mach_port_t port = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
    mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
    mach_port_name_array_t names = NULL;
    mach_port_type_array_t types = NULL;
    mach_msg_type_number_t name_count = 0, type_count = 0;
    r = mach_port_names(mach_task_self(), &names, &name_count, &types, &type_count);
    int found = 0;
    for (unsigned k = 0; k < name_count; ++k) found |= names[k] == port && (types[k] & MACH_PORT_TYPE_RECEIVE);
    printf("mach_port_names: %d found %d counts %d\n", r, found, name_count == type_count);
    vm_deallocate(mach_task_self(), (vm_address_t)names, name_count * sizeof(*names));
    vm_deallocate(mach_task_self(), (vm_address_t)types, type_count * sizeof(*types));

    printf("mach_port_set_context: %d\n", mach_port_set_context(mach_task_self(), port, 0x12345678));
    mach_vm_address_t context = 0;
    printf("mach_port_get_context: %d %llx\n", mach_port_get_context(mach_task_self(), port, &context),
           (unsigned long long)context);

    struct small_message out;
    memset(&out, 0, sizeof(out));
    out.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    out.header.msgh_size = sizeof(out);
    out.header.msgh_remote_port = port;
    out.header.msgh_id = 4242;
    out.value = 31;
    printf("mach_msg_send: %d\n", mach_msg_send(&out.header));
    struct received in;
    memset(&in, 0, sizeof(in));
    in.header.msgh_size = sizeof(in);
    in.header.msgh_local_port = port;
    printf("mach_msg_receive: %d id %d value %d\n", mach_msg_receive(&in.header), in.header.msgh_id, in.value);

    out.value = 77;
    struct received overwrite;
    memset(&overwrite, 0, sizeof(overwrite));
    r = mach_msg_overwrite(&out.header, MACH_SEND_MSG | MACH_RCV_MSG, sizeof(out), sizeof(overwrite), port,
                           MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL, &overwrite.header, sizeof(overwrite));
    printf("mach_msg_overwrite: %d value %d\n", r, overwrite.value);

    out.value = 99;
    mach_msg_send(&out.header);
    printf("mach_msg_server_once: %d served %d\n", mach_msg_server_once(demux, sizeof(struct small_message), port, 0),
           served);

    mig_reply_error_t reply;
    memset(&reply, 0, sizeof(reply));
    mig_reply_setup(&out.header, &reply.Head);
    printf("mig_reply_setup: id %d size %u retcode %d\n", reply.Head.msgh_id, reply.Head.msgh_size, reply.RetCode);

    vm_address_t scratch = 0;
    mig_allocate(&scratch, 10000);
    printf("mig_allocate: %d\n", scratch != 0 && (scratch & 4095) == 0);
    memset((void *)scratch, 0x5a, 10000);
    mig_deallocate(scratch, 10000);

    vm_address_t buffer = 0;
    vm_allocate(mach_task_self(), &buffer, 8192, VM_FLAGS_ANYWHERE);
    strcpy((char *)buffer, "mach memory");
    vm_offset_t copied = 0;
    mach_msg_type_number_t copied_size = 0;
    r = vm_read(mach_task_self(), buffer, 64, &copied, &copied_size);
    printf("vm_read: %d %u %s\n", r, copied_size, (char *)copied);
    printf("vm_write: %d\n", vm_write(mach_task_self(), buffer + 100, copied, 12));
    printf("written: %s\n", (char *)buffer + 100);
    printf("vm_copy: %d\n", vm_copy(mach_task_self(), buffer, 12, buffer + 200));
    char back[16] = {0};
    vm_size_t outsize = 0;
    printf("vm_read_overwrite: %d %lu %s\n",
           vm_read_overwrite(mach_task_self(), buffer + 200, 12, (vm_address_t)back, &outsize), (unsigned long)outsize,
           back);
    vm_read_entry_t entries;
    memset(entries, 0, sizeof(entries));
    entries[0].address = buffer;
    entries[0].size = 5;
    printf("vm_read_list: %d %.5s\n", vm_read_list(mach_task_self(), entries, 1), (char *)entries[0].address);
    printf("vm_read bad: %d\n", vm_read(mach_task_self(), 16, 16, &copied, &copied_size));
    printf("vm_inherit: %d\n", vm_inherit(mach_task_self(), buffer, 8192, VM_INHERIT_COPY));
    printf("vm_behavior_set: %d\n", vm_behavior_set(mach_task_self(), buffer, 8192, VM_BEHAVIOR_SEQUENTIAL));
    printf("vm_msync: %d\n", vm_msync(mach_task_self(), buffer, 8192, VM_SYNC_ASYNCHRONOUS));
    vm_address_t region = buffer;
    vm_size_t region_size = 0;
    natural_t depth = 0;
    vm_region_submap_info_data_64_t info;
    count = VM_REGION_SUBMAP_INFO_COUNT_64;
    r = vm_region_recurse_64(mach_task_self(), &region, &region_size, &depth, (vm_region_recurse_info_t)&info, &count);
    printf("vm_region_recurse_64: %d count %u start %d prot %d\n", r, count, region <= buffer,
           info.protection & VM_PROT_ALL);
    vm_address_t remapped = 0;
    vm_prot_t cur = 0, max = 0;
    r = vm_remap(mach_task_self(), &remapped, 4096, 0, VM_FLAGS_ANYWHERE, mach_task_self(), buffer, TRUE, &cur, &max,
                 VM_INHERIT_DEFAULT);
    printf("vm_remap copy: %d %s\n", r, r == KERN_SUCCESS ? (char *)remapped : "-");
    vm_address_t mapped = 0;
    r = vm_map(mach_task_self(), &mapped, 65536, 0, VM_FLAGS_ANYWHERE, MACH_PORT_NULL, 0, FALSE, VM_PROT_DEFAULT,
               VM_PROT_ALL, VM_INHERIT_DEFAULT);
    printf("vm_map: %d %d\n", r, mapped != 0);
    if (mapped) ((char *)mapped)[65535] = 1;

    mach_port_t entry = MACH_PORT_NULL;
    vm_size_t entry_size = 8192;
    r = mach_make_memory_entry(mach_task_self(), &entry_size, buffer, VM_PROT_READ | VM_PROT_WRITE, &entry, MACH_PORT_NULL);
    printf("mach_make_memory_entry: %d %d\n", r, entry != MACH_PORT_NULL);
    vm_address_t shared = 0;
    r = vm_map(mach_task_self(), &shared, entry_size, 0, VM_FLAGS_ANYWHERE, entry, 0, FALSE,
               VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_NONE);
    printf("vm_map entry: %d", r);
    if (r == KERN_SUCCESS) {
        strcpy((char *)shared + 300, "through the entry");
        printf(" shares %d", strcmp((char *)buffer + 300, "through the entry") == 0);
    }
    printf("\n");
    mach_port_t upper = MACH_PORT_NULL;
    vm_size_t upper_size = 4096;
    r = mach_make_memory_entry(mach_task_self(), &upper_size, buffer + 4096, VM_PROT_READ | VM_PROT_WRITE, &upper,
                               MACH_PORT_NULL);
    vm_address_t upper_map = 0;
    if (r == KERN_SUCCESS)
        r = vm_map(mach_task_self(), &upper_map, upper_size, 0, VM_FLAGS_ANYWHERE, upper, 0, FALSE,
                   VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_NONE);
    printf("vm_map upper page entry: %d", r);
    if (r == KERN_SUCCESS) {
        strcpy((char *)upper_map + 8, "upper page");
        printf(" shares %d aligned %d", strcmp((char *)buffer + 4096 + 8, "upper page") == 0, (upper_map & 4095) == 0);
    }
    printf("\n");

    thread_act_array_t threads = NULL;
    mach_msg_type_number_t thread_count = 0;
    semaphore_create(mach_task_self(), &parked, SYNC_POLICY_FIFO, 0);
    pthread_t other;
    pthread_create(&other, NULL, park, NULL);
    usleep(20000);
    r = task_threads(mach_task_self(), &threads, &thread_count);
    mach_port_t self_thread = mach_thread_self(), other_thread = pthread_mach_thread_np(other);
    int has_self = 0, has_other = 0;
    for (unsigned k = 0; k < thread_count; ++k) {
        has_self |= threads[k] == self_thread;
        has_other |= threads[k] == other_thread;
    }
    printf("task_threads: %d self %d other %d\n", r, has_self, has_other);

    x86_thread_state32_t state;
    count = x86_THREAD_STATE32_COUNT;
    int local = 0;
    r = thread_get_state(self_thread, x86_THREAD_STATE32, (thread_state_t)&state, &count);
    printf("thread_get_state self: %d count %u esp near %d\n", r, count,
           r == KERN_SUCCESS && state.__esp <= (unsigned)&local + 4096 && state.__esp + 65536 > (unsigned)&local);
    count = x86_THREAD_STATE32_COUNT;
    thread_suspend(other_thread);
    r = thread_get_state(other_thread, x86_THREAD_STATE32, (thread_state_t)&state, &count);
    kern_return_t set = thread_set_state(other_thread, x86_THREAD_STATE32, (thread_state_t)&state, count);
    thread_resume(other_thread);
    printf("thread_get_state other: %d esp set %d\n", r, r == KERN_SUCCESS && state.__esp != 0);
    printf("thread_set_state other: %d\n", set);
    x86_float_state32_t fp;
    count = x86_FLOAT_STATE32_COUNT;
    r = thread_get_state(self_thread, x86_FLOAT_STATE32, (thread_state_t)&fp, &count);
    printf("float state: %d count %u fcw %x\n", r, count, r == KERN_SUCCESS ? *(unsigned short *)&fp.__fpu_fcw : 0);
    count = 2;
    printf("short count: %d\n", thread_get_state(self_thread, x86_THREAD_STATE32, (thread_state_t)&state, &count));
    semaphore_signal(parked);
    pthread_join(other, NULL);

    semaphore_t a, b;
    semaphore_create(mach_task_self(), &a, SYNC_POLICY_FIFO, 0);
    semaphore_create(mach_task_self(), &b, SYNC_POLICY_FIFO, 0);
    mach_timespec_t short_wait = {0, 10000000};
    printf("semaphore_timedwait_signal: %d\n", semaphore_timedwait_signal(a, b, short_wait));
    printf("signalled b: %d\n", semaphore_timedwait(b, short_wait));
    semaphore_signal(a);
    printf("semaphore_wait_signal: %d\n", semaphore_wait_signal(a, b));
    printf("b again: %d\n", semaphore_timedwait(b, short_wait));

    clock_serv_t clock;
    host_get_clock_service(mach_host_self(), SYSTEM_CLOCK, &clock);
    mach_timespec_t nap = {0, 1000000}, woke = {0, 0};
    printf("clock_sleep: %d woke %d\n", clock_sleep(clock, TIME_RELATIVE, nap, &woke), woke.tv_sec > 0 || woke.tv_nsec > 0);
    mach_timespec_t when = {0, 0};
    printf("clock_set_time: %d\n", clock_set_time(clock, when));
    kmod_args_t modules = NULL;
    mach_msg_type_number_t module_count = 0;
    printf("kmod_get_info: %d\n", kmod_get_info(mach_host_self(), &modules, &module_count));
    printf("task_set_ras_pc: %d\n", task_set_ras_pc(mach_task_self(), 0x1000, 0x1010));
    r = thread_create(mach_task_self(), &other_thread);
    printf("thread_create: %d\n", r);
    if (r == KERN_SUCCESS) thread_terminate(other_thread);
    mach_port_t task = MACH_PORT_NULL;
    printf("task_for_pid self: %d %d\n", task_for_pid(mach_task_self(), getpid(), &task), task != MACH_PORT_NULL);
    printf("task_self_trap: %d\n", task_self_trap() == mach_task_self());
    mach_port_t special = MACH_PORT_NULL;
    printf("task_get_special_port: %d %d\n", task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &special),
           special != MACH_PORT_NULL);
    printf("thread_switch: %d\n", thread_switch(MACH_PORT_NULL, SWITCH_OPTION_NONE, 0));
    task_category_policy_data_t policy;
    count = TASK_CATEGORY_POLICY_COUNT;
    boolean_t defaults = FALSE;
    printf("task_policy_get: %d\n", task_policy_get(mach_task_self(), TASK_CATEGORY_POLICY, (task_policy_t)&policy,
                                                   &count, &defaults));
    exception_mask_t masks[EXC_TYPES_COUNT];
    mach_port_t handlers[EXC_TYPES_COUNT];
    exception_behavior_t behaviors[EXC_TYPES_COUNT];
    thread_state_flavor_t flavors[EXC_TYPES_COUNT];
    count = EXC_TYPES_COUNT;
    printf("task_get_exception_ports: %d\n", task_get_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS, masks,
                                                                      &count, handlers, behaviors, flavors));
    mach_error("mach_error:", KERN_INVALID_ADDRESS);
    return 0;
}
