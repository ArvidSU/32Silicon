#include "qt_shapes.h"

#include <math.h>

enum {
    identityMatrixType = 0,
    translateMatrixType = 1,
    scaleMatrixType = 2,
    scaleTranslateMatrixType = 3,
    linearMatrixType = 4,
    linearTranslateMatrixType = 5,
    perspectiveMatrixType = 6,
};

static void load(uint32_t address, double m[3][3])
{
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) {
            int32_t v = (int32_t)gr32(address + 4 * (uint32_t)(3 * r + k));
            m[r][k] = k == 2 ? v / 1073741824.0 : v / 65536.0;
        }
    }
}

static int32_t to_fixed(double v, int fract)
{
    double scaled = v * (fract ? 1073741824.0 : 65536.0);
    if (scaled > 2147483647.0) scaled = 2147483647.0;
    if (scaled < -2147483648.0) scaled = -2147483648.0;
    return (int32_t)lround(scaled);
}

static void store(uint32_t address, const double m[3][3])
{
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) gw32(address + 4 * (uint32_t)(3 * r + k), (uint32_t)to_fixed(m[r][k], k == 2));
    }
}

static void from_words(const int32_t w[9], double m[3][3])
{
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) m[r][k] = k == 2 ? w[3 * r + k] / 1073741824.0 : w[3 * r + k] / 65536.0;
    }
}

static void multiply(const double a[3][3], const double b[3][3], double out[3][3])
{
    double r[3][3];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    }
    memcpy(out, r, sizeof(r));
}

static void identity(double m[3][3])
{
    memset(m, 0, sizeof(double) * 9);
    m[0][0] = m[1][1] = m[2][2] = 1;
}

static void transform(const double m[3][3], double x, double y, double *ox, double *oy)
{
    double w = m[0][2] * x + m[1][2] * y + m[2][2];
    if (w == 0) w = 1;
    *ox = (m[0][0] * x + m[1][0] * y + m[2][0]) / w;
    *oy = (m[0][1] * x + m[1][1] * y + m[2][1]) / w;
}

static double limited(double v) { return v > 32768 ? 32768 : v < -32768 ? -32768 : v; }

static double ratio(double to, double from) { return from ? limited(to / from) : to < 0 ? -32768 : 32768; }

static int16_t whole(double v)
{
    v = floor(v + 0.5);
    return v < -32768 ? -32768 : v > 32767 ? 32767 : (int16_t)v;
}

static void rect_map(double m[3][3], double sl, double st, double sr, double sb, double dl, double dt, double dr,
                     double db)
{
    identity(m);
    m[0][0] = ratio(dr - dl, sr - sl);
    m[1][1] = ratio(db - dt, sb - st);
    m[2][0] = dl + limited(-sl * m[0][0]);
    m[2][1] = dt + limited(-st * m[1][1]);
}

void qt_matrix_identity(int32_t m[9])
{
    memset(m, 0, 9 * sizeof(int32_t));
    m[0] = m[4] = 0x10000;
    m[8] = 0x40000000;
}

void qt_matrix_transform_rect(const int32_t w[9], const int32_t in[4], int32_t out[4])
{
    double m[3][3];
    from_words(w, m);
    double xs[4] = {in[0] / 65536.0, in[2] / 65536.0, in[0] / 65536.0, in[2] / 65536.0};
    double ys[4] = {in[1] / 65536.0, in[1] / 65536.0, in[3] / 65536.0, in[3] / 65536.0};
    double l = 0, t = 0, r = 0, b = 0;
    for (int k = 0; k < 4; ++k) {
        double x, y;
        transform(m, xs[k], ys[k], &x, &y);
        if (!k || x < l) l = x;
        if (!k || x > r) r = x;
        if (!k || y < t) t = y;
        if (!k || y > b) b = y;
    }
    out[0] = to_fixed(l, 0);
    out[1] = to_fixed(t, 0);
    out[2] = to_fixed(r, 0);
    out[3] = to_fixed(b, 0);
}

void qt_matrix_rect(int32_t w[9], const int32_t from[4], const int32_t to[4])
{
    double m[3][3];
    rect_map(m, from[0] / 65536.0, from[1] / 65536.0, from[2] / 65536.0, from[3] / 65536.0, to[0] / 65536.0,
             to[1] / 65536.0, to[2] / 65536.0, to[3] / 65536.0);
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) w[3 * r + k] = to_fixed(m[r][k], k == 2);
    }
}

BRIDGE(b_SetIdentityMatrix)
{
    if (!A(c, 0)) return;
    int32_t m[9];
    qt_matrix_identity(m);
    memcpy(AP(c, 0), m, sizeof(m));
}

static void read_qd_rect(uint32_t a, double *l, double *t, double *r, double *b)
{
    *t = (int16_t)gr16(a);
    *l = (int16_t)gr16(a + 2);
    *b = (int16_t)gr16(a + 4);
    *r = (int16_t)gr16(a + 6);
}

BRIDGE(b_RectMatrix)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 2)) return;
    double sl, st, sr, sb, dl, dt, dr, db, m[3][3];
    read_qd_rect(A(c, 1), &sl, &st, &sr, &sb);
    read_qd_rect(A(c, 2), &dl, &dt, &dr, &db);
    rect_map(m, sl, st, sr, sb, dl, dt, dr, db);
    store(A(c, 0), m);
}

BRIDGE(b_MapMatrix)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 2)) return;
    double sl, st, sr, sb, dl, dt, dr, db, m[3][3], map[3][3];
    read_qd_rect(A(c, 1), &sl, &st, &sr, &sb);
    read_qd_rect(A(c, 2), &dl, &dt, &dr, &db);
    rect_map(map, sl, st, sr, sb, dl, dt, dr, db);
    load(A(c, 0), m);
    multiply(m, map, m);
    store(A(c, 0), m);
}

static void about(double m[3][3], const double op[3][3], double ax, double ay)
{
    double t1[3][3], t2[3][3];
    identity(t1);
    identity(t2);
    t1[2][0] = -ax;
    t1[2][1] = -ay;
    t2[2][0] = ax;
    t2[2][1] = ay;
    multiply(m, t1, m);
    multiply(m, op, m);
    multiply(m, t2, m);
}

BRIDGE(b_TranslateMatrix)
{
    if (!A(c, 0)) return;
    double m[3][3], t[3][3];
    load(A(c, 0), m);
    identity(t);
    t[2][0] = (int32_t)A(c, 1) / 65536.0;
    t[2][1] = (int32_t)A(c, 2) / 65536.0;
    multiply(m, t, m);
    store(A(c, 0), m);
}

BRIDGE(b_ScaleMatrix)
{
    if (!A(c, 0)) return;
    double m[3][3], s[3][3];
    load(A(c, 0), m);
    identity(s);
    s[0][0] = (int32_t)A(c, 1) / 65536.0;
    s[1][1] = (int32_t)A(c, 2) / 65536.0;
    about(m, s, (int32_t)A(c, 3) / 65536.0, (int32_t)A(c, 4) / 65536.0);
    store(A(c, 0), m);
}

BRIDGE(b_RotateMatrix)
{
    if (!A(c, 0)) return;
    double m[3][3], r[3][3];
    load(A(c, 0), m);
    identity(r);
    double angle = (int32_t)A(c, 1) / 65536.0 * M_PI / 180.0;
    r[0][0] = cos(angle);
    r[0][1] = sin(angle);
    r[1][0] = -sin(angle);
    r[1][1] = cos(angle);
    about(m, r, (int32_t)A(c, 2) / 65536.0, (int32_t)A(c, 3) / 65536.0);
    store(A(c, 0), m);
}

BRIDGE(b_SkewMatrix)
{
    if (!A(c, 0)) return;
    double m[3][3], s[3][3];
    load(A(c, 0), m);
    identity(s);
    s[1][0] = (int32_t)A(c, 1) / 65536.0;
    s[0][1] = (int32_t)A(c, 2) / 65536.0;
    about(m, s, (int32_t)A(c, 3) / 65536.0, (int32_t)A(c, 4) / 65536.0);
    store(A(c, 0), m);
}

BRIDGE(b_ConcatMatrix)
{
    if (!A(c, 0) || !A(c, 1)) return;
    double a[3][3], b[3][3];
    load(A(c, 0), a);
    load(A(c, 1), b);
    multiply(b, a, b);
    store(A(c, 1), b);
}

static int upright(const double m[3][3])
{
    return !m[0][1] && !m[0][2] && !m[1][0] && !m[1][2] && m[2][2] == 1;
}

BRIDGE(b_InverseMatrix)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, 0);
        return;
    }
    double m[3][3], inv[3][3];
    load(A(c, 0), m);
    if (upright(m)) {
        identity(inv);
        for (int k = 0; k < 2; ++k) {
            inv[k][k] = ratio(1, m[k][k]);
            inv[2][k] = limited(-m[2][k] * inv[k][k]);
        }
        store(A(c, 1), inv);
        R32(c, 1);
        return;
    }
    int flat = !m[0][2] && !m[1][2] && m[2][2] == 1;
    double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                 m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (!det) {
        R32(c, (uint32_t)flat);
        return;
    }
    inv[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) / det;
    inv[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det;
    inv[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det;
    inv[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) / det;
    inv[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det;
    inv[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det;
    inv[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) / det;
    inv[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det;
    inv[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det;
    store(A(c, 1), inv);
    R32(c, 1);
}

BRIDGE(b_GetMatrixType)
{
    if (!A(c, 0)) {
        R32(c, identityMatrixType);
        return;
    }
    int32_t w[9];
    memcpy(w, AP(c, 0), sizeof(w));
    int type;
    if (w[2] || w[5] || w[8] != 0x40000000) type = perspectiveMatrixType;
    else if (w[1] || w[3]) type = w[6] || w[7] ? linearTranslateMatrixType : linearMatrixType;
    else if (w[0] != 0x10000 || w[4] != 0x10000) type = w[6] || w[7] ? scaleTranslateMatrixType : scaleMatrixType;
    else type = w[6] || w[7] ? translateMatrixType : identityMatrixType;
    R32(c, (uint32_t)type);
}

BRIDGE(b_CopyMatrix)
{
    if (A(c, 0) && A(c, 1)) memmove(AP(c, 1), AP(c, 0), 36);
}

BRIDGE(b_EqualMatrix) { R32(c, A(c, 0) && A(c, 1) && !memcmp(AP(c, 0), AP(c, 1), 36)); }

BRIDGE(b_TransformPoints)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    double m[3][3];
    load(A(c, 0), m);
    for (int32_t k = 0; k < (int32_t)A(c, 2); ++k) {
        uint32_t p = A(c, 1) + 4 * (uint32_t)k;
        double x, y;
        transform(m, (int16_t)gr16(p + 2), (int16_t)gr16(p), &x, &y);
        gw16(p, (uint16_t)whole(y));
        gw16(p + 2, (uint16_t)whole(x));
    }
    R32(c, noErr);
}

BRIDGE(b_TransformFixedPoints)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    double m[3][3];
    load(A(c, 0), m);
    for (int32_t k = 0; k < (int32_t)A(c, 2); ++k) {
        uint32_t p = A(c, 1) + 8 * (uint32_t)k;
        double x, y;
        transform(m, (int32_t)gr32(p) / 65536.0, (int32_t)gr32(p + 4) / 65536.0, &x, &y);
        gw32(p, (uint32_t)to_fixed(x, 0));
        gw32(p + 4, (uint32_t)to_fixed(y, 0));
    }
    R32(c, noErr);
}

static int transform_corners(uint32_t matrix, double l, double t, double r, double b, double out[4], uint32_t points)
{
    double m[3][3];
    load(matrix, m);
    double xs[4] = {l, r, r, l}, ys[4] = {t, t, b, b};
    double px[4], py[4];
    for (int k = 0; k < 4; ++k) {
        transform(m, xs[k], ys[k], &px[k], &py[k]);
        if (points) {
            gw32(points + 8 * (uint32_t)k, (uint32_t)to_fixed(px[k], 0));
            gw32(points + 8 * (uint32_t)k + 4, (uint32_t)to_fixed(py[k], 0));
        }
    }
    out[0] = fmin(fmin(px[0], px[1]), fmin(px[2], px[3]));
    out[1] = fmin(fmin(py[0], py[1]), fmin(py[2], py[3]));
    out[2] = fmax(fmax(px[0], px[1]), fmax(px[2], px[3]));
    out[3] = fmax(fmax(py[0], py[1]), fmax(py[2], py[3]));
    return fabs(m[0][1]) < 1e-9 && fabs(m[1][0]) < 1e-9 && fabs(m[0][2]) < 1e-12 && fabs(m[1][2]) < 1e-12;
}

BRIDGE(b_TransformFixedRect)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, 0);
        return;
    }
    uint32_t fr = A(c, 1);
    double out[4];
    int rect = transform_corners(A(c, 0), (int32_t)gr32(fr) / 65536.0, (int32_t)gr32(fr + 4) / 65536.0,
                                 (int32_t)gr32(fr + 8) / 65536.0, (int32_t)gr32(fr + 12) / 65536.0, out, A(c, 2));
    for (int k = 0; k < 4; ++k) gw32(fr + 4 * (uint32_t)k, (uint32_t)to_fixed(out[k], 0));
    R32(c, (uint32_t)rect);
}

BRIDGE(b_TransformRect)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, 0);
        return;
    }
    uint32_t r = A(c, 1);
    double out[4];
    int rect = transform_corners(A(c, 0), (int16_t)gr16(r + 2), (int16_t)gr16(r), (int16_t)gr16(r + 6),
                                 (int16_t)gr16(r + 4), out, A(c, 2));
    gw16(r, (uint16_t)whole(out[1]));
    gw16(r + 2, (uint16_t)whole(out[0]));
    gw16(r + 4, (uint16_t)whole(out[3]));
    gw16(r + 6, (uint16_t)whole(out[2]));
    R32(c, (uint32_t)rect);
}

BRIDGE(b_TransformRgn)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct qrgn r;
    qrgn_init(&r);
    int32_t m[9];
    memcpy(m, AP(c, 0), sizeof(m));
    qd_rgn_read(A(c, 1), &r);
    qt_region_transform(&r, m);
    int32_t err = qd_rgn_write(A(c, 1), &r);
    qrgn_free(&r);
    R32(c, (uint32_t)err);
}

static const struct bridge_def defs[] = {
    BFN("_SetIdentityMatrix", b_SetIdentityMatrix),
    BFN("_RectMatrix", b_RectMatrix),
    BFN("_MapMatrix", b_MapMatrix),
    BFN("_TranslateMatrix", b_TranslateMatrix),
    BFN("_ScaleMatrix", b_ScaleMatrix),
    BFN("_RotateMatrix", b_RotateMatrix),
    BFN("_SkewMatrix", b_SkewMatrix),
    BFN("_ConcatMatrix", b_ConcatMatrix),
    BFN("_InverseMatrix", b_InverseMatrix),
    BFN("_GetMatrixType", b_GetMatrixType),
    BFN("_CopyMatrix", b_CopyMatrix),
    BFN("_EqualMatrix", b_EqualMatrix),
    BFN("_TransformPoints", b_TransformPoints),
    BFN("_TransformFixedPoints", b_TransformFixedPoints),
    BFN("_TransformFixedRect", b_TransformFixedRect),
    BFN("_TransformRect", b_TransformRect),
    BFN("_TransformRgn", b_TransformRgn),
};

void qt_matrix_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
