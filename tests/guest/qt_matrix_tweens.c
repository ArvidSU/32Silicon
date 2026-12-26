// sdk: 10.6
// Tweens that turn a picture or map one four-cornered shape to another: their matrices over time, and lists of values.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static void matrix(const MatrixRecord *m)
{
    printf(" type %d", GetMatrixType(m));
    for (int k = 0; k < 9; ++k) printf(" %.*f", k % 3 == 2 ? 3 : 2, m->matrix[k / 3][k % 3] / (k % 3 == 2 ? 1073741824.0 : 65536.0) + 0.0000001);
    printf("\n");
}

static void run(const char *what, OSType type, const long *values, int count)
{
    QTAtomContainer c = NULL;
    QTAtom entry = 0, data = 0;
    long big[32];
    for (int k = 0; k < count; ++k) big[k] = EndianS32_NtoB(values[k]);
    OSType t = EndianU32_NtoB(type);
    QTNewAtomContainer(&c);
    QTInsertChild(c, kParentAtomIsContainer, kTweenEntry, 1, 0, 0, NULL, &entry);
    QTInsertChild(c, entry, kTweenType, 1, 0, sizeof t, &t, NULL);
    QTInsertChild(c, entry, kTweenData, 1, 0, count * 4, big, &data);
    QTTweener tween = NULL;
    printf("%s: %ld", what, (long)QTNewTween(&tween, c, entry, 400));
    printf(" %d\n", tween != NULL);
    for (int k = 0; tween && k <= 4; ++k) {
        Handle out = NewHandle(0);
        long size = -1;
        long err = QTDoTween(tween, k * 100, out, &size, NULL, NULL);
        printf("  %d: %ld size %ld", k, err, size);
        if (!err && GetHandleSize(out) == sizeof(MatrixRecord)) matrix((MatrixRecord *)*out);
        else printf("\n");
        DisposeHandle(out);
    }
    if (tween) printf("  dispose %ld\n", (long)QTDisposeTween(tween));
    QTDisposeAtomContainer(c);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    const long once[] = {0, 1L << 16}, half[] = {1L << 14, 1L << 15}, back[] = {0, -2L << 16};
    run("one turn", kTweenTypeSpin, once, 2);
    run("from a quarter by a half", kTweenTypeSpin, half, 2);
    run("two turns back", kTweenTypeSpin, back, 2);
#define F(x) ((long)(x) << 16)
    const long shapes[] = {F(4), 0, 0, F(100), 0, F(100), F(100), 0, F(100), F(4), 0, 0, F(100), 0, F(100), F(100), 0, F(100),
                           F(4), F(20), F(10), F(220), F(10), F(220), F(110), F(20), F(110)};
    run("grow", kTweenTypePolygon, shapes, 27);
    const long slant[] = {F(4), 0, 0, F(100), 0, F(100), F(100), 0, F(100), F(4), 0, 0, F(100), 0, F(100), F(100), 0, F(100),
                          F(4), F(20), F(0), F(80), F(0), F(100), F(100), F(0), F(100)};
    run("lean back", kTweenTypePolygon, slant, 27);
    run("too little", kTweenTypePolygon, shapes, 9);
    return 0;
}
