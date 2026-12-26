#ifndef AUDIO_CHECK_H
#define AUDIO_CHECK_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline int audio_check_muted(void)
{
    const char *mute = getenv("S32_MUTE");
    if (!mute || !mute[0] || !strcmp(mute, "0")) {
        printf("refusing to play sound: S32_MUTE is not set\n");
        return 0;
    }
    return 1;
}

static inline unsigned long long stats_field(const char *line, const char *key)
{
    const char *p = strstr(line, key);
    return p ? strtoull(p + strlen(key), NULL, 10) : 0;
}

static inline double stats_double(const char *line, const char *key)
{
    const char *p = strstr(line, key);
    return p ? strtod(p + strlen(key), NULL) : 0;
}

static inline int read_le32(const unsigned char *p)
{
    return (int)(p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24));
}

static inline void audio_check_capture_tap(int tap, double frequency, double amplitude, int inverted_pair)
{
    const char *base = getenv("S32_AUDIO_CAPTURE");
    if (!base || !base[0]) {
        printf("capture: not enabled\n");
        return;
    }
    char path[1100];
    if (tap == 1) snprintf(path, sizeof(path), "%s", base);
    else snprintf(path, sizeof(path), "%s.%d", base, tap);
    char stats_path[1100];
    snprintf(stats_path, sizeof(stats_path), "%s.stats", base);
    FILE *f = fopen(stats_path, "r");
    char line[1024] = "", wanted[16];
    snprintf(wanted, sizeof(wanted), "tap %d ", tap);
    while (f && fgets(line, sizeof(line), f)) {
        if (!strncmp(line, wanted, strlen(wanted))) break;
        line[0] = 0;
    }
    if (f) fclose(f);
    unsigned long long device_bytes = stats_field(line, "device_bytes=");
    unsigned long long device_nonzero = stats_field(line, "device_nonzero_bytes=");
    double device_peak = stats_double(line, "device_peak=");
    printf("tap %d: buffers reached the device: %s\n", tap, device_bytes > 0 ? "yes" : "no");
    printf("tap %d: device output silent: %s\n", tap, line[0] && device_nonzero == 0 && device_peak == 0 ? "yes" : "no");

    f = fopen(path, "rb");
    unsigned char header[44];
    if (!f || fread(header, 1, 44, f) != 44 || memcmp(header, "RIFF", 4)) {
        printf("tap %d: capture missing\n", tap);
        if (f) fclose(f);
        return;
    }
    int channels = header[22] | (header[23] << 8);
    int rate = read_le32(header + 24);
    int bytes = read_le32(header + 40);
    int frames = channels ? bytes / (4 * channels) : 0;
    float *samples = malloc((size_t)bytes + 4);
    int got = samples ? (int)fread(samples, 1, (size_t)bytes, f) : 0;
    fclose(f);
    if (got < bytes) frames = got / (4 * (channels ? channels : 1));
    printf("tap %d: captured a quarter second: %s\n", tap, rate > 0 && frames >= rate / 4 ? "yes" : "no");
    if (!samples || frames < 1000) {
        free(samples);
        return;
    }
    int skip = frames / 10;
    double peak = 0, dot = 0;
    static int waves[4096];
    int count = 0, last = -1, sign = 0;
    memset(waves, 0, sizeof(waves));
    for (int i = skip; i < frames; ++i) {
        double a = samples[i * channels];
        if (fabs(a) > peak) peak = fabs(a);
        if (channels > 1) dot += a * samples[i * channels + 1];
    }
    for (int i = skip; i < frames; ++i) {
        double a = samples[i * channels];
        if (fabs(a) <= peak * 0.05) continue;
        int now = a < 0 ? -1 : 1;
        if (sign < 0 && now > 0) {
            if (last >= 0 && i - last < 4096) ++waves[i - last], ++count;
            last = i;
        }
        sign = now;
    }
    // The waves around the middle one, so a gap on a busy machine does not matter.
    double length = 0, taken = 0;
    for (int k = 0, below = 0; k < 4096; below += waves[k++]) {
        if (below + waves[k] <= count / 4 || below >= count - count / 4) continue;
        length += (double)k * waves[k];
        taken += waves[k];
    }
    double estimate = length > 0 ? rate * taken / length : 0;
    if (amplitude < 0) printf("tap %d: captured audible output: %s\n", tap, peak > 0.02 ? "yes" : "no");
    else printf("tap %d: captured peak near %.2f: %s\n", tap, amplitude, fabs(peak - amplitude) < 0.03 ? "yes" : "no");
    printf("tap %d: captured frequency near %.0f Hz: %s\n", tap, frequency,
           fabs(estimate - frequency) < frequency * 0.03 ? "yes" : "no");
    if (inverted_pair) printf("tap %d: second channel inverted: %s\n", tap, channels > 1 && dot < 0 ? "yes" : "no");
    if (getenv("AUDIO_CHECK_VERBOSE"))
        fprintf(stderr, "tap %d: %d ch %d Hz %d frames peak %f freq %f dot %f\n", tap, channels, rate, frames, peak,
                estimate, dot);
    free(samples);
}

static inline void audio_check_taps(const char *label)
{
    const char *base = getenv("S32_AUDIO_CAPTURE");
    char path[1100];
    snprintf(path, sizeof(path), "%s.stats", base ? base : "");
    FILE *f = base && base[0] ? fopen(path, "r") : NULL;
    if (!f) {
        printf("%s: no capture statistics\n", label);
        return;
    }
    char line[1024];
    int taps = 0;
    while (fgets(line, sizeof(line), f)) {
        const char *kind = strstr(line, "kind=");
        char name[32] = "?";
        if (kind) sscanf(kind + 5, "%31s", name);
        unsigned long long frames = stats_field(line, "frames=");
        double rendered = stats_double(line, "rendered_peak=");
        unsigned long long device_bytes = stats_field(line, "device_bytes=");
        unsigned long long device_nonzero = stats_field(line, "device_nonzero_bytes=");
        double device_peak = stats_double(line, "device_peak=");
        printf("%s: tap kind %s: frames %s, rendered audio %s, reached the device %s, device silent %s\n", label, name,
               frames ? "yes" : "no", rendered > 0 ? "yes" : "no", device_bytes ? "yes" : "no",
               device_nonzero == 0 && device_peak == 0 ? "yes" : "no");
        ++taps;
    }
    fclose(f);
    if (!taps) printf("%s: no taps\n", label);
}

static inline void audio_check_capture(double frequency, double amplitude, int inverted_pair)
{
    audio_check_capture_tap(1, frequency, amplitude, inverted_pair);
}

#endif
