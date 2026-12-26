// sdk: 10.6
#include <mach/exc.h>
#include <mach/mach.h>
#include <mach/mig_errors.h>
#include <mach/notify.h>
#include <mach/port_obj.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

boolean_t exc_server(mach_msg_header_t *, mach_msg_header_t *);
mig_routine_t exc_server_routine(mach_msg_header_t *);
kern_return_t mach_notify_port_deleted(mach_port_t, mach_port_name_t);
kern_return_t mach_notify_port_destroyed(mach_port_t, mach_port_t);
kern_return_t mach_notify_no_senders(mach_port_t, mach_port_mscount_t);
kern_return_t mach_notify_send_once(mach_port_t);
kern_return_t mach_notify_dead_name(mach_port_t, mach_port_name_t);

static mach_port_t server;

kern_return_t catch_exception_raise(mach_port_t port, mach_port_t thread, mach_port_t task, exception_type_t what, exception_data_t code, mach_msg_type_number_t count)
{
    printf("[raise %d thread %d task %d what %d codes %d: %d %d]", port == server, thread == mach_thread_self() || thread != 0, task == mach_task_self(), what, count, code[0], count > 1 ? code[1] : 0);
    return what == 5 ? KERN_FAILURE : KERN_SUCCESS;
}
kern_return_t catch_exception_raise_state(mach_port_t port, exception_type_t what, const exception_data_t code, mach_msg_type_number_t count, int *flavor, const thread_state_t before, mach_msg_type_number_t before_count,
                                          thread_state_t after, mach_msg_type_number_t *after_count)
{
    printf("[state %d what %d codes %d: %d flavor %d words %d: %d room %d]", port == server, what, count, code[0], *flavor, before_count, before[0], *after_count);
    *flavor += 1;
    *after_count = 3;
    for (int k = 0; k < 3; ++k) after[k] = 70 + k;
    return KERN_SUCCESS;
}
kern_return_t catch_exception_raise_state_identity(mach_port_t port, mach_port_t thread, mach_port_t task, exception_type_t what, exception_data_t code, mach_msg_type_number_t count, int *flavor, thread_state_t before,
                                                   mach_msg_type_number_t before_count, thread_state_t after, mach_msg_type_number_t *after_count)
{
    printf("[identity %d %d %d what %d codes %d: %d flavor %d words %d: %d room %d]", port == server, thread != 0, task == mach_task_self(), what, count, code[0], *flavor, before_count, before[0], *after_count);
    *after_count = 2;
    after[0] = before[1], after[1] = before[0];
    return KERN_SUCCESS;
}

static void *serve(void *count)
{
    for (int k = 0; k < (int)(intptr_t)count; ++k) mach_msg_server_once(exc_server, 2048, server, 0);
    return 0;
}

static void received(const char *what)
{
    struct { mach_msg_header_t h; int words[60]; } m;
    memset(&m, 0, sizeof(m));
    m.h.msgh_local_port = server;
    m.h.msgh_size = sizeof(m);
    int r = mach_msg(&m.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(m), server, 1000, 0);
    printf("%s %d id %d size %d bits %x reply %d", what, r, m.h.msgh_id, m.h.msgh_size, m.h.msgh_bits, m.h.msgh_remote_port != 0);
    for (int k = 0; k < (int)(m.h.msgh_size - sizeof(m.h)) / 4; ++k)
        if (!(m.h.msgh_bits & MACH_MSGH_BITS_COMPLEX) || (k != 1 && k != 2)) printf(" %x", m.words[k]);
    printf("\n");
}

int main(void)
{
    mach_port_t me = mach_task_self(), thread = mach_thread_self(), extra;
    mach_port_allocate(me, MACH_PORT_RIGHT_RECEIVE, &server);
    mach_port_insert_right(me, server, server, MACH_MSG_TYPE_MAKE_SEND);
    pthread_t t;
    pthread_create(&t, 0, serve, (void *)4);
    integer_t codes[2] = {11, 22};
    natural_t before[4] = {4, 3, 2, 1}, after[144];
    int r = exception_raise(server, thread, me, 1, codes, 2);
    printf(" gives %d\n", r);
    r = exception_raise(server, thread, me, 5, codes, 1);
    printf(" gives %d\n", r);
    int flavor = 40;
    mach_msg_type_number_t room = 144;
    r = exception_raise_state(server, 2, codes, 1, &flavor, before, 4, after, &room);
    printf(" gives %d flavor %d words %d: %d %d %d\n", r, flavor, room, after[0], after[1], after[2]);
    room = 144;
    r = exception_raise_state_identity(server, thread, me, 3, codes, 2, &flavor, before, 2, after, &room);
    printf(" gives %d flavor %d words %d: %d %d\n", r, flavor, room, after[0], after[1]);
    pthread_join(t, 0);
    r = exception_raise(MACH_PORT_NULL, thread, me, 1, codes, 2);
    printf("no port %x\n", r);
    r = exception_raise(server, thread, me, 1, codes, 3);
    printf("too many codes %d\n", r);

    __Request__exception_raise_t request;
    struct { mig_reply_error_t e; int space[200]; } reply;
    memset(&request, 0, sizeof(request));
    memset(&reply, 0, sizeof(reply));
    request.Head.msgh_id = 2401;
    request.Head.msgh_size = sizeof(request);
    r = exc_server(&request.Head, &reply.e.Head);
    printf("not complex %d gives %d id %d size %d\n", r, reply.e.RetCode, reply.e.Head.msgh_id, reply.e.Head.msgh_size);
    memset(&reply, 0, sizeof(reply));
    request.Head.msgh_id = 2404;
    r = exc_server(&request.Head, &reply.e.Head);
    printf("unknown %d gives %d id %d size %d\n", r, reply.e.RetCode, reply.e.Head.msgh_id, reply.e.Head.msgh_size);
    int routines = 0;
    for (int id = 2399; id < 2406; ++id) {
        request.Head.msgh_id = id;
        routines = routines * 10 + (exc_server_routine(&request.Head) != 0);
    }
    printf("routines %d\n", routines);

    mach_port_t once;
    mach_msg_type_name_t type;
    mach_port_extract_right(me, server, MACH_MSG_TYPE_MAKE_SEND_ONCE, &once, &type);
    r = mach_notify_port_deleted(once, 0x1234);
    printf("sent %d ", r);
    received("deleted");
    mach_port_extract_right(me, server, MACH_MSG_TYPE_MAKE_SEND_ONCE, &once, &type);
    r = mach_notify_no_senders(once, 9);
    printf("sent %d ", r);
    received("no senders");
    mach_port_extract_right(me, server, MACH_MSG_TYPE_MAKE_SEND_ONCE, &once, &type);
    r = mach_notify_send_once(once);
    printf("sent %d ", r);
    received("send once");
    mach_port_extract_right(me, server, MACH_MSG_TYPE_MAKE_SEND_ONCE, &once, &type);
    r = mach_notify_dead_name(once, 0x77);
    printf("sent %d ", r);
    received("dead name");
    mach_port_allocate(me, MACH_PORT_RIGHT_RECEIVE, &extra);
    mach_port_extract_right(me, server, MACH_MSG_TYPE_MAKE_SEND_ONCE, &once, &type);
    r = mach_notify_port_destroyed(once, extra);
    printf("sent %d ", r);
    received("destroyed");
    r = mach_notify_send_once(0x7777);
    printf("no such port %x\n", r);

    printf("table %d size %d\n", port_obj_table != 0, port_obj_table_size);
    port_set_obj_value_type(server, "server", 6);
    printf("object %s %d\n", (char *)port_get_obj_value(server), port_get_obj_type(server));
    return 0;
}
