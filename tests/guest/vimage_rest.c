// sdk: 10.6
#include "vimage_images.h"

/* results that depend on the rounding of a library's version: the average and a pixel, in coarse steps */
static void near8(const char *name, vImage_Error error, const vImage_Buffer *b, int channels)
{
    double sum = 0;
    const unsigned char *p = b->data, *m = p + (int)b->height / 2 * (int)b->rowBytes + (int)b->width / 2 * channels;
    for (int y = 0; y < (int)b->height; ++y)
        for (int x = 0; x < (int)b->width * channels; ++x) sum += p[y * (int)b->rowBytes + x];
    printf("%s %d: average %.0f middle", name, (int)error, sum / (double)(b->width * b->height) / channels);
    for (int k = 0; k < channels; ++k) printf(" %d", (m[k] + 4) / 8);
    printf("\n");
}

#define TO8(call, channels) do { vImage_Buffer d = image(W, H, channels); vImage_Error e = call; show8(#call, e, &d, channels); free(d.data); } while (0);
#define NEAR(call, channels) do { vImage_Buffer d = image(W, H, channels); vImage_Error e = call; near8(#call, e, &d, channels); free(d.data); } while (0);
#define TOF(call, channels) do { vImage_Buffer d = image(W, H, 4 * (channels)); vImage_Error e = call; showF(#call, e, &d, channels); free(d.data); } while (0);

static vImage_Buffer a8, p8, q8, r8, aF, pF, qF, rF;
static Pixel_8888 back8 = {255, 10, 20, 30};
static Pixel_FFFF backF = {1, 0.1f, 0.2f, 0.3f};
static vImage_AffineTransform turn = {0.9f, 0.2f, -0.2f, 0.9f, 1.5f, -0.5f};
enum { EDGE = kvImageEdgeExtend, BACK = kvImageBackgroundColorFill };

/* no edges inside: only where the points go matters, not which filter a version uses */
static vImage_Buffer smooth(int channels, int floats)
{
    vImage_Buffer b = image(W, H, channels * (floats ? 4 : 1));
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W * channels; ++x) {
            int v = 20 + 6 * (x / channels) + 9 * y + 8 * (x % channels);
            char *row = (char *)b.data + y * (int)b.rowBytes;
            if (floats) ((float *)row)[x] = (float)v / 255;
            else row[x] = (char)v;
        }
    return b;
}

static void resampling(void)
{
    vImage_Buffer a8 = smooth(4, 0), p8 = smooth(1, 0), aF = smooth(4, 1), pF = smooth(1, 1);
    NEAR(vImageAffineWarp_Planar8(&p8, &d, NULL, &turn, 7, BACK), 1) NEAR(vImageAffineWarp_ARGB8888(&a8, &d, NULL, &turn, back8, BACK), 4) TOF(vImageAffineWarp_ARGBFFFF(&aF, &d, NULL, &turn, backF, BACK), 4)
    NEAR(vImageRotate_Planar8(&p8, &d, NULL, 0.5f, 7, BACK), 1) NEAR(vImageRotate_ARGB8888(&a8, &d, NULL, 0.5f, back8, BACK), 4) TOF(vImageRotate_PlanarF(&pF, &d, NULL, 0.5f, 0.1f, BACK), 1)
    ResamplingFilter f = vImageNewResamplingFilter(1, 0);
    NEAR(vImageHorizontalShear_Planar8(&p8, &d, 0, 0, 1, 0.3f, f, 7, BACK), 1) NEAR(vImageHorizontalShear_ARGB8888(&a8, &d, 0, 0, 1, 0.3f, f, back8, BACK), 4) TOF(vImageHorizontalShear_ARGBFFFF(&aF, &d, 0, 0, 1, 0.3f, f, backF, BACK), 4)
    NEAR(vImageVerticalShear_Planar8(&p8, &d, 0, 0, 1, 0.3f, f, 7, BACK), 1) NEAR(vImageVerticalShear_ARGB8888(&a8, &d, 0, 0, 1, 0.3f, f, back8, BACK), 4) TOF(vImageVerticalShear_ARGBFFFF(&aF, &d, 0, 0, 1, 0.3f, f, backF, BACK), 4)
    TOF(vImageVerticalShear_PlanarF(&pF, &d, 0, 0, 1, 0.3f, f, 0.1f, EDGE), 1)
    vImageDestroyResamplingFilter(f);
    vImage_Buffer d = image(W * 2, H * 2, 16);
    vImage_Error e = vImageScale_ARGBFFFF(&aF, &d, NULL, 0);
    showF("vImageScale_ARGBFFFF", e, &d, 4);
}

static void geometry(void)
{
    TO8(vImageHorizontalReflect_Planar8(&p8, &d, 0), 1) TOF(vImageHorizontalReflect_PlanarF(&pF, &d, 0), 1) TOF(vImageHorizontalReflect_ARGBFFFF(&aF, &d, 0), 4)
    TO8(vImageVerticalReflect_ARGB8888(&a8, &d, 0), 4) TOF(vImageVerticalReflect_PlanarF(&pF, &d, 0), 1) TOF(vImageVerticalReflect_ARGBFFFF(&aF, &d, 0), 4)
    TO8(vImageRotate90_Planar8(&p8, &d, 2, 7, BACK), 1) TO8(vImageRotate90_Planar8(&p8, &d, 1, 7, BACK), 1) TOF(vImageRotate90_ARGBFFFF(&aF, &d, 3, backF, BACK), 4)
}

static void alpha(void)
{
    vImage_Buffer m8 = image(W, H, 1);
    vImagePremultiplyData_Planar8(&p8, &q8, &m8, 0);
    TOF(vImageAlphaBlend_NonpremultipliedToPremultiplied_ARGBFFFF(&aF, &aF, &d, 0), 4) TO8(vImageAlphaBlend_NonpremultipliedToPremultiplied_Planar8(&p8, &q8, &r8, &d, 0), 1) TOF(vImageAlphaBlend_NonpremultipliedToPremultiplied_PlanarF(&pF, &qF, &rF, &d, 0), 1)
    TOF(vImageAlphaBlend_PlanarF(&pF, &qF, &rF, &qF, &pF, &d, 0), 1)
    TOF(vImagePremultipliedAlphaBlend_ARGBFFFF(&aF, &aF, &d, 0), 4) NEAR(vImagePremultipliedAlphaBlend_Planar8(&p8, &q8, &r8, &d, 0), 1) TOF(vImagePremultipliedAlphaBlend_PlanarF(&pF, &qF, &rF, &d, 0), 1)
    TOF(vImagePremultipliedConstAlphaBlend_ARGBFFFF(&aF, 0.5f, &aF, &d, 0), 4) NEAR(vImagePremultipliedConstAlphaBlend_Planar8(&m8, 128, &q8, &r8, &d, 0), 1)
    TOF(vImagePremultiplyData_ARGBFFFF(&aF, &d, 0), 4) TOF(vImagePremultiplyData_PlanarF(&pF, &qF, &d, 0), 1) TOF(vImagePremultiplyData_RGBAFFFF(&aF, &d, 0), 4)
    TO8(vImageUnpremultiplyData_RGBA8888(&a8, &d, 0), 4) TO8(vImageUnpremultiplyData_Planar8(&p8, &q8, &d, 0), 1)
    vImage_Buffer opaque = pictureF(4), plain = pictureF(1);
    for (int k = 0; k < H; ++k) for (int x = 0; x < W; ++x) ((float *)((char *)opaque.data + k * (int)opaque.rowBytes))[4 * x] = 0.5f, ((float *)((char *)plain.data + k * (int)plain.rowBytes))[x] = 0.25f;
    TOF(vImageUnpremultiplyData_ARGBFFFF(&opaque, &d, 0), 4) TOF(vImageUnpremultiplyData_PlanarF(&pF, &plain, &d, 0), 1)
    TO8(vImageClipToAlpha_Planar8(&p8, &q8, &d, 0), 1) TOF(vImageClipToAlpha_ARGBFFFF(&opaque, &d, 0), 4)
    vImage_Buffer rgb = image(W, H, 12);
    vImage_Error e = vImageFlatten_ARGBFFFFToRGBFFF(&opaque, &rgb, backF, false, 0);
    showF("vImageFlatten_ARGBFFFFToRGBFFF", e, &rgb, 3);
    TOF(vImageOverwriteChannelsWithPixel_ARGBFFFF(backF, &aF, &d, 5, 0), 4) TOF(vImageOverwriteChannelsWithScalar_ARGBFFFF(0.7f, &aF, &d, 8, 0), 4) TO8(vImageOverwriteChannelsWithScalar_Planar8(9, &d, 0), 1)
    TOF(vImageOverwriteChannels_ARGBFFFF(&qF, &aF, &d, 2, 0), 4) TOF(vImageSelectChannels_ARGBFFFF(&opaque, &aF, &d, 9, 0), 4)
}

static float cube(float x) { return x * x * x; }

static void conversions(void)
{
    vImage_Buffer sixteen = image(W, H, 2), back = image(W, H, 4), packed = image(W, H, 2), d[4], e[3];
    for (int k = 0; k < 4; ++k) d[k] = image(W, H, 1);
    for (int k = 0; k < 3; ++k) e[k] = image(W, H, 4);
    show8("vImageConvert_FTo16U", vImageConvert_FTo16U(&pF, &sixteen, 0, 1.0f / 65535, 0), &sixteen, 2);
    showF("vImageConvert_16UToF", vImageConvert_16UToF(&sixteen, &back, 0.5f, 1.0f / 65535, 0), &back, 1);
    show8("vImageConvert_16UToPlanar8", vImageConvert_16UToPlanar8(&sixteen, &d[0], 0), &d[0], 1);
    show8("vImageConvert_Planar8To16U", vImageConvert_Planar8To16U(&p8, &sixteen, 0), &sixteen, 2);
    show8("vImageConvert_Planar8toARGB1555", vImageConvert_Planar8toARGB1555(&p8, &q8, &r8, &p8, &packed, 0), &packed, 2);
    vImage_Error r = vImageConvert_ARGB1555toPlanar8(&packed, &d[0], &d[1], &d[2], &d[3], 0);
    show8("vImageConvert_ARGB1555toPlanar8", r, &d[0], 1), show8("red", r, &d[1], 1), show8("blue", r, &d[3], 1);
    vImage_Buffer chunky = pictureF(3);
    r = vImageConvert_RGBFFFtoPlanarF(&chunky, &e[0], &e[1], &e[2], 0);
    showF("vImageConvert_RGBFFFtoPlanarF", r, &e[1], 1);
    const void *from[3] = {chunky.data, (char *)chunky.data + 4, (char *)chunky.data + 8};
    const vImage_Buffer *planes[3] = {&e[2], &e[1], &e[0]};
    r = vImageConvert_ChunkyToPlanarF(from, planes, 3, 12, W, H, chunky.rowBytes, 0);
    showF("vImageConvert_ChunkyToPlanarF", r, &e[2], 1);
    void *to[3] = {chunky.data, (char *)chunky.data + 4, (char *)chunky.data + 8};
    r = vImageConvert_PlanarToChunkyF(planes, to, 3, 12, W, H, chunky.rowBytes, 0);
    showF("vImageConvert_PlanarToChunkyF", r, &chunky, 3);
    GammaFunction g = vImageCreateGammaFunction(2.2f, kvImageGamma_UseGammaValue, 0);
    showF("vImageGamma_Planar8toPlanarF", vImageGamma_Planar8toPlanarF(&p8, &back, g, 0), &back, 1);
    near8("vImageGamma_PlanarFtoPlanar8", vImageGamma_PlanarFtoPlanar8(&pF, &d[0], g, 0), &d[0], 1);
    vImageDestroyGammaFunction(g);
    static float table[256];
    static Pixel_8 bytes[4096];
    for (int k = 0; k < 256; ++k) table[k] = cube((float)k / 255);
    for (int k = 0; k < 4096; ++k) bytes[k] = (Pixel_8)(255 - k / 16);
    showF("vImageInterpolatedLookupTable_PlanarF", vImageInterpolatedLookupTable_PlanarF(&pF, &back, table, 256, 1, 0, 0), &back, 1);
    show8("vImageLookupTable_PlanarFtoPlanar8", vImageLookupTable_PlanarFtoPlanar8(&pF, &d[0], bytes, 0), &d[0], 1);
    float low[3] = {0, 1, 0}, high[3] = {0.25f, 0.5f, 0.25f}, one[2] = {1, 1}, bounds[3] = {0, 0.5f, 1};
    const float *top[2] = {low, high}, *bottom[2] = {one, one};
    showF("vImagePiecewisePolynomial_Planar8toPlanarF", vImagePiecewisePolynomial_Planar8toPlanarF(&p8, &back, top, bounds, 2, 1, 0), &back, 1);
    near8("vImagePiecewisePolynomial_PlanarFtoPlanar8", vImagePiecewisePolynomial_PlanarFtoPlanar8(&pF, &d[0], top, bounds, 2, 1, 0), &d[0], 1);
    showF("vImagePiecewiseRational_PlanarF", vImagePiecewiseRational_PlanarF(&pF, &back, top, bottom, bounds, 2, 1, 1, 0), &back, 1);
    float matrix[16] = {0.5f, 0, 0, 0, 0, 1, 0, 0, 0, 0.25f, 1, 0, 0.1f, 0, 0, 1}, before[4] = {0, 0.1f, 0, 0}, after[4] = {0.2f, 0, 0, 0};
    vImage_Buffer wide = image(W, H, 16);
    showF("vImageMatrixMultiply_ARGBFFFF", vImageMatrixMultiply_ARGBFFFF(&aF, &wide, matrix, before, after, 0), &wide, 4);
    const vImage_Buffer *in[2] = {&pF, &qF}, *out[1] = {&back};
    showF("vImageMatrixMultiply_PlanarF", vImageMatrixMultiply_PlanarF(in, out, 2, 1, matrix, NULL, after, 0), &back, 1);
    static unsigned char rows[4][13] = {{1, 10, 20, 30, 40, 50, 60, 1, 2, 3, 4, 5, 6}, {2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, {3, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5}, {4, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 1, 2}};
    vImage_Buffer png = {rows, 4, 4, 13};
    show8("vImagePNGDecompressionFilter", vImagePNGDecompressionFilter(&png, 0, 4, 24, 0, kvImage_PNG_FILTER_VALUE_SUB, 0), &png, 3);
}

static void neighbours(void)
{
    static const unsigned char hat8[9] = {5, 3, 5, 3, 0, 3, 5, 3, 5};
    static const float hatF[9] = {0.05f, 0.03f, 0.05f, 0.03f, 0, 0.03f, 0.05f, 0.03f, 0.05f}, blurF[9] = {0.0625f, 0.125f, 0.0625f, 0.125f, 0.25f, 0.125f, 0.0625f, 0.125f, 0.0625f}, edgeF[9] = {0, -1, 0, -1, 5, -1, 0, -1, 0};
    static const int16_t blur[9] = {1, 2, 1, 2, 4, 2, 1, 2, 1};
    TO8(vImageErode_Planar8(&p8, &d, 0, 0, hat8, 3, 3, 0), 1) TOF(vImageErode_ARGBFFFF(&aF, &d, 0, 0, hatF, 3, 3, 0), 4) TO8(vImageDilate_ARGB8888(&a8, &d, 0, 0, hat8, 3, 3, 0), 4)
    TOF(vImageDilate_ARGBFFFF(&aF, &d, 0, 0, hatF, 3, 3, 0), 4) TOF(vImageDilate_PlanarF(&pF, &d, 0, 0, hatF, 3, 3, 0), 1)
    TO8(vImageMax_ARGB8888(&a8, &d, NULL, 0, 0, 3, 5, 0), 4) TOF(vImageMax_ARGBFFFF(&aF, &d, NULL, 0, 0, 3, 5, 0), 4) TOF(vImageMax_PlanarF(&pF, &d, NULL, 0, 0, 3, 5, 0), 1)
    TO8(vImageMin_ARGB8888(&a8, &d, NULL, 0, 0, 3, 5, 0), 4) TO8(vImageMin_Planar8(&p8, &d, NULL, 0, 0, 3, 5, 0), 1) TOF(vImageMin_PlanarF(&pF, &d, NULL, 0, 0, 3, 5, 0), 1)
    NEAR(vImageBoxConvolve_Planar8(&p8, &d, NULL, 0, 0, 3, 3, 0, EDGE), 1) NEAR(vImageTentConvolve_ARGB8888(&a8, &d, NULL, 0, 0, 3, 3, back8, EDGE), 4)
    NEAR(vImageConvolveWithBias_ARGB8888(&a8, &d, NULL, 0, 0, blur, 3, 3, 16, 160, back8, BACK), 4) TOF(vImageConvolveWithBias_ARGBFFFF(&aF, &d, NULL, 0, 0, blurF, 3, 3, 0.1f, backF, BACK), 4)
    const float *kernels[4] = {blurF, edgeF, blurF, edgeF};
    float biases[4] = {0, 0.1f, 0.2f, 0};
    TOF(vImageConvolveMultiKernel_ARGBFFFF(&aF, &d, NULL, 0, 0, kernels, 3, 3, biases, backF, EDGE), 4)
    NEAR(vImageRichardsonLucyDeConvolve_Planar8(&p8, &d, NULL, 0, 0, blur, blur, 3, 3, 3, 3, 16, 16, 7, 2, EDGE), 1) NEAR(vImageRichardsonLucyDeConvolve_ARGB8888(&a8, &d, NULL, 0, 0, blur, blur, 3, 3, 3, 3, 16, 16, back8, 2, EDGE), 4)
    TOF(vImageRichardsonLucyDeConvolve_ARGBFFFF(&aF, &d, NULL, 0, 0, blurF, blurF, 3, 3, 3, 3, backF, 2, EDGE), 4)
    vImage_Buffer d = image(W, H, 4);
    printf("room needed: histogram %d minmax %d\n", (int)vImageGetMinimumTempBufferSizeForHistogram(&a8, &d, 256, 0, 4) >= 0, (int)vImageGetMinimumTempBufferSizeForMinMax(&a8, &d, 3, 3, 0, 4) >= 0);
}

static void histograms(void)
{
    static vImagePixelCount bins[4][256], wanted[4][256];
    vImagePixelCount *four[4] = {bins[0], bins[1], bins[2], bins[3]};
    const vImagePixelCount *desired[4] = {wanted[0], wanted[1], wanted[2], wanted[3]};
    vImage_Error e = vImageHistogramCalculation_ARGBFFFF(&aF, four, 8, 0, 1, 0);
    printf("vImageHistogramCalculation_ARGBFFFF %d:", (int)e);
    for (int k = 0; k < 8; ++k) printf(" %d/%d", (int)bins[0][k], (int)bins[3][k]);
    printf("\n");
    for (int c = 0; c < 4; ++c) for (int k = 0; k < 256; ++k) wanted[c][k] = (vImagePixelCount)(k < 128 ? 1 : 0);
    unsigned low[4] = {5, 5, 5, 5}, high[4] = {5, 5, 5, 5};
    TO8(vImageContrastStretch_Planar8(&p8, &d, 0), 1) TOF(vImageContrastStretch_PlanarF(&pF, &d, NULL, 256, 0, 1, 0), 1) TOF(vImageContrastStretch_ARGBFFFF(&aF, &d, NULL, 256, 0, 1, 0), 4)
    NEAR(vImageEndsInContrastStretch_Planar8(&p8, &d, 5, 5, 0), 1) TOF(vImageEndsInContrastStretch_PlanarF(&pF, &d, NULL, 5, 5, 256, 0, 1, 0), 1) TOF(vImageEndsInContrastStretch_ARGBFFFF(&aF, &d, NULL, low, high, 256, 0, 1, 0), 4)
    NEAR(vImageEqualization_ARGB8888(&a8, &d, 0), 4) TOF(vImageEqualization_PlanarF(&pF, &d, NULL, 256, 0, 1, 0), 1) TOF(vImageEqualization_ARGBFFFF(&aF, &d, NULL, 256, 0, 1, 0), 4)
    NEAR(vImageHistogramSpecification_ARGB8888(&a8, &d, desired, 0), 4) TOF(vImageHistogramSpecification_PlanarF(&pF, &d, NULL, wanted[0], 256, 0, 1, 0), 1) TOF(vImageHistogramSpecification_ARGBFFFF(&aF, &d, NULL, desired, 256, 0, 1, 0), 4)
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    a8 = picture8(4), p8 = picture8(1), q8 = picture8(1), r8 = picture8(1), aF = pictureF(4), pF = pictureF(1), qF = pictureF(1), rF = pictureF(1);
    vImageHorizontalReflect_Planar8(&p8, &q8, 0), vImageVerticalReflect_Planar8(&p8, &r8, 0);
    vImageHorizontalReflect_PlanarF(&pF, &qF, 0), vImageVerticalReflect_PlanarF(&pF, &rF, 0);
    geometry();
    resampling();
    alpha();
    conversions();
    neighbours();
    histograms();
    return 0;
}
