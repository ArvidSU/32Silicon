#ifndef S32_AE_DESC_H
#define S32_AE_DESC_H

#include <stddef.h>
#include <stdint.h>

enum { AE_MAGIC = 0x41457263, AE_DATA = 0, AE_LIST, AE_RECORD, AE_EVENT };

struct ae_record;

struct ae_item {
    uint32_t key;
    struct ae_record *value;
};

struct ae_record {
    uint32_t magic;
    uint32_t handle;
    uint32_t type;
    int kind;
    uint8_t *data;
    uint32_t size;
    struct ae_item *items;
    uint32_t count, cap;
    struct ae_item *attrs;
    uint32_t nattrs, cattrs;
    uint32_t cls;
    uint32_t id;
    uint32_t send_mode;
    int32_t timeout;
    int sent;
    int32_t return_id;
    int32_t transaction;
    int16_t source;
    int reply;
    int suspended;
    int dispatcher_owned;
    int32_t status;
    void *host;
};

struct ae_record *s32_ae_record_for_handle(uint32_t handle);
struct ae_record *s32_ae_desc_record(uint32_t desc);
void s32_ae_event_new(uint32_t desc, uint32_t cls, uint32_t id, int reply);
void s32_ae_record_free(struct ae_record *r);
void carbon_ae_forget(uint32_t handle);

struct ae_record *ae_new_data(uint32_t type, const void *bytes, uint32_t size);
struct ae_record *ae_new_list(int record);
struct ae_record *ae_copy(const struct ae_record *r);
void ae_free_value(struct ae_record *r);
int32_t ae_coerce(const struct ae_record *from, uint32_t type, struct ae_record **out);
int32_t ae_put_nth(struct ae_record *list, int32_t index, struct ae_record *value);
int32_t ae_put_key(struct ae_record *record, uint32_t key, struct ae_record *value);
struct ae_record *ae_key(const struct ae_record *record, uint32_t key);
struct ae_record *ae_nth(const struct ae_record *list, int32_t index, uint32_t *key);
void ae_store(uint32_t desc, struct ae_record *r);
void ae_store_null(uint32_t desc);
void ae_dispose(uint32_t desc);
int ae_file_path(const struct ae_record *r, char *out, size_t size);
int32_t ae_next_return_id(void);
void ae_set_attribute(struct ae_record *e, uint32_t key, struct ae_record *value);
int ae_coerce_handler(const struct ae_record *from, uint32_t type, struct ae_record **out, int32_t *err);
void ae_host_release(void *host);
uint32_t ae_size(const struct ae_record *r);
enum { AE_TARGET_CURRENT = 0, AE_TARGET_SELF, AE_TARGET_OTHER, AE_TARGET_NONE };
int ae_target(const struct ae_record *e);
int32_t ae_send_out(uint32_t event, uint32_t reply, int32_t mode, int32_t timeout);
uint32_t s32_ae_special(uint32_t key);
int32_t carbon_ae_dispatch(uint32_t event, uint32_t reply);
int carbon_ae_handler(uint32_t cls, uint32_t id, uint32_t *proc, uint32_t *refcon);

#endif
