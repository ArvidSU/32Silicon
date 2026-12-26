/* fpbench with FTZ and DAZ set, the MXCSR mode Unreal Engine 3 games run in. The checksums must match across
   CPU backends. */
#include <xmmintrin.h>

#define main fpbench_main
#include "fpbench.c"
#undef main

int main(int argc, char **argv)
{
    _mm_setcsr(0x9fc0);
    return fpbench_main(argc, argv);
}
