#ifndef QT_SORENSON_H
#define QT_SORENSON_H

#include <stdint.h>

struct qt_image;
struct qt_sorenson;

int qt_sorenson_knows(uint32_t type);
int qt_sorenson_available(void);
struct qt_sorenson *qt_sorenson_open(uint32_t type, int width, int height, const uint8_t *desc, uint32_t size);
void qt_sorenson_close(struct qt_sorenson *s);
int32_t qt_sorenson_decode(struct qt_sorenson *s, const uint8_t *data, uint32_t size, struct qt_image *out);

#endif
