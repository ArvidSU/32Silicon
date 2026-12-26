// sdk: 10.6
// The ColorSync colour-space conversions (CMConvert*). Expected results come from the
// MacOSX10.6.sdk ColorSyncDeprecated.h comments (the 16-bit ranges of CMLabColor, CMLuvColor,
// CMYxyColor, CMHLSColor, CMHSVColor, CMRGBColor and CMGrayColor), the ColorSync Manager
// Reference (CMConvert* and "Color Conversion Functions": XYZ components as 1.15 fixed point,
// the white reference of the Lab and Luv calls, chromatic adaptation in CMConvertXYZToXYZ) and
// the CIE 1976 L*a*b* and L*u*v* definitions those pages cite. Results are compared within the
// rounding tolerance docs/specs/colorsync.md gives.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include "colorsync_check.h"

static void show3(const char *label, CMError e, unsigned a, unsigned b, unsigned c, long ea, long eb, long ec, long tol)
{
    printf("%s: %ld %s\n", label, (long)e,
           cs_near(a, ea, tol) && cs_near(b, eb, tol) && cs_near(c, ec, tol) ? "ok" : "wrong");
    if (getenv("CS_VERBOSE")) fprintf(stderr, "%s: %u %u %u (want %ld %ld %ld)\n", label, a, b, c, ea, eb, ec);
}

int main(void)
{
    CMXYZColor d50 = {31595, 32768, 27030};
    CMColor in[4], out[4];
    CMError e;

    memset(out, 0, sizeof(out));
    in[0].XYZ = d50;
    in[1].XYZ.X = 15798, in[1].XYZ.Y = 16384, in[1].XYZ.Z = 13515;
    e = CMConvertXYZToLab(in, &d50, out, 2);
    show3("XYZ to Lab, the white", e, out[0].Lab.L, out[0].Lab.a, out[0].Lab.b, 65535, 32768, 32768, 2);
    show3("XYZ to Lab, half the white", e, out[1].Lab.L, out[1].Lab.a, out[1].Lab.b, 49852, 32769, 32768, 3);
    memset(in, 0, sizeof(in));
    in[0].Lab.L = 65535, in[0].Lab.a = 32768, in[0].Lab.b = 32768;
    in[1].Lab.L = 32768, in[1].Lab.a = 32768, in[1].Lab.b = 32768;
    e = CMConvertLabToXYZ(in, &d50, out, 2);
    show3("Lab to XYZ, L 100", e, out[0].XYZ.X, out[0].XYZ.Y, out[0].XYZ.Z, 31595, 32768, 27030, 3);
    show3("Lab to XYZ, L 50", e, out[1].XYZ.X, out[1].XYZ.Y, out[1].XYZ.Z, 5820, 6036, 4979, 3);

    in[0].XYZ = d50;
    e = CMConvertXYZToLuv(in, &d50, out, 1);
    show3("XYZ to Luv, the white", e, out[0].Luv.L, out[0].Luv.u, out[0].Luv.v, 65535, 32768, 32768, 2);
    in[0].Luv.L = 65535, in[0].Luv.u = 32768, in[0].Luv.v = 32768;
    e = CMConvertLuvToXYZ(in, &d50, out, 1);
    show3("Luv to XYZ, the white", e, out[0].XYZ.X, out[0].XYZ.Y, out[0].XYZ.Z, 31595, 32768, 27030, 3);

    in[0].XYZ = d50;
    e = CMConvertXYZToYxy(in, out, 1);
    show3("XYZ to Yxy, the white", e, out[0].Yxy.capY, out[0].Yxy.x, out[0].Yxy.y, 65535, 22656, 23497, 3);
    in[0].Yxy.capY = 32768, in[0].Yxy.x = 21845, in[0].Yxy.y = 21845;
    e = CMConvertYxyToXYZ(in, out, 1);
    show3("Yxy to XYZ, equal energy at half", e, out[0].XYZ.X, out[0].XYZ.Y, out[0].XYZ.Z, 16384, 16384, 16384, 3);

    in[0].rgb.red = 65535, in[0].rgb.green = 0, in[0].rgb.blue = 0;
    in[1].rgb.red = 0, in[1].rgb.green = 65535, in[1].rgb.blue = 0;
    in[2].rgb.red = 32768, in[2].rgb.green = 32768, in[2].rgb.blue = 32768;
    in[3].rgb.red = 0, in[3].rgb.green = 32768, in[3].rgb.blue = 65535;
    e = CMConvertRGBToHSV(in, out, 4);
    show3("RGB to HSV, red", e, out[0].hsv.hue, out[0].hsv.saturation, out[0].hsv.value, 0, 65535, 65535, 1);
    show3("RGB to HSV, green", e, out[1].hsv.hue, out[1].hsv.saturation, out[1].hsv.value, 21845, 65535, 65535, 1);
    show3("RGB to HSV, grey", e, out[2].hsv.hue, out[2].hsv.saturation, out[2].hsv.value, 0, 0, 32768, 1);
    show3("RGB to HSV, azure", e, out[3].hsv.hue, out[3].hsv.saturation, out[3].hsv.value, 38229, 65535, 65535, 2);
    e = CMConvertHSVToRGB(out, out, 4);
    show3("HSV to RGB, red", e, out[0].rgb.red, out[0].rgb.green, out[0].rgb.blue, 65535, 0, 0, 1);
    show3("HSV to RGB, azure", e, out[3].rgb.red, out[3].rgb.green, out[3].rgb.blue, 0, 32768, 65535, 2);

    e = CMConvertRGBToHLS(in, out, 4);
    show3("RGB to HLS, red", e, out[0].hls.hue, out[0].hls.lightness, out[0].hls.saturation, 0, 32768, 65535, 1);
    show3("RGB to HLS, grey", e, out[2].hls.hue, out[2].hls.lightness, out[2].hls.saturation, 0, 32768, 0, 1);
    e = CMConvertHLSToRGB(out, out, 4);
    show3("HLS to RGB, red", e, out[0].rgb.red, out[0].rgb.green, out[0].rgb.blue, 65535, 0, 0, 1);
    show3("HLS to RGB, azure", e, out[3].rgb.red, out[3].rgb.green, out[3].rgb.blue, 0, 32768, 65535, 2);

    e = CMConvertRGBToGray(in, out, 4);
    printf("RGB to gray: %ld red %s green %s grey %s\n", (long)e, cs_near(out[0].gray.gray, 19595, 2) ? "ok" : "wrong",
           cs_near(out[1].gray.gray, 38470, 2) ? "ok" : "wrong", cs_near(out[2].gray.gray, 32768, 1) ? "ok" : "wrong");
    if (getenv("CS_VERBOSE")) fprintf(stderr, "gray %u %u %u\n", out[0].gray.gray, out[1].gray.gray, out[2].gray.gray);

    CMXYZColor xyz[2] = {{32768, 16384, 0}, {65535, 1, 8192}};
    CMFixedXYZColor fixed[2];
    memset(fixed, 0, sizeof(fixed));
    e = CMConvertXYZToFixedXYZ(xyz, fixed, 2);
    printf("XYZ to fixed: %ld %08lx %08lx %08lx %08lx %08lx %08lx\n", (long)e, (unsigned long)fixed[0].X,
           (unsigned long)fixed[0].Y, (unsigned long)fixed[0].Z, (unsigned long)fixed[1].X, (unsigned long)fixed[1].Y,
           (unsigned long)fixed[1].Z);
    memset(xyz, 0, sizeof(xyz));
    e = CMConvertFixedXYZToXYZ(fixed, xyz, 2);
    printf("fixed to XYZ: %ld %u %u %u %u %u %u\n", (long)e, xyz[0].X, xyz[0].Y, xyz[0].Z, xyz[1].X, xyz[1].Y, xyz[1].Z);

    CMXYZColor d65 = {31146, 32768, 35684};
    in[0].XYZ = d65;
    in[1].XYZ.X = 12345, in[1].XYZ.Y = 23456, in[1].XYZ.Z = 3456;
    e = CMConvertXYZToXYZ(in, &d65, out, &d65, cmBradfordChromaticAdaptation, 2);
    show3("XYZ to XYZ, same illuminant", e, out[1].XYZ.X, out[1].XYZ.Y, out[1].XYZ.Z, 12345, 23456, 3456, 1);
    e = CMConvertXYZToXYZ(in, &d65, out, &d50, cmBradfordChromaticAdaptation, 1);
    show3("XYZ to XYZ, D65 white to D50", e, out[0].XYZ.X, out[0].XYZ.Y, out[0].XYZ.Z, 31595, 32768, 27030, 4);

    e = CMConvertXYZToLab(in, NULL, out, 1);
    printf("XYZ to Lab without a white: %ld\n", (long)e);
    e = CMConvertRGBToHSV(in, out, 0);
    printf("no colours: %ld\n", (long)e);
    return 0;
}
