// sdk: 10.6
// framework: Accelerate
#include "vimage_images.h"

static int calls, user_seen = 1;

static void tent(const float *x, float *y, unsigned long count, void *user)
{
    ++calls;
    user_seen &= user == &calls;
    for (unsigned long k = 0; k < count; ++k) y[k] = fabsf(x[k]) < 1 ? 1 - fabsf(x[k]) : 0;
}

int main(void)
{
    vImage_Buffer a8 = picture8(1), c8 = image(W, H, 1), argb = picture8(4), out = image(W, H, 4);
    vImage_Buffer aF = pictureF(1), cF = image(W, H, 4), argbF = pictureF(4), outF = image(W, H, 16);
    vImage_Buffer half = image(W / 2, H / 2, 1), halfF = image(W / 2, H / 2, 4), small = image(W / 2, H / 2, 4), turned = image(H, W, 4);
    Pixel_8888 back = {1, 2, 3, 4};
    Pixel_FFFF backF = {0.1f, 0.2f, 0.3f, 0.4f};
    vImage_Error e;

    const int16_t blur[9] = {1, 2, 1, 2, 4, 2, 1, 2, 1};
    const float blurF[9] = {0.0625f, 0.125f, 0.0625f, 0.125f, 0.25f, 0.125f, 0.0625f, 0.125f, 0.0625f};
    e = vImageConvolve_Planar8(&a8, &c8, NULL, 0, 0, blur, 3, 3, 16, 0, kvImageEdgeExtend);
    show8("Convolve_Planar8", e, &c8, 1);
    e = vImageConvolve_PlanarF(&aF, &cF, NULL, 0, 0, blurF, 3, 3, 0, kvImageEdgeExtend);
    showF("Convolve_PlanarF", e, &cF, 1);
    e = vImageConvolve_ARGB8888(&argb, &out, NULL, 0, 0, blur, 3, 3, 16, back, kvImageBackgroundColorFill);
    show8("Convolve_ARGB8888", e, &out, 4);
    e = vImageConvolve_ARGBFFFF(&argbF, &outF, NULL, 0, 0, blurF, 3, 3, backF, kvImageBackgroundColorFill);
    showF("Convolve_ARGBFFFF", e, &outF, 4);
    e = vImageConvolveWithBias_Planar8(&a8, &c8, NULL, 0, 0, blur, 3, 3, 32, 640, 0, kvImageEdgeExtend);
    show8("ConvolveWithBias_Planar8", e, &c8, 1);
    e = vImageConvolveWithBias_PlanarF(&aF, &cF, NULL, 0, 0, blurF, 3, 3, 0.25f, 0, kvImageEdgeExtend);
    showF("ConvolveWithBias_PlanarF", e, &cF, 1);
    const int16_t same[9] = {0, 0, 0, 0, 1, 0, 0, 0, 0}, *kernels[4] = {same, blur, same, blur};
    const int32_t divisors[4] = {1, 16, 2, 16}, biases[4] = {0, 0, 20, 160};
    e = vImageConvolveMultiKernel_ARGB8888(&argb, &out, NULL, 0, 0, kernels, 3, 3, divisors, biases, back, kvImageEdgeExtend);
    show8("ConvolveMultiKernel_ARGB8888", e, &out, 4);
    e = vImageBoxConvolve_ARGB8888(&argb, &out, NULL, 0, 0, 3, 3, back, kvImageEdgeExtend);
    printf("BoxConvolve_ARGB8888 %d\n", (int)e);
    e = vImageTentConvolve_Planar8(&a8, &c8, NULL, 0, 0, 3, 3, 0, kvImageEdgeExtend);
    printf("TentConvolve_Planar8 %d\n", (int)e);
    printf("even kernel %d no edge %d\n", (int)vImageConvolve_Planar8(&a8, &c8, NULL, 0, 0, blur, 2, 2, 16, 0, kvImageEdgeExtend),
           (int)vImageConvolve_Planar8(&a8, &c8, NULL, 0, 0, blur, 3, 3, 16, 0, 0));
    e = vImageRichardsonLucyDeConvolve_PlanarF(&aF, &cF, NULL, 0, 0, blurF, NULL, 3, 3, 0, 0, 0, 2, kvImageEdgeExtend);
    printf("RichardsonLucyDeConvolve_PlanarF %d\n", (int)e);

    const unsigned char shape[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    const float shapeF[9] = {0};
    e = vImageDilate_Planar8(&a8, &c8, 0, 0, shape, 3, 3, 0);
    show8("Dilate_Planar8", e, &c8, 1);
    e = vImageErode_ARGB8888(&argb, &out, 0, 0, shape, 3, 3, 0);
    show8("Erode_ARGB8888", e, &out, 4);
    e = vImageErode_PlanarF(&aF, &cF, 0, 0, shapeF, 3, 3, 0);
    showF("Erode_PlanarF", e, &cF, 1);
    e = vImageMax_Planar8(&a8, &c8, NULL, 0, 0, 3, 5, 0);
    show8("Max_Planar8", e, &c8, 1);
    e = vImageMin_ARGBFFFF(&argbF, &outF, NULL, 0, 0, 3, 3, 0);
    showF("Min_ARGBFFFF", e, &outF, 4);

    vImagePixelCount red[256], green[256], blue[256], alpha[256], *four[4] = {alpha, red, green, blue};
    unsigned total = 0, mixed = 0;
    e = vImageHistogramCalculation_Planar8(&a8, red, 0);
    for (int k = 0; k < 256; ++k) total += (unsigned)red[k], mixed = mixed * 31 + (unsigned)red[k];
    printf("HistogramCalculation_Planar8 %d: %u %08x\n", (int)e, total, mixed);
    e = vImageHistogramCalculation_ARGB8888(&argb, four, 0);
    for (int k = total = mixed = 0; k < 256; ++k) total += (unsigned)(red[k] + green[k] + blue[k] + alpha[k]), mixed = mixed * 31 + (unsigned)(alpha[k] + 3 * blue[k]);
    printf("HistogramCalculation_ARGB8888 %d: %u %08x\n", (int)e, total, mixed);
    e = vImageHistogramCalculation_PlanarF(&aF, red, 8, 0, 1, 0);
    printf("HistogramCalculation_PlanarF %d:", (int)e);
    for (int k = 0; k < 8; ++k) printf(" %d", (int)red[k]);
    printf("\n");
    e = vImageEqualization_Planar8(&a8, &c8, 0);
    printf("Equalization_Planar8 %d\n", (int)e);
    e = vImageContrastStretch_ARGB8888(&argb, &out, 0);
    printf("ContrastStretch_ARGB8888 %d\n", (int)e);
    for (int k = 0; k < 256; ++k) red[k] = k < 128;
    e = vImageHistogramSpecification_Planar8(&a8, &c8, red, 0);
    int highest = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) highest = fmax(highest, ((unsigned char *)c8.data)[y * (int)c8.rowBytes + x]);
    printf("HistogramSpecification_Planar8 %d highest %d\n", (int)e, highest);
    const unsigned lowest[4] = {5, 5, 5, 5}, most[4] = {5, 5, 5, 5};
    printf("EndsInContrastStretch_ARGB8888 %d\n", (int)vImageEndsInContrastStretch_ARGB8888(&argb, &out, lowest, most, 0));

    Pixel_8 table[256], tables[4][256];
    Pixel_F tableF[256];
    for (int k = 0; k < 256; ++k) {
        table[k] = (Pixel_8)(255 - k);
        tableF[k] = (float)k / 100;
        for (int i = 0; i < 4; ++i) tables[i][k] = (Pixel_8)(k * (i + 1));
    }
    e = vImageTableLookUp_Planar8(&a8, &c8, table, 0);
    show8("TableLookUp_Planar8", e, &c8, 1);
    e = vImageTableLookUp_ARGB8888(&argb, &out, tables[0], tables[1], NULL, tables[3], 0);
    show8("TableLookUp_ARGB8888", e, &out, 4);
    e = vImageLookupTable_Planar8toPlanarF(&a8, &cF, tableF, 0);
    showF("LookupTable_Planar8toPlanarF", e, &cF, 1);
    const int16_t matrix[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 2};
    const int32_t after[4] = {0, 2, 4, 6};
    e = vImageMatrixMultiply_ARGB8888(&argb, &out, matrix, 2, NULL, after, 0);
    show8("MatrixMultiply_ARGB8888", e, &out, 4);
    const vImage_Buffer *from[2] = {&a8, &c8}, *to[1] = {&c8};
    const int16_t weights[2] = {1, 3};
    e = vImageMatrixMultiply_Planar8(from, to, 2, 1, weights, 4, NULL, NULL, 0);
    show8("MatrixMultiply_Planar8", e, &c8, 1);
    GammaFunction gamma = vImageCreateGammaFunction(2, kvImageGamma_UseGammaValue, 0);
    e = vImageGamma_PlanarF(&aF, &cF, gamma, 0);
    printf("Gamma %d ", gamma != NULL);
    showF("Gamma_PlanarF", e, &cF, 1);
    vImageDestroyGammaFunction(gamma);
    const float low3[3] = {1, 2, 0}, high3[3] = {0, 1, 3}, *coefficients[2] = {low3, high3}, boundaries[3] = {0, 0.5f, 1};
    e = vImagePiecewisePolynomial_PlanarF(&aF, &cF, coefficients, boundaries, 2, 1, 0);
    showF("PiecewisePolynomial_PlanarF", e, &cF, 1);

    e = vImageHorizontalReflect_ARGB8888(&argb, &out, 0);
    show8("HorizontalReflect_ARGB8888", e, &out, 4);
    e = vImageVerticalReflect_Planar8(&a8, &c8, 0);
    show8("VerticalReflect_Planar8", e, &c8, 1);
    e = vImageRotate90_ARGB8888(&argb, &turned, kRotate90DegreesClockwise, back, 0);
    show8("Rotate90_ARGB8888", e, &turned, 4);
    e = vImageRotate90_PlanarF(&aF, &cF, kRotate180DegreesClockwise, 0, 0);
    showF("Rotate90_PlanarF", e, &cF, 1);
    e = vImageScale_Planar8(&a8, &half, NULL, 0);
    printf("Scale_Planar8 %d\n", (int)e);
    e = vImageScale_PlanarF(&aF, &halfF, NULL, 0);
    showF("Scale_PlanarF", e, &halfF, 1);
    e = vImageScale_ARGB8888(&argb, &small, NULL, kvImageHighQualityResampling);
    printf("Scale_ARGB8888 %d\n", (int)e);
    e = vImageRotate_ARGBFFFF(&argbF, &outF, NULL, 0.3f, backF, kvImageBackgroundColorFill);
    printf("Rotate_ARGBFFFF %d\n", (int)e);
    vImage_AffineTransform move = {1, 0, 0, 1, 2, 1};
    e = vImageAffineWarp_PlanarF(&aF, &cF, NULL, &move, 9, kvImageBackgroundColorFill);
    showF("AffineWarp_PlanarF", e, &cF, 1);
    e = vImageScale_ARGB8888(&argb, &small, NULL, kvImageGetTempBufferSize);
    printf("temporary buffer %d %d\n", e > 0, vImageGetMinimumGeometryTempBufferSize(&argb, &small, 0, 4) > 0);

    ResamplingFilter filter = vImageNewResamplingFilter(1, 0);
    e = vImageHorizontalShear_PlanarF(&aF, &cF, 0, 0, 1, 0, filter, 0.5f, kvImageBackgroundColorFill);
    printf("filter %d ", filter != NULL);
    showF("HorizontalShear_PlanarF", e, &cF, 1);
    vImageDestroyResamplingFilter(filter);
    size_t size = vImageGetResamplingFilterSize(0.5f, tent, 1, 0);
    printf("filter size %d\n", size > 0);
    void *own = malloc(size);
    e = vImageNewResamplingFilterForFunctionUsingBuffer(own, 0.5f, tent, 1, &calls, 0);
    printf("own filter %d called %d with the user's data %d\n", (int)e, calls > 0, user_seen);
    vImage_Buffer narrow = image(W / 2, H, 4);
    e = vImageHorizontalShear_PlanarF(&aF, &narrow, 0, 0, 0, 0, own, 0.5f, kvImageEdgeExtend);
    showF("with it", e, &narrow, 1);
    free(own);
    return 0;
}
