/* simdbench with FTZ and DAZ set, the MXCSR mode Unreal Engine 3 games run in. The checksums must match across
   CPU backends. */
#include <xmmintrin.h>

#define main simdbench_main
#include "simdbench.c"
#undef main

int main(int argc, char **argv)
{
    _mm_setcsr(0x9fc0);
    return simdbench_main(argc, argv);
}
