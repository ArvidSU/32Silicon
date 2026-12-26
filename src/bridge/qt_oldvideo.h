#ifndef QT_OLDVIDEO_H
#define QT_OLDVIDEO_H

#include <stdint.h>

struct qt_image;
struct qt_old;

int qt_old_knows(uint32_t type);
struct qt_old *qt_old_open(uint32_t type, int width, int height, const uint8_t *desc, uint32_t size);
void qt_old_close(struct qt_old *o);
int32_t qt_old_decode(struct qt_old *o, const uint8_t *data, uint32_t size, struct qt_image *out);
int32_t qt_rle_encode(const struct qt_image *img, const struct qt_image *before, int depth, uint8_t **data, uint32_t *size, int *similarity);

#endif
