#include <dlfcn.h>
#include <mach/mach_init.h>
#include <mach/message.h>
#include <mach/mig_errors.h>
#include <mach/ndr.h>
#include <mach/notify.h>
#include <mach/vm_map.h>
#include <stdint.h>
#include <string.h>

mach_port_t mig_get_reply_port(void);
void mig_dealloc_reply_port(mach_port_t port);

/* exceptions: the messages of mach/exc.defs, whose lists are packed */

enum { RAISE = 2401, RAISE_STATE, RAISE_STATE_IDENTITY, MOST_CODES = 2, MOST_STATE = 144, STATE_ROOM = 224 };

#pragma pack(4)
typedef struct {
    mach_msg_header_t head;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t thread, task;
} with_ports;

typedef struct {
    mach_msg_header_t head;
    NDR_record_t ndr;
    kern_return_t result;
    int flavor;
    mach_msg_type_number_t count;
    natural_t state[STATE_ROOM];
} exception_reply;
#pragma pack()

union exception_message {
    mach_msg_header_t head;
    with_ports ports;
    exception_reply reply;
    char space[sizeof(exception_reply) + MAX_TRAILER_SIZE];
};

static char *put(char *at, const void *data, size_t size)
{
    memcpy(at, data, size);
    return at + size;
}

static kern_return_t raise(int id, mach_port_t port, mach_port_t thread, mach_port_t task, int what, const int *codes, unsigned code_count,
                           int *flavor, const natural_t *before, unsigned before_count, natural_t *after, unsigned *after_count)
{
    union exception_message m;
    int complex = id != RAISE_STATE;
    if (code_count > MOST_CODES || (flavor && before_count > MOST_STATE)) return MIG_ARRAY_TOO_LARGE;
    char *at = (char *)&m + sizeof(mach_msg_header_t);
    if (complex) {
        const mach_msg_port_descriptor_t none = {0};
        m.ports.body.msgh_descriptor_count = 2;
        m.ports.thread = m.ports.task = none;
        m.ports.thread.name = thread;
        m.ports.task.name = task;
        m.ports.thread.disposition = m.ports.task.disposition = MACH_MSG_TYPE_COPY_SEND;
        m.ports.thread.type = m.ports.task.type = MACH_MSG_PORT_DESCRIPTOR;
        at = (char *)&m + sizeof(with_ports);
    }
    at = put(at, &NDR_record, sizeof(NDR_record));
    at = put(at, &what, 4);
    at = put(at, &code_count, 4);
    at = put(at, codes, 4 * code_count);
    if (flavor) {
        at = put(at, flavor, 4);
        at = put(at, &before_count, 4);
        at = put(at, before, 4 * before_count);
    }
    mach_port_t answer = mig_get_reply_port();
    m.head.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE) | (complex ? MACH_MSGH_BITS_COMPLEX : 0);
    m.head.msgh_remote_port = port;
    m.head.msgh_local_port = answer;
    m.head.msgh_voucher_port = 0;
    m.head.msgh_id = id;
    kern_return_t r = mach_msg(&m.head, MACH_SEND_MSG | MACH_RCV_MSG, (mach_msg_size_t)(at - (char *)&m), sizeof(m), answer, 0, 0);
    if (r) {
        if (r >= MACH_RCV_IN_PROGRESS && r <= MACH_RCV_INVALID_TYPE) mig_dealloc_reply_port(answer);
        return r;
    }
    if (m.head.msgh_id != id + 100) return m.head.msgh_id == MACH_NOTIFY_SEND_ONCE ? MIG_SERVER_DIED : MIG_REPLY_MISMATCH;
    if (m.head.msgh_bits & MACH_MSGH_BITS_COMPLEX || m.head.msgh_size < 36) return MIG_TYPE_ERROR;
    if (m.reply.result || !flavor) return m.reply.result;
    if (m.head.msgh_size < 44 || m.head.msgh_size != 44 + 4 * m.reply.count) return MIG_TYPE_ERROR;
    *flavor = m.reply.flavor;
    unsigned room = *after_count;
    *after_count = m.reply.count;
    memcpy(after, m.reply.state, 4 * (m.reply.count < room ? m.reply.count : room));
    return m.reply.count > room ? MIG_ARRAY_TOO_LARGE : KERN_SUCCESS;
}

kern_return_t exception_raise(mach_port_t port, mach_port_t thread, mach_port_t task, int what, int *codes, unsigned code_count)
{
    return raise(RAISE, port, thread, task, what, codes, code_count, 0, 0, 0, 0, 0);
}
kern_return_t exception_raise_state(mach_port_t port, int what, const int *codes, unsigned code_count, int *flavor, const natural_t *before,
                                    unsigned before_count, natural_t *after, unsigned *after_count)
{
    return raise(RAISE_STATE, port, 0, 0, what, codes, code_count, flavor, before, before_count, after, after_count);
}
kern_return_t exception_raise_state_identity(mach_port_t port, mach_port_t thread, mach_port_t task, int what, int *codes, unsigned code_count,
                                             int *flavor, natural_t *before, unsigned before_count, natural_t *after, unsigned *after_count)
{
    return raise(RAISE_STATE_IDENTITY, port, thread, task, what, codes, code_count, flavor, before, before_count, after, after_count);
}

static void serve_exception(mach_msg_header_t *request, mach_msg_header_t *answer)
{
    exception_reply *reply = (exception_reply *)answer;
    const with_ports *ports = (const with_ports *)request;
    int id = request->msgh_id, complex = id != RAISE_STATE;
    const char *start = (const char *)request, *end = start + request->msgh_size;
    const uint32_t *in = (const uint32_t *)(start + (complex ? sizeof(with_ports) : sizeof(mach_msg_header_t)) + sizeof(NDR_record_t));
    reply->result = MIG_BAD_ARGUMENTS;
    if (!(request->msgh_bits & MACH_MSGH_BITS_COMPLEX) != !complex || (const char *)(in + 2) > end) return;
    if (complex && (ports->body.msgh_descriptor_count != 2 || ports->thread.type || ports->task.type)) return;
    int what = (int)in[0];
    unsigned code_count = in[1];
    int *codes = (int *)(in + 2);
    in += 2 + code_count;
    if (code_count > MOST_CODES || (const char *)in > end) return;
    if (id == RAISE) {
        kern_return_t (*handler)(mach_port_t, mach_port_t, mach_port_t, int, int *, unsigned) = dlsym(RTLD_DEFAULT, "catch_exception_raise");
        reply->result = handler ? handler(request->msgh_local_port, ports->thread.name, ports->task.name, what, codes, code_count) : KERN_FAILURE;
        return;
    }
    if ((const char *)(in + 2) > end || in[1] > STATE_ROOM || (const char *)(in + 2 + in[1]) > end) return;
    int flavor = (int)in[0];
    reply->count = STATE_ROOM;
    if (id == RAISE_STATE) {
        kern_return_t (*handler)(mach_port_t, int, const int *, unsigned, int *, const uint32_t *, unsigned, natural_t *, unsigned *) =
            dlsym(RTLD_DEFAULT, "catch_exception_raise_state");
        reply->result = handler ? handler(request->msgh_local_port, what, codes, code_count, &flavor, in + 2, in[1], reply->state, &reply->count) : KERN_FAILURE;
    } else {
        kern_return_t (*handler)(mach_port_t, mach_port_t, mach_port_t, int, int *, unsigned, int *, const uint32_t *, unsigned, natural_t *, unsigned *) =
            dlsym(RTLD_DEFAULT, "catch_exception_raise_state_identity");
        reply->result = handler ? handler(request->msgh_local_port, ports->thread.name, ports->task.name, what, codes, code_count, &flavor, in + 2, in[1],
                                          reply->state, &reply->count) : KERN_FAILURE;
    }
    if (reply->result) return;
    reply->flavor = flavor;
    reply->head.msgh_size = 44 + 4 * reply->count;
}

typedef void (*routine)(mach_msg_header_t *, mach_msg_header_t *);

routine exc_server_routine(mach_msg_header_t *request)
{
    return request->msgh_id >= RAISE && request->msgh_id <= RAISE_STATE_IDENTITY ? serve_exception : 0;
}

boolean_t exc_server(mach_msg_header_t *request, mach_msg_header_t *answer)
{
    exception_reply *reply = (exception_reply *)answer;
    routine serve = exc_server_routine(request);
    answer->msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(request->msgh_bits), 0);
    answer->msgh_remote_port = request->msgh_remote_port;
    answer->msgh_size = 36;
    answer->msgh_local_port = MACH_PORT_NULL;
    answer->msgh_voucher_port = 0;
    answer->msgh_id = request->msgh_id + 100;
    reply->ndr = NDR_record;
    reply->result = MIG_BAD_ID;
    if (serve) serve(request, answer);
    return serve != 0;
}

/* notifications */

static kern_return_t notify(mach_port_t port, int id, mach_msg_header_t *head, unsigned size)
{
    head->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0) | (head->msgh_bits & MACH_MSGH_BITS_COMPLEX);
    head->msgh_remote_port = port;
    head->msgh_local_port = MACH_PORT_NULL;
    head->msgh_voucher_port = 0;
    head->msgh_id = id;
    return mach_msg(head, MACH_SEND_MSG, size, 0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
}

static kern_return_t notify_word(mach_port_t port, int id, uint32_t value)
{
    struct {
        mach_msg_header_t head;
        NDR_record_t ndr;
        uint32_t value;
    } m = {{0}, NDR_record, value};
    return notify(port, id, &m.head, sizeof(m));
}

kern_return_t mach_notify_port_deleted(mach_port_t port, uint32_t name) { return notify_word(port, 65, name); }
kern_return_t mach_notify_no_senders(mach_port_t port, uint32_t count) { return notify_word(port, 70, count); }
kern_return_t mach_notify_dead_name(mach_port_t port, uint32_t name) { return notify_word(port, 72, name); }
kern_return_t mach_notify_send_once(mach_port_t port)
{
    mach_msg_header_t m = {0};
    return notify(port, 71, &m, sizeof(m));
}
kern_return_t mach_notify_port_destroyed(mach_port_t port, mach_port_t rights)
{
    struct {
        mach_msg_header_t head;
        mach_msg_body_t body;
        mach_msg_port_descriptor_t port;
    } m = {{MACH_MSGH_BITS_COMPLEX}, {1}, {0}};
    m.port.name = rights;
    m.port.disposition = MACH_MSG_TYPE_MOVE_RECEIVE;
    m.port.type = MACH_MSG_PORT_DESCRIPTOR;
    return notify(port, 69, &m.head, sizeof(m));
}

/* data for ports */

struct port_obj_tentry {
    void *value;
    int type;
};
struct port_obj_tentry *port_obj_table;
int port_obj_table_size = 65536;

void port_obj_init(int count)
{
    vm_address_t at = 0;
    if (!vm_allocate(mach_task_self(), &at, (vm_size_t)count * sizeof(struct port_obj_tentry), VM_FLAGS_ANYWHERE)) port_obj_table = (void *)at;
}
