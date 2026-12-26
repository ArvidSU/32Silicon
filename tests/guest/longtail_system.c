// sdk: 10.6
// The system leftovers of docs/specs/long-tail.md, Phase 6: IOKit and mach (IOSharedLock is in
// iokit_shared_lock). Expected results come from: IOKitLib.h (the
// IOConnectMethod calls are the old forms of the IOConnectCall...Method calls, IOMapMemory
// of IOConnectMapMemory); message.h (MACH_SEND_INVALID_DEST, "Bogus destination port", for
// a request sent to a null port); vm_region.h (vm_region_submap_info, SM_PRIVATE); and
// Apple's open-source xnu-1504.15.3: KERN_FAILURE from the VM and IPC debugging calls of a
// kernel built without MACH_VM_DEBUG or MACH_IPC_DEBUG, KERN_NOT_SUPPORTED from
// host_zone_info for a 32-bit caller on a 64-bit kernel, KERN_INVALID_HOST from the
// dynamic-pager calls without the privileged host port, task_wire's KERN_SUCCESS, and
// host_priv.defs's KERN_FAILURE for host_load_symbol_table outside debug kernels. Only the
// program's own memory and ports are touched.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    int out = 77;
    kern_return_t kr = IOConnectMethodScalarIScalarO(MACH_PORT_NULL, 0, 1, 1, 5, &out);
    printf("scalar in scalar out 0x%08x output untouched %d\n", (unsigned)kr, out == 77);
    char bytes[8] = "abcdefg";
    kr = IOConnectMethodScalarIStructureI(MACH_PORT_NULL, 1, 1, sizeof(bytes), 5, bytes);
    printf("scalar in structure in 0x%08x\n", (unsigned)kr);
    IOByteCount size = sizeof(bytes);
    kr = IOConnectMethodScalarIStructureO(MACH_PORT_NULL, 2, 1, &size, 5, bytes);
    printf("scalar in structure out 0x%08x size untouched %d\n", (unsigned)kr, size == sizeof(bytes));
    size = sizeof(bytes);
    kr = IOConnectMethodStructureIStructureO(MACH_PORT_NULL, 3, sizeof(bytes), &size, bytes, bytes);
    printf("structure in structure out 0x%08x size untouched %d\n", (unsigned)kr, size == sizeof(bytes));
    vm_address_t mapped = 0x1234;
    vm_size_t mapped_size = 0x10;
    kr = IOMapMemory(MACH_PORT_NULL, 0, mach_task_self(), &mapped, &mapped_size, kIOMapAnywhere);
    printf("map memory 0x%08x address untouched %d\n", (unsigned)kr, mapped == 0x1234 && mapped_size == 0x10);

    vm_address_t address = 0;
    kr = vm_map_64(mach_task_self(), &address, 8192, 0, VM_FLAGS_ANYWHERE, MACH_PORT_NULL, 0, FALSE, VM_PROT_DEFAULT,
                   VM_PROT_ALL, VM_INHERIT_DEFAULT);
    int zeroed = 0, writable = 0;
    if (kr == KERN_SUCCESS && address) {
        zeroed = ((volatile char *)address)[0] == 0 && ((volatile char *)address)[8191] == 0;
        ((volatile char *)address)[100] = 42;
        writable = ((volatile char *)address)[100] == 42;
    }
    printf("vm_map_64 anonymous %d aligned %d zeroed %d writable %d\n", kr, address && (address & 4095) == 0, zeroed, writable);
    vm_address_t region = address;
    vm_size_t region_size = 0;
    natural_t depth = 0;
    struct vm_region_submap_info info;
    memset(&info, 0xEE, sizeof(info));
    mach_msg_type_number_t count = VM_REGION_SUBMAP_INFO_COUNT;
    kr = vm_region_recurse(mach_task_self(), &region, &region_size, &depth, (vm_region_recurse_info_t)&info, &count);
    printf("region recurse %d same start %d covers %d depth %u protection %d max %d inherit %d submap %d share %d count %d\n", kr,
           region == address, region_size >= 8192, (unsigned)depth, info.protection, info.max_protection, info.inheritance,
           info.is_submap, info.share_mode, count == VM_REGION_SUBMAP_INFO_COUNT);
    if (address) vm_deallocate(mach_task_self(), address, 8192);
    vm_info_region_t vinfo;
    vm_info_region_64_t vinfo64;
    vm_info_object_array_t objects = NULL;
    mach_msg_type_number_t objects_count = 0;
    kern_return_t r1 = mach_vm_region_info(mach_task_self(), 0x1000, &vinfo, &objects, &objects_count);
    kern_return_t r2 = mach_vm_region_info_64(mach_task_self(), 0x1000, &vinfo64, &objects, &objects_count);
    page_address_array_t pages = NULL;
    mach_msg_type_number_t pages_count = 0;
    kern_return_t r3 = vm_mapped_pages_info(mach_task_self(), &pages, &pages_count);
    printf("region info %d %d mapped pages %d\n", r1, r2, r3);
    printf("task wire %d null task 0x%08x\n", task_wire(mach_task_self(), TRUE), (unsigned)task_wire(MACH_PORT_NULL, TRUE));
    task_wire(mach_task_self(), FALSE);
    zone_name_array_t names = NULL;
    zone_info_array_t zones = NULL;
    mach_msg_type_number_t names_count = 0, zones_count = 0;
    kern_return_t z = host_zone_info(mach_host_self(), &names, &names_count, &zones, &zones_count);
    hash_info_bucket_array_t buckets = NULL;
    mach_msg_type_number_t buckets_count = 0;
    printf("zone info %d hash info %d\n", z, host_ipc_hash_info(mach_host_self(), &buckets, &buckets_count));
    mach_port_t control = 0x55;
    kr = get_dp_control_port(mach_host_self(), &control);
    printf("dynamic pager get %d untouched %d set %d symbol table %d\n", kr, control == 0x55,
           set_dp_control_port(mach_host_self(), MACH_PORT_NULL),
           host_load_symbol_table(mach_host_self(), mach_task_self(), "s32", 0, 0));
    return 0;
}
