#include "bridge.h"
#include "handles.h"

#include <Accelerate/Accelerate.h>

static DSPSplitComplex split(uint32_t guest)
{
    DSPSplitComplex s = {gp(gr32(guest)), gp(gr32(guest + 4))};
    return s;
}

static DSPDoubleSplitComplex split_double(uint32_t guest)
{
    DSPDoubleSplitComplex s = {gp(gr32(guest)), gp(gr32(guest + 4))};
    return s;
}

static vDSP_Stride stride(uint32_t value)
{
    return (vDSP_Stride)(int32_t)value;
}

BRIDGE(b_create_fftsetup)
{
    FFTSetup setup = vDSP_create_fftsetup(A(c, 0), (FFTRadix)(int32_t)A(c, 1));
    R32(c, setup ? handle_for_opaque(setup) : 0);
}

BRIDGE(b_destroy_fftsetup)
{
    FFTSetup setup = handle_host(A(c, 0));
    if (!setup) return;
    vDSP_destroy_fftsetup(setup);
    handle_drop(A(c, 0));
}

BRIDGE(b_create_fftsetupD)
{
    FFTSetupD setup = vDSP_create_fftsetupD(A(c, 0), (FFTRadix)(int32_t)A(c, 1));
    R32(c, setup ? handle_for_opaque(setup) : 0);
}

BRIDGE(b_destroy_fftsetupD)
{
    FFTSetupD setup = handle_host(A(c, 0));
    if (!setup) return;
    vDSP_destroy_fftsetupD(setup);
    handle_drop(A(c, 0));
}

BRIDGE(b_fft_zip)
{
    FFTSetup setup = handle_host(A(c, 0));
    DSPSplitComplex data = split(A(c, 1));
    if (setup) vDSP_fft_zip(setup, &data, stride(A(c, 2)), A(c, 3), (FFTDirection)(int32_t)A(c, 4));
}

BRIDGE(b_fft_zrip)
{
    FFTSetup setup = handle_host(A(c, 0));
    DSPSplitComplex data = split(A(c, 1));
    if (setup) vDSP_fft_zrip(setup, &data, stride(A(c, 2)), A(c, 3), (FFTDirection)(int32_t)A(c, 4));
}

BRIDGE(b_fft_zipD)
{
    FFTSetupD setup = handle_host(A(c, 0));
    DSPDoubleSplitComplex data = split_double(A(c, 1));
    if (setup) vDSP_fft_zipD(setup, &data, stride(A(c, 2)), A(c, 3), (FFTDirection)(int32_t)A(c, 4));
}

BRIDGE(b_fft_zripD)
{
    FFTSetupD setup = handle_host(A(c, 0));
    DSPDoubleSplitComplex data = split_double(A(c, 1));
    if (setup) vDSP_fft_zripD(setup, &data, stride(A(c, 2)), A(c, 3), (FFTDirection)(int32_t)A(c, 4));
}

BRIDGE(b_ctoz)
{
    DSPSplitComplex out = split(A(c, 2));
    vDSP_ctoz(AP(c, 0), stride(A(c, 1)), &out, stride(A(c, 3)), A(c, 4));
}

BRIDGE(b_ztoc)
{
    DSPSplitComplex in = split(A(c, 0));
    vDSP_ztoc(&in, stride(A(c, 1)), AP(c, 2), stride(A(c, 3)), A(c, 4));
}

BRIDGE(b_zvmags)
{
    DSPSplitComplex in = split(A(c, 0));
    vDSP_zvmags(&in, stride(A(c, 1)), AP(c, 2), stride(A(c, 3)), A(c, 4));
}

BRIDGE(b_vsmul) { vDSP_vsmul(AP(c, 0), stride(A(c, 1)), AP(c, 2), AP(c, 3), stride(A(c, 4)), A(c, 5)); }
BRIDGE(b_vadd) { vDSP_vadd(AP(c, 0), stride(A(c, 1)), AP(c, 2), stride(A(c, 3)), AP(c, 4), stride(A(c, 5)), A(c, 6)); }
BRIDGE(b_vmul) { vDSP_vmul(AP(c, 0), stride(A(c, 1)), AP(c, 2), stride(A(c, 3)), AP(c, 4), stride(A(c, 5)), A(c, 6)); }

static const struct bridge_def defs[] = {
    BFN("_create_fftsetup", b_create_fftsetup),
    BFN("_vDSP_create_fftsetup", b_create_fftsetup),
    BFN("_destroy_fftsetup", b_destroy_fftsetup),
    BFN("_vDSP_destroy_fftsetup", b_destroy_fftsetup),
    BFN("_create_fftsetupD", b_create_fftsetupD),
    BFN("_vDSP_create_fftsetupD", b_create_fftsetupD),
    BFN("_destroy_fftsetupD", b_destroy_fftsetupD),
    BFN("_vDSP_destroy_fftsetupD", b_destroy_fftsetupD),
    BFN("_fft_zip", b_fft_zip),
    BFN("_vDSP_fft_zip", b_fft_zip),
    BFN("_fft_zrip", b_fft_zrip),
    BFN("_vDSP_fft_zrip", b_fft_zrip),
    BFN("_fft_zipD", b_fft_zipD),
    BFN("_vDSP_fft_zipD", b_fft_zipD),
    BFN("_fft_zripD", b_fft_zripD),
    BFN("_vDSP_fft_zripD", b_fft_zripD),
    BFN("_ctoz", b_ctoz),
    BFN("_vDSP_ctoz", b_ctoz),
    BFN("_ztoc", b_ztoc),
    BFN("_vDSP_ztoc", b_ztoc),
    BFN("_zvmags", b_zvmags),
    BFN("_vDSP_zvmags", b_zvmags),
    BFN("_vsmul", b_vsmul),
    BFN("_vDSP_vsmul", b_vsmul),
    BFN("_vadd", b_vadd),
    BFN("_vDSP_vadd", b_vadd),
    BFN("_vmul", b_vmul),
    BFN("_vDSP_vmul", b_vmul),
};

void bridge_accelerate_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
