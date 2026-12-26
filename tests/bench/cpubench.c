#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned sieve(unsigned limit)
{
    unsigned char *composite = calloc(limit + 1, 1);
    unsigned count = 0;
    for (unsigned i = 2; i <= limit; ++i) {
        if (composite[i]) continue;
        ++count;
        for (unsigned j = i * 2; j <= limit; j += i) composite[j] = 1;
    }
    free(composite);
    return count;
}

static unsigned crc32_table[256];

static unsigned crc32(const unsigned char *data, unsigned length)
{
    unsigned crc = 0xffffffffu;
    for (unsigned i = 0; i < length; ++i) crc = crc32_table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}

static int compare(const void *a, const void *b)
{
    unsigned x = *(const unsigned *)a, y = *(const unsigned *)b;
    return (x > y) - (x < y);
}

static double mandel(int size)
{
    double total = 0;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            double cr = x * 3.0 / size - 2.0, ci = y * 2.0 / size - 1.0, zr = 0, zi = 0;
            int n = 0;
            while (n < 64 && zr * zr + zi * zi < 4.0) {
                double t = zr * zr - zi * zi + cr;
                zi = 2 * zr * zi + ci;
                zr = t;
                ++n;
            }
            total += n;
        }
    }
    return total;
}

int main(int argc, char **argv)
{
    int scale = argc > 1 ? atoi(argv[1]) : 1;
    for (unsigned i = 0; i < 256; ++i) {
        unsigned c = i;
        for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
        crc32_table[i] = c;
    }
    printf("primes: %u\n", sieve(2000000 * scale));
    unsigned n = 200000 * scale;
    unsigned *values = malloc(n * sizeof(unsigned));
    unsigned seed = 12345;
    for (unsigned i = 0; i < n; ++i) values[i] = seed = seed * 1103515245u + 12345u;
    printf("crc: %08x\n", crc32((const unsigned char *)values, n * sizeof(unsigned)));
    qsort(values, n, sizeof(unsigned), compare);
    printf("sorted: %u %u\n", values[0], values[n - 1]);
    free(values);
    printf("mandel: %.0f\n", mandel(300 * scale));
    return 0;
}
