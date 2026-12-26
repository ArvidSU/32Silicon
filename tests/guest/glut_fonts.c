// sdk: 10.6
// framework: GLUT
// framework: OpenGL
#include <GLUT/glut.h>
#include <stdio.h>

int main(void)
{
    void *bitmaps[] = {GLUT_BITMAP_9_BY_15, GLUT_BITMAP_8_BY_13, GLUT_BITMAP_TIMES_ROMAN_10, GLUT_BITMAP_TIMES_ROMAN_24,
                       GLUT_BITMAP_HELVETICA_10, GLUT_BITMAP_HELVETICA_12, GLUT_BITMAP_HELVETICA_18};
    void *strokes[] = {GLUT_STROKE_ROMAN, GLUT_STROKE_MONO_ROMAN};
    for (int f = 0; f < 7; ++f) {
        printf("bitmap %d length %d\n", f, glutBitmapLength(bitmaps[f], (const unsigned char *)"Hello, world"));
        for (int c = 0; c < 256; ++c) printf("%d%s", glutBitmapWidth(bitmaps[f], c), c % 32 == 31 ? "\n" : " ");
    }
    for (int f = 0; f < 2; ++f) {
        printf("stroke %d length %d\n", f, glutStrokeLength(strokes[f], (const unsigned char *)"Hello, world"));
        for (int c = 0; c < 256; ++c) printf("%d%s", glutStrokeWidth(strokes[f], c), c % 32 == 31 ? "\n" : " ");
    }
    printf("outside %d %d %d\n", glutBitmapWidth(bitmaps[0], -1), glutBitmapWidth(bitmaps[0], 256), glutStrokeWidth(strokes[0], 256));
    return 0;
}
