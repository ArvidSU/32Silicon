// sdk: 10.6
// framework: Accelerate
#include "vimage_images.h"

/* the last digit differs between versions of vImage */
static void blended(const char *name, vImage_Error error, const vImage_Buffer *top, const vImage_Buffer *bottom, const vImage_Buffer *got,
                    double constant, int premultiplied)
{
    int wrong = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const unsigned char *t = (unsigned char *)top->data + y * (int)top->rowBytes + 4 * x;
            const unsigned char *b = (unsigned char *)bottom->data + y * (int)bottom->rowBytes + 4 * x;
            const unsigned char *g = (unsigned char *)got->data + y * (int)got->rowBytes + 4 * x;
            double ta = t[0] / 255.0 * constant, ba = b[0] / 255.0, alpha = ta + (1 - ta) * ba;
            wrong += fabs(g[0] - 255 * alpha) > 2;
            for (int k = 1; k < 4; ++k)
                wrong += fabs(g[k] - (premultiplied ? t[k] * constant + (1 - ta) * b[k] : (t[k] * ta + (1 - ta) * ba * b[k]) / alpha)) > 2;
        }
    printf("%s %d: %d wrong\n", name, (int)error, wrong);
}

int main(void)
{
    vImage_Buffer a8 = picture8(1), b8 = picture8(1), c8 = image(W, H, 1), argb = picture8(4), out = image(W, H, 4), other = picture8(4), top = image(W, H, 4), bottom = image(W, H, 4);
    vImage_Buffer aF = pictureF(1), cF = image(W, H, 4), argbF = pictureF(4), outF = image(W, H, 16), otherF = pictureF(4);
    vImage_Buffer p[4], pF[4], rgb = image(W, H, 3), s16 = image(W, H, 2), rgbF = image(W, H, 12);
    for (int k = 0; k < 4; ++k) p[k] = image(W, H, 1), pF[k] = image(W, H, 4);
    Pixel_8888 color = {40, 10, 20, 30};
    Pixel_FFFF colorF = {0.1f, 0.2f, 0.3f, 0.4f};
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W * 4; ++x) ((unsigned char *)other.data)[y * (int)other.rowBytes + x] ^= 0x55;
    vImage_Error e;

    e = vImageConvert_ARGB8888toPlanar8(&argb, &p[0], &p[1], &p[2], &p[3], kvImageNoFlags);
    show8("ARGB8888toPlanar8", e, &p[2], 1);
    e = vImageConvert_Planar8toARGB8888(&p[3], &p[2], &p[1], &p[0], &out, 0);
    show8("Planar8toARGB8888", e, &out, 4);
    e = vImageConvert_ARGB8888toRGB888(&argb, &rgb, 0);
    show8("ARGB8888toRGB888", e, &rgb, 3);
    e = vImageConvert_RGB888toARGB8888(&rgb, NULL, 77, &out, false, 0);
    show8("RGB888toARGB8888", e, &out, 4);
    e = vImageConvert_RGB888toARGB8888(&rgb, &a8, 0, &out, true, 0);
    show8("RGB888toARGB8888 premultiplied", e, &out, 4);
    e = vImageConvert_RGB888toPlanar8(&rgb, &p[0], &p[1], &p[2], 0);
    show8("RGB888toPlanar8", e, &p[1], 1);
    e = vImageConvert_Planar8toRGB888(&p[2], &p[1], &p[0], &rgb, 0);
    show8("Planar8toRGB888", e, &rgb, 3);
    e = vImageConvert_ARGB8888toRGB565(&argb, &s16, 0);
    show8("ARGB8888toRGB565", e, &s16, 2);
    e = vImageConvert_RGB565toARGB8888(9, &s16, &out, 0);
    show8("RGB565toARGB8888", e, &out, 4);
    e = vImageConvert_RGB565toPlanar8(&s16, &p[0], &p[1], &p[2], 0);
    show8("RGB565toPlanar8", e, &p[1], 1);
    e = vImageConvert_Planar8toRGB565(&p[0], &p[1], &p[2], &s16, 0);
    show8("Planar8toRGB565", e, &s16, 2);
    e = vImageConvert_ARGB8888toARGB1555(&argb, &s16, 0);
    show8("ARGB8888toARGB1555", e, &s16, 2);
    e = vImageConvert_ARGB1555toARGB8888(&s16, &out, 0);
    show8("ARGB1555toARGB8888", e, &out, 4);
    e = vImageConvert_Planar8toPlanarF(&a8, &cF, 1, 0, 0);
    showF("Planar8toPlanarF", e, &cF, 1);
    e = vImageConvert_PlanarFtoPlanar8(&aF, &c8, 1, 0, 0);
    show8("PlanarFtoPlanar8", e, &c8, 1);
    e = vImageConvert_ARGBFFFFtoPlanarF(&argbF, &pF[0], &pF[1], &pF[2], &pF[3], 0);
    showF("ARGBFFFFtoPlanarF", e, &pF[3], 1);
    e = vImageConvert_PlanarFtoARGBFFFF(&pF[3], &pF[2], &pF[1], &pF[0], &outF, 0);
    showF("PlanarFtoARGBFFFF", e, &outF, 4);
    e = vImageConvert_PlanarFtoRGBFFF(&pF[0], &pF[1], &pF[2], &rgbF, 0);
    showF("PlanarFtoRGBFFF", e, &rgbF, 3);
    e = vImageConvert_FTo16S(&aF, &s16, -0.1f, 0.001f, 0);
    show8("FTo16S", e, &s16, 2);
    e = vImageConvert_16SToF(&s16, &cF, 0.5f, 2, 0);
    showF("16SToF", e, &cF, 1);
    e = vImageConvert_PlanarFtoPlanar16F(&aF, &s16, 0);
    show8("PlanarFtoPlanar16F", e, &s16, 2);
    e = vImageConvert_Planar16FtoPlanarF(&s16, &cF, 0);
    showF("Planar16FtoPlanarF", e, &cF, 1);

    const vImage_Buffer *list[4] = {&p[0], &p[1], &p[2], &p[3]};
    const void *channels[4];
    void *targets[4];
    for (int k = 0; k < 4; ++k) channels[k] = (char *)argb.data + 3 - k, targets[k] = (char *)out.data + (k + 1) % 4;
    e = vImageConvert_ChunkyToPlanar8(channels, list, 4, 4, W, H, argb.rowBytes, 0);
    show8("ChunkyToPlanar8", e, &p[1], 1);
    e = vImageConvert_PlanarToChunky8(list, targets, 4, 4, W, H, out.rowBytes, 0);
    show8("PlanarToChunky8", e, &out, 4);

    e = vImageBufferFill_ARGB8888(&out, color, 0);
    show8("BufferFill_ARGB8888", e, &out, 4);
    e = vImageBufferFill_ARGBFFFF(&outF, colorF, 0);
    showF("BufferFill_ARGBFFFF", e, &outF, 4);
    e = vImageOverwriteChannels_ARGB8888(&a8, &argb, &out, 0x5, 0);
    show8("OverwriteChannels_ARGB8888", e, &out, 4);
    e = vImageOverwriteChannelsWithScalar_ARGB8888(99, &argb, &out, 0x8, 0);
    show8("OverwriteChannelsWithScalar_ARGB8888", e, &out, 4);
    e = vImageOverwriteChannelsWithScalar_PlanarF(0.5f, &cF, 0);
    showF("OverwriteChannelsWithScalar_PlanarF", e, &cF, 1);
    e = vImageOverwriteChannelsWithPixel_ARGB8888(color, &argb, &out, 0x3, 0);
    show8("OverwriteChannelsWithPixel_ARGB8888", e, &out, 4);
    e = vImageSelectChannels_ARGB8888(&argb, &other, &out, 0x6, 0);
    show8("SelectChannels_ARGB8888", e, &out, 4);
    const uint8_t order[4] = {3, 2, 1, 0};
    e = vImagePermuteChannels_ARGB8888(&argb, &out, order, 0);
    show8("PermuteChannels_ARGB8888", e, &out, 4);
    e = vImagePermuteChannels_ARGBFFFF(&argbF, &outF, order, 0);
    showF("PermuteChannels_ARGBFFFF", e, &outF, 4);
    e = vImageClip_PlanarF(&aF, &cF, 0.7f, 0.2f, 0);
    showF("Clip_PlanarF", e, &cF, 1);
    vImagePremultiplyData_ARGB8888(&argb, &top, 0);
    vImagePremultiplyData_ARGB8888(&other, &bottom, 0);
    e = vImageFlatten_ARGB8888ToRGB888(&top, &rgb, color, true, 0);
    show8("Flatten_ARGB8888ToRGB888", e, &rgb, 3);

    e = vImageAlphaBlend_ARGB8888(&argb, &other, &out, 0);
    blended("AlphaBlend_ARGB8888", e, &argb, &other, &out, 1, 0);
    e = vImageAlphaBlend_Planar8(&a8, &b8, &p[0], &p[1], &p[2], &c8, 0);
    show8("AlphaBlend_Planar8", e, &c8, 1);
    e = vImageAlphaBlend_ARGBFFFF(&argbF, &otherF, &outF, 0);
    showF("AlphaBlend_ARGBFFFF", e, &outF, 4);
    e = vImagePremultipliedAlphaBlend_ARGB8888(&top, &bottom, &out, 0);
    show8("PremultipliedAlphaBlend_ARGB8888", e, &out, 4);
    e = vImagePremultipliedConstAlphaBlend_ARGB8888(&top, 128, &bottom, &out, 0);
    blended("PremultipliedConstAlphaBlend_ARGB8888", e, &top, &bottom, &out, 128 / 255.0, 1);
    e = vImagePremultipliedConstAlphaBlend_PlanarF(&aF, 0.5f, &aF, &aF, &cF, 0);
    showF("PremultipliedConstAlphaBlend_PlanarF", e, &cF, 1);
    e = vImageAlphaBlend_NonpremultipliedToPremultiplied_ARGB8888(&argb, &other, &out, 0);
    show8("NonpremultipliedToPremultiplied_ARGB8888", e, &out, 4);
    e = vImagePremultiplyData_ARGB8888(&argb, &out, 0);
    show8("PremultiplyData_ARGB8888", e, &out, 4);
    e = vImageUnpremultiplyData_ARGB8888(&out, &out, 0);
    show8("UnpremultiplyData_ARGB8888", e, &out, 4);
    e = vImagePremultiplyData_RGBA8888(&argb, &out, 0);
    show8("PremultiplyData_RGBA8888", e, &out, 4);
    e = vImagePremultiplyData_Planar8(&a8, &b8, &c8, 0);
    show8("PremultiplyData_Planar8", e, &c8, 1);
    e = vImageUnpremultiplyData_RGBAFFFF(&argbF, &outF, 0);
    printf("UnpremultiplyData_RGBAFFFF %d\n", (int)e);
    e = vImageClipToAlpha_ARGB8888(&argb, &out, 0);
    show8("ClipToAlpha_ARGB8888", e, &out, 4);
    e = vImageClipToAlpha_PlanarF(&aF, &pF[0], &cF, 0);
    showF("ClipToAlpha_PlanarF", e, &cF, 1);

    vImage_Buffer large = image(W + 4, H + 4, 1);
    printf("larger than the source %d\n", vImageConvert_Planar8toPlanarF(&a8, &large, 1, 0, 0) != 0);
    return 0;
}
