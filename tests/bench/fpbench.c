/* Float-heavy game-style work: a particle system over an array of structs,
   float/int conversions, and a sweep of special values through every MXCSR
   mode. The checksums must match across CPU backends. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xmmintrin.h>

struct particle {
    float x, y, vx, vy;
    float life;
    int hits;
};

static uint32_t fbits(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

static uint64_t dbits(double d)
{
    uint64_t u;
    memcpy(&u, &d, 8);
    return u;
}

static uint32_t rng = 1;

static float frand(void)
{
    rng = rng * 1664525u + 1013904223u;
    return (float)(rng >> 8) / 16777216.0f;
}

static uint32_t simulate(struct particle *p, int count, int steps)
{
    uint32_t hash = 0;
    const float dt = 1.0f / 60.0f, gravity = -9.8f, damping = 0.995f;
    for (int s = 0; s < steps; ++s) {
        for (int i = 0; i < count; ++i) {
            struct particle *q = &p[i];
            q->vy += gravity * dt;
            q->vx *= damping;
            q->vy *= damping;
            q->x += q->vx * dt;
            q->y += q->vy * dt;
            if (q->y < 0.0f) {
                q->y = -q->y;
                q->vy = -q->vy * 0.8f;
                ++q->hits;
            }
            if (q->x < 0.0f || q->x > 100.0f) q->vx = -q->vx;
            q->life -= dt;
            if (q->life <= 0.0f) {
                q->x = frand() * 100.0f;
                q->y = frand() * 50.0f;
                q->vx = frand() * 20.0f - 10.0f;
                q->vy = frand() * 20.0f;
                q->life = 1.0f + frand() * 4.0f;
            }
        }
        int cell = 0;
        for (int i = 0; i < count; i += 7) cell += (int)p[i].x * 31 + (int)(p[i].y * 4.0f);
        hash = hash * 33u + (uint32_t)cell;
    }
    for (int i = 0; i < count; ++i) hash = hash * 31u + fbits(p[i].x) + (uint32_t)p[i].hits;
    return hash;
}

static double integrate(int n)
{
    double sum = 0, x = 0, h = 1.0 / n;
    for (int i = 0; i < n; ++i) {
        double y = x * x * (1.0 - x) + 0.5 / (1.0 + x);
        sum += y * h;
        x += h;
    }
    return sum;
}

static const uint32_t fspecial[] = {
    0x00000000, 0x80000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000, 0x7fc00000,
    0xffc00000, 0x7f800001, 0x00000001, 0x807fffff, 0x00800000, 0x7f7fffff, 0x3eaaaaab,
    0x4b000000, 0xcf000000,
};

static const uint64_t dspecial[] = {
    0x0000000000000000ull, 0x8000000000000000ull, 0x3ff0000000000000ull, 0xbff0000000000000ull,
    0x7ff0000000000000ull, 0xfff0000000000000ull, 0x7ff8000000000000ull, 0xfff8000000000000ull,
    0x7ff0000000000001ull, 0x0000000000000001ull, 0x800fffffffffffffull, 0x0010000000000000ull,
    0x7fefffffffffffffull, 0x3fd5555555555555ull, 0x41dfffffffc00000ull, 0xc1e0000000200000ull,
};

static volatile float fsink;

static uint32_t special_sweep(void)
{
    static const unsigned modes[] = {0x1f80, 0x3f80, 0x5f80, 0x7f80, 0x9f80, 0x1fc0, 0x9fc0};
    unsigned nf = sizeof(fspecial) / sizeof(fspecial[0]), nd = sizeof(dspecial) / sizeof(dspecial[0]);
    float fv[16];
    double dv[16];
    uint32_t hash = 0;
    for (unsigned k = 0; k < nf; ++k) memcpy(&fv[k], &fspecial[k], 4);
    for (unsigned k = 0; k < nd; ++k) memcpy(&dv[k], &dspecial[k], 8);
    unsigned saved = _mm_getcsr();
    for (unsigned m = 0; m < sizeof(modes) / sizeof(modes[0]); ++m) {
        _mm_setcsr(modes[m]);
        for (unsigned i = 0; i < nf; ++i) {
            for (unsigned j = 0; j < nf; ++j) {
                float a = fv[i], b = fv[j];
                float s = a + b, d = a - b, p = a * b, q = a / b;
                float t = (s * a) - b;
                hash = hash * 31u + fbits(s) + 3 * fbits(d) + 5 * fbits(p) + 7 * fbits(q) + 11 * fbits(t);
                hash += (a < b) + 2 * (a == b) + 4 * (a > b) + 8 * (a <= b);
                double e = (double)a;
                hash = hash * 7u + (uint32_t)(dbits(e) >> 20) + (uint32_t)dbits(e);
                if (a == a && a < 2e9f && a > -2e9f) hash += (uint32_t)(int)a;
            }
        }
        for (unsigned i = 0; i < nd; ++i) {
            for (unsigned j = 0; j < nd; ++j) {
                double a = dv[i], b = dv[j];
                double s = a + b, d = a - b, p = a * b, q = a / b;
                double t = (s * a) - b;
                uint64_t h = dbits(s) + 3 * dbits(d) + 5 * dbits(p) + 7 * dbits(q) + 11 * dbits(t);
                hash = hash * 31u + (uint32_t)h + (uint32_t)(h >> 32);
                hash += (a < b) + 2 * (a == b) + 4 * (a > b) + 8 * (a <= b);
                float f = (float)a;
                fsink = f;
                hash = hash * 7u + fbits(f);
            }
        }
    }
    _mm_setcsr(saved);
    return hash;
}

int main(int argc, char **argv)
{
    int scale = argc > 1 ? atoi(argv[1]) : 1;
    int count = 4096;
    struct particle *p = calloc((size_t)count, sizeof(*p));
    for (int i = 0; i < count; ++i) p[i].life = 0;
    printf("particles: %08x\n", simulate(p, count, 120 * scale));
    printf("integral: %.12f\n", integrate(2000000 * scale));
    uint32_t sweep = 0;
    for (int k = 0; k < 4 * scale; ++k) sweep = sweep * 31u + special_sweep();
    printf("special: %08x\n", sweep);
    free(p);
    return 0;
}
