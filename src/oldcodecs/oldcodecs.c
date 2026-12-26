#include <libavcodec/avcodec.h>
#include <libavutil/intreadwrite.h>
#include <libavutil/mem.h>
#include <libavutil/pixdesc.h>
#include <stdlib.h>
#include <string.h>

#include "oldcodecs.h"

#define EXPORT __attribute__((visibility("default")))

struct decoder {
    AVCodecContext *context;
    AVPacket *packet;
    AVFrame *frame;
    struct oldcodecs_sound sound;
};

EXPORT void oldcodecs_close(void *decoder)
{
    struct decoder *d = decoder;
    if (!d) return;
    avcodec_free_context(&d->context);
    av_packet_free(&d->packet);
    av_frame_free(&d->frame);
    free(d);
}

static struct decoder *open_decoder(enum AVCodecID id, int width, int height, const uint8_t *extra, uint32_t size)
{
    av_log_set_level(AV_LOG_QUIET);
    const AVCodec *codec = avcodec_find_decoder(id);
    struct decoder *d = calloc(1, sizeof(*d));
    if (!codec || !d || !(d->context = avcodec_alloc_context3(codec)) || !(d->packet = av_packet_alloc()) ||
        !(d->frame = av_frame_alloc()))
        goto failed;
    d->context->width = width;
    d->context->height = height;
    if (extra && size) {
        d->context->extradata = av_mallocz((size_t)size + AV_INPUT_BUFFER_PADDING_SIZE);
        if (!d->context->extradata) goto failed;
        memcpy(d->context->extradata, extra, size);
        d->context->extradata_size = (int)size;
    }
    if (avcodec_open2(d->context, codec, NULL) < 0) goto failed;
    return d;
failed:
    oldcodecs_close(d);
    return NULL;
}

static int decode(struct decoder *d, const uint8_t *data, uint32_t size)
{
    if (!size || size > INT32_MAX - AV_INPUT_BUFFER_PADDING_SIZE || av_new_packet(d->packet, (int)size) < 0) return -1;
    memcpy(d->packet->data, data, size);
    int err = avcodec_send_packet(d->context, d->packet);
    av_packet_unref(d->packet);
    if (err < 0) return -1;
    err = avcodec_receive_frame(d->context, d->frame);
    return err == AVERROR(EAGAIN) ? 0 : err < 0 ? -1 : 1;
}

EXPORT void *oldcodecs_video_open(uint32_t type, int width, int height, const uint8_t *extra, uint32_t size)
{
    enum AVCodecID id = type == MKBETAG('S', 'V', 'Q', '1')   ? AV_CODEC_ID_SVQ1
                        : type == MKBETAG('S', 'V', 'Q', '3') ? AV_CODEC_ID_SVQ3
                                                              : AV_CODEC_ID_NONE;
    return open_decoder(id, width, height, extra, size);
}

EXPORT int oldcodecs_video_decode(void *decoder, const uint8_t *data, uint32_t size, struct oldcodecs_picture *out)
{
    struct decoder *d = decoder;
    int got = decode(d, data, size);
    if (got <= 0) return got;
    const AVPixFmtDescriptor *format = av_pix_fmt_desc_get(d->frame->format);
    if (!format || format->nb_components != 3 || !(format->flags & AV_PIX_FMT_FLAG_PLANAR)) return -1;
    memset(out, 0, sizeof(*out));
    out->width = d->frame->width;
    out->height = d->frame->height;
    out->chroma_x = format->log2_chroma_w;
    out->chroma_y = format->log2_chroma_h;
    out->full_range = d->frame->color_range == AVCOL_RANGE_JPEG || d->frame->format == AV_PIX_FMT_YUVJ420P;
    for (int k = 0; k < 3; ++k) {
        out->planes[k] = d->frame->data[k];
        out->row_bytes[k] = d->frame->linesize[k];
    }
    return 1;
}

/* 'frma' and the format, then the size and tag of a 'QDCA' atom, a version, channels, rate, bits a second, frames in a packet,
   a transform's size and the bytes in a packet, all big-endian */
EXPORT void *oldcodecs_sound_open(uint32_t type, const uint8_t *extra, uint32_t size, struct oldcodecs_sound *out)
{
    int second = type == MKBETAG('Q', 'D', 'M', '2');
    if (!extra || (!second && type != MKBETAG('Q', 'D', 'M', 'C'))) return NULL;
    uint32_t at = 0;
    while (at + 44 <= size && (AV_RB32(extra + at) != MKBETAG('f', 'r', 'm', 'a') || AV_RB32(extra + at + 4) != type)) ++at;
    if (at + 44 > size) return NULL;
    struct decoder *d = open_decoder(second ? AV_CODEC_ID_QDM2 : AV_CODEC_ID_QDMC, 0, 0, extra, size);
    if (!d) return NULL;
    int rate = d->context->sample_rate;
    d->sound.channels = d->context->ch_layout.nb_channels;
    d->sound.rate = rate;
    d->sound.packet_bytes = AV_RB32(extra + at + 40);
    d->sound.packet_frames = second ? AV_RB32(extra + at + 32) / 16 * 16 : rate >= 32000 ? 8192 : rate >= 16000 ? 4096 : 2048;
    if (rate <= 0 || !d->sound.packet_bytes || !d->sound.packet_frames || d->context->sample_fmt != AV_SAMPLE_FMT_S16) {
        oldcodecs_close(d);
        return NULL;
    }
    *out = d->sound;
    return d;
}

EXPORT void oldcodecs_sound_decode(void *decoder, const uint8_t *data, int16_t *out)
{
    struct decoder *d = decoder;
    size_t frames = d->sound.packet_frames, frame = 2 * (size_t)d->sound.channels, got = 0;
    if (decode(d, data, d->sound.packet_bytes) > 0) {
        got = (size_t)d->frame->nb_samples < frames ? (size_t)d->frame->nb_samples : frames;
        memcpy(out, d->frame->data[0], got * frame);
    }
    memset((uint8_t *)out + got * frame, 0, (frames - got) * frame);
}
