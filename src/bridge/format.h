#ifndef S32_FORMAT_H
#define S32_FORMAT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

struct gva {
    uint32_t p;
};

struct s32_buffer {
    char *data;
    size_t length;
    size_t capacity;
    char inline_space[256];
};

void s32_buffer_init(struct s32_buffer *b);
void s32_buffer_append(struct s32_buffer *b, const char *text, size_t length);
void s32_buffer_free(struct s32_buffer *b);

void s32_format(struct s32_buffer *out, const char *format, struct gva *va);
void s32_format_log(struct s32_buffer *out, const char *format, struct gva *va);
int s32_scan_string(const char *input, const char *format, struct gva *va);
int s32_scan_file(FILE *file, const char *format, struct gva *va);
int s32_scan_wide(uint32_t input, FILE *file, uint32_t format, struct gva *va);

FILE *bridge_host_file(uint32_t guest);
size_t s32_wide_length(uint32_t s);
void s32_wide_to_utf8(uint32_t s, size_t count, struct s32_buffer *out);
size_t s32_utf8_decode(const unsigned char *in, size_t length, uint32_t *out, size_t capacity);
uint32_t bridge_guest_file(FILE *host);

#endif
