// Renders a timed sequence of HD rumble values to a 4-channel .wav through runtime/dualsense/hd_haptics.c, to listen to
// (or play on a USB DualSense) what the haptic engine makes of them. make test-hd-haptics renders the examples.
//
//   hd_haptics_wav [-r rate] [-m left,right] [-g gain] [-p ramp_ms] [-t tail_ms] in.csv out.wav
//
// CSV, one value per line: t_ms,side,low_amp,low_freq,high_amp,high_freq (side 0 = left Joy-Con, 1 = right). Lines
// starting with '#', blank lines and a header line that is not numbers are skipped. Times must not go backwards.
// Output: 32-bit float WAVE_FORMAT_EXTENSIBLE, 4 channels (FL FR BL BR, the DualSense's speaker and actuators).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../runtime/dualsense/hd_haptics.h"

enum { CH = 4, BLOCK = 480 };

static void put16(FILE *f, unsigned v) { fputc(v & 0xff, f), fputc(v >> 8 & 0xff, f); }
static void put32(FILE *f, unsigned long v) { put16(f, v & 0xffff), put16(f, v >> 16 & 0xffff); }

static void wav_header(FILE *f, unsigned rate, unsigned long frames) {
    static const unsigned char float_guid[16] = {3, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
    unsigned long data = frames * CH * 4;
    fwrite("RIFF", 1, 4, f), put32(f, 4 + 8 + 40 + 8 + 12 + 8 + data), fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f), put32(f, 40);
    put16(f, 0xfffe), put16(f, CH), put32(f, rate), put32(f, rate * CH * 4), put16(f, CH * 4), put16(f, 32);
    put16(f, 22), put16(f, 32), put32(f, 0x33), fwrite(float_guid, 1, 16, f);  // mask: FL FR BL BR
    fwrite("fact", 1, 4, f), put32(f, 4), put32(f, frames);
    fwrite("data", 1, 4, f), put32(f, data);
}

static int render_until(HdHaptics *h, FILE *f, unsigned long *done, unsigned long until, HdHapticsMap map) {
    static float buf[BLOCK * CH];
    while (*done < until) {
        int n = until - *done < BLOCK ? (int)(until - *done) : BLOCK;
        hd_haptics_render(h, buf, n, CH, map);
        if (fwrite(buf, sizeof *buf, (size_t)n * CH, f) != (size_t)n * CH) return -1;  // (little-endian hosts only)
        *done += (unsigned long)n;
    }
    return 0;
}

static int usage(void) {
    fputs("usage: hd_haptics_wav [-r rate] [-m left,right] [-g gain] [-p ramp_ms] [-t tail_ms] in.csv out.wav\n", stderr);
    return 2;
}

int main(int argc, char **argv) {
    HdHapticsParams p;
    hd_haptics_default_params(&p);
    HdHapticsMap map = HD_HAPTICS_MAP_DUALSENSE;
    double tail_ms = 250;
    int i = 1;
    for (; i + 1 < argc && argv[i][0] == '-'; i += 2) {
        const char *v = argv[i + 1];
        if (!strcmp(argv[i], "-r")) p.sample_rate = (float)atof(v);
        else if (!strcmp(argv[i], "-g")) p.gain = (float)atof(v);
        else if (!strcmp(argv[i], "-p")) p.ramp_ms = (float)atof(v);
        else if (!strcmp(argv[i], "-t")) tail_ms = atof(v);
        else if (!strcmp(argv[i], "-m")) {
            if (sscanf(v, "%d,%d", &map.left, &map.right) != 2) return usage();
        } else return usage();
    }
    if (argc - i != 2) return usage();
    FILE *in = fopen(argv[i], "r");
    if (!in) return perror(argv[i]), 1;
    FILE *out = fopen(argv[i + 1], "wb");
    if (!out) return perror(argv[i + 1]), 1;

    HdHaptics h;
    hd_haptics_init(&h, &p);
    unsigned rate = (unsigned)h.p.sample_rate;
    wav_header(out, rate, 0);  // sizes filled in at the end
    unsigned long done = 0;
    double last_ms = 0;
    int line = 0, values = 0;
    char text[512];
    while (fgets(text, sizeof text, in)) {
        line++;
        if (text[0] == '#' || text[strspn(text, " \t\r\n")] == 0) continue;
        double t_ms;
        int side;
        VibrationValue v;
        if (sscanf(text, "%lf,%d,%f,%f,%f,%f", &t_ms, &side, &v.low_amplitude, &v.low_frequency, &v.high_amplitude,
                   &v.high_frequency) != 6) {
            if (values == 0 && (text[0] < '0' || text[0] > '9')) continue;  // header
            fprintf(stderr, "%s:%d: expected t_ms,side,low_amp,low_freq,high_amp,high_freq\n", argv[i], line);
            return 1;
        }
        if (t_ms < last_ms || t_ms != t_ms) {
            fprintf(stderr, "%s:%d: time goes backwards\n", argv[i], line);
            return 1;
        }
        if (render_until(&h, out, &done, (unsigned long)(t_ms * rate / 1000 + .5), map)) return perror(argv[i + 1]), 1;
        hd_haptics_set(&h, side, &v, t_ms / 1000);
        last_ms = t_ms;
        values++;
    }
    fclose(in);
    if (render_until(&h, out, &done, (unsigned long)((last_ms + tail_ms) * rate / 1000 + .5), map)) return 1;
    if (fseek(out, 0, SEEK_SET)) return perror(argv[i + 1]), 1;
    wav_header(out, rate, done);
    if (fclose(out)) return perror(argv[i + 1]), 1;
    printf("%s: %d values, %.3f s, %u Hz, %d channels -> %s\n", argv[i], values, (double)done / rate, rate, CH,
           argv[i + 1]);
    return 0;
}
