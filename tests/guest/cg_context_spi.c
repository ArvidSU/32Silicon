#include <ApplicationServices/ApplicationServices.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>

typedef int (*get_type)(CGContextRef);
typedef void (*set_ctm)(CGContextRef, CGAffineTransform);

static int near(CGAffineTransform t, double a, double b, double c, double d, double x, double y)
{
    return fabs(t.a - a) < 1e-4 && fabs(t.b - b) < 1e-4 && fabs(t.c - c) < 1e-4 && fabs(t.d - d) < 1e-4 &&
           fabs(t.tx - x) < 1e-3 && fabs(t.ty - y) < 1e-3;
}

int main(void)
{
    get_type type = (get_type)dlsym(RTLD_DEFAULT, "CGContextGetType");
    set_ctm set = (set_ctm)dlsym(RTLD_DEFAULT, "CGContextSetCTM");
    printf("found %d %d\n", type != NULL, set != NULL);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef bitmap = CGBitmapContextCreate(NULL, 16, 16, 8, 64, rgb, kCGImageAlphaPremultipliedFirst);
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(data);
    CGRect box = CGRectMake(0, 0, 100, 100);
    CGContextRef pdf = CGPDFContextCreate(consumer, &box, NULL);
    printf("bitmap type %d, pdf type is not bitmap %d\n", type(bitmap), type(pdf) != 4);
    CGAffineTransform original = CGContextGetCTM(bitmap);
    CGContextTranslateCTM(bitmap, 5, 7);
    CGContextScaleCTM(bitmap, 2, 3);
    set(bitmap, original);
    printf("set back to the original %d\n", near(CGContextGetCTM(bitmap), original.a, original.b, original.c, original.d, original.tx, original.ty));
    set(bitmap, CGAffineTransformMake(1, 0, 0, -1, 0, 16));
    printf("set to a flip %d\n", near(CGContextGetCTM(bitmap), 1, 0, 0, -1, 0, 16));
    set(bitmap, CGAffineTransformMake(2, 0, 0, 2, 3, 4));
    printf("set again %d\n", near(CGContextGetCTM(bitmap), 2, 0, 0, 2, 3, 4));
    CGContextRelease(pdf);
    CGContextRelease(bitmap);
    return 0;
}
