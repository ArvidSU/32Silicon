#ifndef S32_ICON_INTERNAL_H
#define S32_ICON_INTERNAL_H

#include <CoreGraphics/CoreGraphics.h>
#include <stdint.h>

struct qrgn;

enum { ICLS_MINI, ICLS_SMALL, ICLS_LARGE, ICLS_HUGE, ICLS_THUMB, ICLS_256, ICLS_512, ICLS_COUNT };
enum { IK_1 = 1, IK_4 = 4, IK_8 = 8, IK_32 = 32, IK_MASK = 0x100, IK_ARGB = 0x200 };
enum { ICON_SLOTS = 18, ICON_TYPES = 22 };

struct icon_type {
    uint32_t type;
    int cls, kind;
    uint32_t bytes, selector;
};

extern const struct icon_type icon_types[ICON_TYPES];

struct icon_px {
    int w, h;
    uint16_t *rgb;
    uint8_t *alpha;
    int mono;
    int bits;
    uint16_t ink[3], paper[3];
};

struct icon_blob {
    uint8_t *bytes;
    uint32_t size;
};

struct icon_src {
    int (*fetch)(struct icon_src *s, int slot, struct icon_blob *out);
    int max_cls;
    int method;
    uint32_t suite, getter, data;
    int cache;
    void *ctx;
};

int icon_slot_of(uint32_t type);
int icon_slot(int cls, int kind);
int icon_class_for(int w, int h, int max_cls);
int icon_class_w(int cls);
int icon_class_h(int cls);
int icon_alloc(struct icon_px *p, int w, int h, int with_rgb);
void icon_free(struct icon_px *p);
void icon_blob_free(struct icon_blob *b);
int icon_port_depth(void);
int icon_pick(struct icon_src *s, int w, int h, int depth, struct icon_px *out);
int icon_pick_mask(struct icon_src *s, int w, int h, struct icon_px *out);
int icon_stretch(const struct icon_px *src, int w, int h, struct icon_px *out);
void icon_align(struct icon_px *p, int align);
void icon_transform(struct icon_px *p, int transform, int default_label);
void icon_ref_transform(struct icon_px *p, int transform, const uint16_t *label_rgb, int in_port);
int icon_draw_port(const struct icon_px *p, const int16_t r[4]);
void icon_draw_cg(CGContextRef cg, CGRect r, const struct icon_px *p, uint32_t flags, int upright);
extern _Thread_local int icon_ref_upright;
CGImageRef icon_px_image(struct icon_px *p);
int icon_cg_flipped(CGContextRef cg);
void icon_region(const struct icon_px *p, int h0, int v0, struct qrgn *out);
int icon_hit_point(const struct icon_px *p, int x, int y);
int icon_hit_rect(const struct icon_px *p, int left, int top, int right, int bottom);
int icon_label_rgb(int n, uint16_t rgb[3]);
int icon_render(struct icon_src *s, int w, int h, int depth, struct icon_px *out);
int icon_render_mask(struct icon_src *s, int w, int h, struct icon_px *out);
int icon_suite_valid(uint32_t h);
uint32_t icon_suite_new(uint32_t signature);
uint32_t icon_suite_slot(uint32_t suite, int slot);
void icon_suite_set_slot(uint32_t suite, int slot, uint32_t h);
uint32_t icon_suite_from_resources(int16_t id, uint32_t selector);
void icon_suite_dispose(uint32_t suite, int data);
uint32_t icon_suite_in_file(int16_t res_file, int16_t id);
uint32_t icon_handle_from(const void *bytes, uint32_t size);
uint32_t icon_family_valid(const uint8_t *p, uint32_t size);
int icon_family_find(const uint8_t *p, uint32_t total, uint32_t type, uint32_t *offset, uint32_t *length);
int icon_family_member(const uint8_t *p, uint32_t total, int slot, struct icon_blob *out);
void icon_family_src(struct icon_src *s, const uint8_t *bytes, uint32_t size, struct icon_blob *holder);
uint8_t *icon_family_put(const uint8_t *p, uint32_t total, uint32_t type, const uint8_t *data, uint32_t n, uint32_t *size);
int icon_pack32(uint32_t type, const uint8_t *raw, uint32_t n, struct icon_blob *out);
int32_t icon_content_draw(CGContextRef cg, CGRect r, int16_t type, uint32_t ref, int16_t align, int16_t transform, int scale);

int icon_ref_retain(uint32_t value);
void icon_ref_release(uint32_t value);
uint32_t icon_ref_for_path(const char *path);
uint32_t icon_ref_for_type(uint32_t creator, uint32_t type);
CGImageRef icon_ref_image(uint32_t value, int side);
CGImageRef icon_handle_image(uint32_t kind, uint32_t h, int w, int height);
CGImageRef icon_menu_image(uint32_t type, uint32_t handle, int16_t number, uint8_t special);
void icon_refs_register(void);

#endif
