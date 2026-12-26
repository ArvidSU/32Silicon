#include <stdio.h>

typedef struct { float *realp, *imagp; } DSPSplitComplex;
typedef void *FFTSetup;
extern FFTSetup create_fftsetup(unsigned long log2n, int radix);
extern void destroy_fftsetup(FFTSetup);
extern void fft_zip(FFTSetup, DSPSplitComplex *, long stride, unsigned long log2n, int direction);
extern void vDSP_vsmul(const float *, long, const float *, float *, long, unsigned long);
extern int IOCreatePlugInInterfaceForService(unsigned, const void *, const void *, void ***, int *);

int main(void)
{
    float re[8] = {1, 0, 0, 0, 0, 0, 0, 0}, im[8] = {0};
    DSPSplitComplex data = {re, im};
    FFTSetup setup = create_fftsetup(3, 0);
    fft_zip(setup, &data, 1, 3, 1);
    printf("impulse spectrum:");
    for (int k = 0; k < 8; ++k) printf(" %.1f%+.1fi", re[k], im[k]);
    printf("\n");
    for (int k = 0; k < 8; ++k) {
        re[k] = k == 1 ? 1.0f : 0.0f;
        im[k] = 0;
    }
    fft_zip(setup, &data, 1, 3, 1);
    printf("shifted impulse bin 2: %.3f %.3f\n", re[2], im[2]);
    destroy_fftsetup(setup);
    float in[4] = {1, 2, 3, 4}, out[4], scale = 0.5f;
    vDSP_vsmul(in, 1, &scale, out, 1, 4);
    printf("vsmul: %.1f %.1f %.1f %.1f\n", out[0], out[1], out[2], out[3]);
    void **plugin = (void **)1;
    int score = 9;
    printf("hid plugin: %08x %d %d\n", (unsigned)IOCreatePlugInInterfaceForService(0, 0, 0, &plugin, &score), plugin == 0, score);
    return 0;
}
