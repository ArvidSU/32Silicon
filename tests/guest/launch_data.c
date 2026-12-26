// sdk: 10.6
#include <errno.h>
#include <fcntl.h>
#include <launch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

launch_data_t launch_data_new_errno(int);

static void show(const launch_data_t d, const char *name, void *context)
{
    int depth = *(int *)context, deeper = depth + 1;
    printf("%*s%s type %d", depth * 2, "", name ? name : "-", d ? (int)launch_data_get_type(d) : 0);
    if (!d) {
        printf("\n");
        return;
    }
    switch (launch_data_get_type(d)) {
    case LAUNCH_DATA_DICTIONARY:
        printf(" %d entries\n", (int)launch_data_dict_get_count(d));
        launch_data_dict_iterate(d, show, &deeper);
        break;
    case LAUNCH_DATA_ARRAY:
        printf(" %d items\n", (int)launch_data_array_get_count(d));
        for (int k = 0; k < (int)launch_data_array_get_count(d); ++k) show(launch_data_array_get_index(d, k), 0, &deeper);
        break;
    case LAUNCH_DATA_INTEGER: printf(" %lld\n", launch_data_get_integer(d)); break;
    case LAUNCH_DATA_REAL: printf(" %.3f\n", launch_data_get_real(d)); break;
    case LAUNCH_DATA_BOOL: printf(" %d\n", launch_data_get_bool(d)); break;
    case LAUNCH_DATA_STRING: printf(" %s\n", launch_data_get_string(d)); break;
    case LAUNCH_DATA_FD: printf(" %d\n", launch_data_get_fd(d)); break;
    case LAUNCH_DATA_MACHPORT: printf(" %d\n", (int)launch_data_get_machport(d)); break;
    case LAUNCH_DATA_ERRNO: printf(" %d\n", launch_data_get_errno(d)); break;
    case LAUNCH_DATA_OPAQUE: printf(" %d %.*s\n", (int)launch_data_get_opaque_size(d), (int)launch_data_get_opaque_size(d), (char *)launch_data_get_opaque(d)); break;
    default: printf("\n");
    }
}

static launch_data_t ask(const char *what, const char *name)
{
    launch_data_t m = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
    launch_data_dict_insert(m, launch_data_new_string(name), what);
    errno = 0;
    launch_data_t r = launch_msg(m);
    launch_data_free(m);
    return r;
}

int main(void)
{
    int depth = 0;
    launch_data_t d = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
    printf("insert %d", launch_data_dict_insert(d, launch_data_new_integer(-5000000000ll), "integer"));
    printf(" %d", launch_data_dict_insert(d, launch_data_new_bool(true), "Bool"));
    printf(" %d", launch_data_dict_insert(d, launch_data_new_real(2.5), "real"));
    printf(" %d", launch_data_dict_insert(d, launch_data_new_string("text"), "string"));
    printf(" %d", launch_data_dict_insert(d, launch_data_new_opaque("raw bytes", 9), "opaque"));
    printf(" %d", launch_data_dict_insert(d, launch_data_new_fd(7), "fd"));
    printf(" %d\n", launch_data_dict_insert(d, launch_data_new_machport(77), "port"));
    launch_data_t array = launch_data_alloc(LAUNCH_DATA_ARRAY);
    printf("empty array %d", (int)launch_data_array_get_count(array));
    printf(" set %d", launch_data_array_set_index(array, launch_data_new_string("first"), 0));
    printf(" %d", launch_data_array_set_index(array, launch_data_new_integer(3), 3));
    printf(" %d", launch_data_array_set_index(array, launch_data_new_string("second"), 1));
    printf(" %d", launch_data_array_set_index(array, launch_data_new_string("second again"), 1));
    printf(" count %d hole %d beyond %d\n", (int)launch_data_array_get_count(array), launch_data_array_get_index(array, 2) != 0,
           launch_data_array_get_index(array, 9) != 0);
    launch_data_dict_insert(d, array, "array");
    show(d, "all", &depth);
    printf("other case %d missing %d\n", launch_data_dict_lookup(d, "INTEGER") != 0, launch_data_dict_lookup(d, "nothing") != 0);
    printf("replace %d", launch_data_dict_insert(d, launch_data_new_string("changed"), "STRING"));
    printf(" remove %d", launch_data_dict_remove(d, "fd"));
    errno = 0;
    bool gone = launch_data_dict_remove(d, "fd");
    printf(" again %d %d", gone, errno);
    launch_data_dict_remove(d, "port");
    launch_data_t copy = launch_data_copy(d);
    launch_data_t text = launch_data_dict_lookup(d, "string");
    printf(" set %d %s", launch_data_set_string(text, "a much longer text than before"), launch_data_get_string(text));
    launch_data_t number = launch_data_dict_lookup(d, "integer");
    printf(" %d %lld", launch_data_set_integer(number, 12), launch_data_get_integer(number));
    text = launch_data_dict_lookup(d, "opaque");
    printf(" %d %d\n", launch_data_set_opaque(text, "xy", 2), (int)launch_data_get_opaque_size(text));
    launch_data_free(d);
    show(copy, "copy", &depth);
    launch_data_free(copy);

    d = launch_data_alloc(LAUNCH_DATA_INTEGER);
    printf("fresh integer %lld", launch_data_get_integer(d));
    launch_data_free(d);
    d = launch_data_alloc(LAUNCH_DATA_STRING);
    printf(" string %d", launch_data_get_string(d) != 0);
    launch_data_free(d);
    d = launch_data_alloc(LAUNCH_DATA_FD);
    printf(" fd %d set %d", launch_data_get_fd(d), launch_data_set_fd(d, 4));
    printf(" %d", launch_data_get_fd(d));
    launch_data_free(d);
    d = launch_data_alloc(LAUNCH_DATA_REAL);
    printf(" real %.1f set %d", launch_data_get_real(d), launch_data_set_real(d, 1.5));
    printf(" %.1f\n", launch_data_get_real(d));
    launch_data_free(d);

    errno = 0;
    d = launch_msg(launch_data_new_string("CheckIn"));
    printf("check in %d %d", d != 0, errno);
    if (d && launch_data_get_type(d) == LAUNCH_DATA_ERRNO) printf(" error %d", launch_data_get_errno(d));
    printf("\n");
    d = ask("GetJob", "com.example.no.such.job");
    printf("no job %d", d != 0);
    if (d && launch_data_get_type(d) == LAUNCH_DATA_ERRNO) printf(" error %d", launch_data_get_errno(d));
    printf("\n");
    d = ask("Nonsense", "x");
    printf("nonsense %d", d != 0);
    if (d && launch_data_get_type(d) == LAUNCH_DATA_ERRNO) printf(" error %d", launch_data_get_errno(d));
    printf("\n");
    d = launch_msg(launch_data_new_string("GetJobs"));
    printf("jobs %d", d != 0);
    if (d) printf(" type %d some %d", (int)launch_data_get_type(d), launch_data_get_type(d) == LAUNCH_DATA_DICTIONARY && launch_data_dict_get_count(d) > 5);
    printf("\n");
    return 0;
}
