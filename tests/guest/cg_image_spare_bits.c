// Images of 32-bit pixels that say they have no alpha, without saying which byte is spare: the last one, or the first in a little-endian pixel.
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>

static void show(const char *what, const unsigned char *pixel, CGBitmapInfo info)
{
    unsigned char bytes[2 * 2 * 4], out[4] = {0};
    for (int k = 0; k < 16; ++k) bytes[k] = pixel[k % 4];
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, bytes, sizeof(bytes), NULL);
    CGImageRef image = CGImageCreate(2, 2, 8, 32, 8, space, info, provider, NULL, false, kCGRenderingIntentDefault);
    CGContextRef c = CGBitmapContextCreate(out, 1, 1, 8, 4, space, kCGImageAlphaPremultipliedLast);
    if (image) CGContextDrawImage(c, CGRectMake(0, 0, 2, 2), image);
    printf("%s: image %d, drawn %02x %02x %02x %02x\n", what, image != NULL, out[0], out[1], out[2], out[3]);
    CGImageRelease(image);
    CGContextRelease(c);
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(space);
}

int main(void)
{
    static const unsigned char rgbx[] = {0x10, 0x60, 0xa0, 0}, bgrx[] = {0xa0, 0x60, 0x10, 0};
    show("default order", rgbx, kCGImageAlphaNone);
    show("big endian", rgbx, kCGImageAlphaNone | kCGBitmapByteOrder32Big);
    show("little endian", bgrx, kCGImageAlphaNone | kCGBitmapByteOrder32Little);
    show("little endian, first spare", bgrx, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
    return 0;
}
