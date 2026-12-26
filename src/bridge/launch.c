#include "bridge.h"

#include <errno.h>
#include <launch.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

launch_data_t launch_msg(launch_data_t message);
int launch_get_fd(void);

/* the guest's tree is laid out as runtime/libs32/launch_data.c has it: type, count, then the contents */

static launch_data_t tree_in(uint32_t guest)
{
    if (!guest) return NULL;
    launch_data_type_t type = (launch_data_type_t)gr32(guest);
    uint32_t count = gr32(guest + 4), at = guest + 8, contents = gr32(at);
    launch_data_t d;
    switch (type) {
    case LAUNCH_DATA_DICTIONARY:
        d = launch_data_alloc(type);
        for (uint32_t k = 0; k < count; k += 2) {
            launch_data_t item = tree_in(gr32(contents + 4 * k + 4));
            if (item) launch_data_dict_insert(d, item, gp(gr32(gr32(contents + 4 * k) + 8)));
        }
        return d;
    case LAUNCH_DATA_ARRAY:
        d = launch_data_alloc(type);
        for (uint32_t k = 0; k < count; ++k) {
            launch_data_t item = tree_in(gr32(contents + 4 * k));
            if (item) launch_data_array_set_index(d, item, k);
        }
        return d;
    case LAUNCH_DATA_FD: return launch_data_new_fd((int)contents);
    case LAUNCH_DATA_MACHPORT: return launch_data_new_machport(contents);
    case LAUNCH_DATA_INTEGER: return launch_data_new_integer((long long)gr64(at));
    case LAUNCH_DATA_BOOL: return launch_data_new_bool(contents != 0);
    case LAUNCH_DATA_REAL: {
        double real;
        memcpy(&real, g2h(at), sizeof(real));
        return launch_data_new_real(real);
    }
    case LAUNCH_DATA_STRING: return launch_data_new_string(contents ? gp(contents) : "");
    case LAUNCH_DATA_OPAQUE: return launch_data_new_opaque(gp(contents), count);
    default: return NULL;
    }
}

static uint32_t tree_out(launch_data_t d);

static void pair_out(launch_data_t item, const char *key, void *context)
{
    uint32_t guest = *(uint32_t *)context, count = gr32(guest + 4), items = gr32(guest + 8), name = gcalloc(1, 16);
    gw32(name, LAUNCH_DATA_STRING);
    gw32(name + 4, (uint32_t)strlen(key));
    gw32(name + 8, gstrdup(key));
    gw32(items + 4 * count, name);
    gw32(items + 4 * count + 4, tree_out(item));
    gw32(guest + 4, count + 2);
}

static uint32_t tree_out(launch_data_t d)
{
    if (!d) return 0;
    uint32_t guest = gcalloc(1, 16), at = guest + 8;
    launch_data_type_t type = launch_data_get_type(d);
    gw32(guest, (uint32_t)type);
    switch (type) {
    case LAUNCH_DATA_DICTIONARY:
        gw32(at, gcalloc((uint32_t)launch_data_dict_get_count(d) * 2 + 1, 4));
        launch_data_dict_iterate(d, pair_out, &guest);
        break;
    case LAUNCH_DATA_ARRAY: {
        uint32_t count = (uint32_t)launch_data_array_get_count(d), items = gcalloc(count + 1, 4);
        for (uint32_t k = 0; k < count; ++k) gw32(items + 4 * k, tree_out(launch_data_array_get_index(d, k)));
        gw32(guest + 4, count);
        gw32(at, items);
        break;
    }
    case LAUNCH_DATA_FD: gw32(at, (uint32_t)launch_data_get_fd(d)); break;
    case LAUNCH_DATA_MACHPORT: gw32(at, launch_data_get_machport(d)); break;
    case LAUNCH_DATA_ERRNO: gw32(at, (uint32_t)launch_data_get_errno(d)); break;
    case LAUNCH_DATA_INTEGER: gw64(at, (uint64_t)launch_data_get_integer(d)); break;
    case LAUNCH_DATA_BOOL: gw32(at, launch_data_get_bool(d)); break;
    case LAUNCH_DATA_REAL: {
        double real = launch_data_get_real(d);
        memcpy(g2h(at), &real, sizeof(real));
        break;
    }
    case LAUNCH_DATA_STRING: {
        const char *text = launch_data_get_string(d);
        gw32(guest + 4, (uint32_t)strlen(text));
        gw32(at, gstrdup(text));
        break;
    }
    case LAUNCH_DATA_OPAQUE: {
        uint32_t size = (uint32_t)launch_data_get_opaque_size(d);
        gw32(guest + 4, size);
        gw32(at, gmemdup(launch_data_get_opaque(d), size));
        break;
    }
    }
    return guest;
}

static int known(uint32_t message)
{
    static const char *const commands[] = {"SubmitJob", "RemoveJob", "StartJob", "StopJob", "GetJob", "GetJobs", "CheckIn"};
    uint32_t type = gr32(message), contents = gr32(message + 8);
    if (type == LAUNCH_DATA_DICTIONARY && gr32(message + 4)) contents = gr32(gr32(contents) + 8);
    else if (type != LAUNCH_DATA_STRING) return 0;
    for (int k = 0; k < 7; ++k)
        if (!strcasecmp(commands[k], gp(contents))) return k + 1;
    return 0;
}

BRIDGE(b_launch_msg)
{
    if (!A(c, 0)) {
        guest_set_errno(0);
        R32(c, 0);
        return;
    }
    int command = known(A(c, 0));
    if (!command) {
        uint32_t error = gcalloc(1, 16);
        gw32(error, LAUNCH_DATA_ERRNO);
        gw32(error + 8, ENOSYS);
        R32(c, error);
        return;
    }
    launch_data_t message = tree_in(A(c, 0));
    errno = 0;
    launch_data_t reply = launch_msg(message);
    if (command == 7 && reply && launch_data_get_type(reply) == LAUNCH_DATA_ERRNO) {
        launch_data_free(reply);
        reply = NULL;
        errno = EPERM;
    }
    guest_set_errno(errno);
    if (message) launch_data_free(message);
    R32(c, tree_out(reply));
    if (reply) launch_data_free(reply);
}

BRIDGE(b_launch_get_fd)
{
    int fd = launch_get_fd();
    if (fd < 0) guest_set_errno(errno);
    R32(c, (uint32_t)fd);
}

static const struct bridge_def defs[] = {
    BFN("_launch_msg", b_launch_msg),
    BFN("_launch_get_fd", b_launch_get_fd),
};

void bridge_launch_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
