// HD rumble -> DualSense haptic audio (runtime/dualsense/hd_haptics.c), with synthetic values only: no game files, no
// controller, no audio device. make test-hd-haptics
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/dualsense/hd_haptics.h"

#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);               \
            fprintf(stderr, __VA_ARGS__);                                      \
            fprintf(stderr, "\n");                                             \
            return 1;                                                          \
        }                                                                      \
    } while (0)

enum { RATE = 48000, CH = 4 };
static const double tau = 6.283185307179586;
static float buf[RATE * CH], mono[RATE];

static void tone(HdHaptics *h, int side, float la, float lf, float ha, float hf) {
    VibrationValue v = {la, lf, ha, hf};
    hd_haptics_set(h, side, &v, 0);
}

static void channel(const float *in, int frames, int ch, float *out) {
    for (int i = 0; i < frames; i++) out[i] = in[i * CH + ch];
}

static double rms(const float *x, int n) {
    double s = 0;
    for (int i = 0; i < n; i++) s += (double)x[i] * x[i];
    return sqrt(s / n);
}

static double power_at(const float *x, int n, double hz) {  // Goertzel
    double w = tau * hz / RATE, c = 2 * cos(w), s1 = 0, s2 = 0;
    for (int i = 0; i < n; i++) {
        double s0 = x[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return (s1 * s1 + s2 * s2 - c * s1 * s2) / ((double)n * n);
}

static double dominant(const float *x, int n, double lo, double hi) {
    double best = lo, bp = -1;
    for (double f = lo; f <= hi; f += 0.5) {
        double p = power_at(x, n, f);
        if (p > bp) bp = p, best = f;
    }
    return best;
}

static float max_step(const float *x, int n) {
    float m = 0;
    for (int i = 1; i < n; i++) m = fmaxf(m, fabsf(x[i] - x[i - 1]));
    return m;
}

// Renders one side's steady tone (after the ramp) and returns that channel in mono[0..half).
static int steady(HdHaptics *h, int side, float la, float lf, float ha, float hf) {
    tone(h, side, la, lf, ha, hf);
    hd_haptics_render(h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);  // past the 4 ms ramp
    hd_haptics_render(h, buf, RATE / 2, CH, HD_HAPTICS_MAP_DUALSENSE);
    channel(buf, RATE / 2, side ? 3 : 2, mono);
    return RATE / 2;
}

static int test_frequency_amplitude(void) {
    HdHaptics h;
    hd_haptics_init(&h, NULL);
    // Low band alone: gain 0.5 -> peak 0.5 * a, still linear in the limiter (knee 0.5).
    float lows[] = {40.875f, 100, 160, 300, 626.25f};
    for (int i = 0; i < 5; i++) {
        int n = steady(&h, HD_HAPTICS_LEFT, .8f, lows[i], 0, 320);
        double f = dominant(mono, n, lows[i] * .7, lows[i] * 1.3), r = rms(mono, n), want = .5 * .8 / sqrt(2);
        CHECK(fabs(f - lows[i]) <= 1, "low %.3f Hz measured %.2f Hz", lows[i], f);
        CHECK(fabs(r - want) < want * .01, "low %.3f Hz rms %.4f want %.4f", lows[i], r, want);
    }
    float highs[] = {81.75f, 320, 700, 1252.5f};
    for (int i = 0; i < 4; i++) {
        int n = steady(&h, HD_HAPTICS_RIGHT, 0, 160, .5f, highs[i]);
        double f = dominant(mono, n, highs[i] * .7, highs[i] * 1.3), r = rms(mono, n), want = .5 * .5 / sqrt(2);
        CHECK(fabs(f - highs[i]) <= 1, "high %.3f Hz measured %.2f Hz", highs[i], f);
        CHECK(fabs(r - want) < want * .01, "high %.3f Hz rms %.4f want %.4f", highs[i], r, want);
    }
    // Both bands: each shows at its own frequency with its own amplitude (small values: no limiting).
    int n = steady(&h, HD_HAPTICS_LEFT, .4f, 160, .2f, 320);
    double a160 = 2 * sqrt(power_at(mono, n, 160)), a320 = 2 * sqrt(power_at(mono, n, 320));
    CHECK(fabs(a160 - .5 * .4) < .005 && fabs(a320 - .5 * .2) < .005, "two bands %.4f %.4f", a160, a320);
    // Linear in amplitude below the knee.
    n = steady(&h, HD_HAPTICS_LEFT, .25f, 200, 0, 320);
    double r1 = rms(mono, n);
    n = steady(&h, HD_HAPTICS_LEFT, .5f, 200, 0, 320);
    CHECK(fabs(rms(mono, n) / r1 - 2) < .01, "amplitude not linear: %.4f", rms(mono, n) / r1);
    return 0;
}

static int test_left_right(void) {
    HdHaptics h;
    hd_haptics_init(&h, NULL);
    tone(&h, HD_HAPTICS_LEFT, 1, 150, 0, 320);
    hd_haptics_render(&h, buf, RATE / 4, CH, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = 0; i < RATE / 4; i++)
        CHECK(buf[i * CH] == 0 && buf[i * CH + 1] == 0 && buf[i * CH + 3] == 0, "left only: frame %d leaks", i);
    channel(buf, RATE / 4, 2, mono);
    CHECK(rms(mono, RATE / 4) > .2, "left silent");

    hd_haptics_init(&h, NULL);
    tone(&h, HD_HAPTICS_RIGHT, 0, 160, 1, 400);
    hd_haptics_render(&h, buf, RATE / 4, CH, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = 0; i < RATE / 4; i++)
        CHECK(buf[i * CH] == 0 && buf[i * CH + 1] == 0 && buf[i * CH + 2] == 0, "right only: frame %d leaks", i);
    channel(buf, RATE / 4, 3, mono);
    CHECK(rms(mono, RATE / 4) > .2, "right silent");

    // Both at once, different tones: each channel carries only its own.
    tone(&h, HD_HAPTICS_LEFT, .6f, 100, 0, 320);
    tone(&h, HD_HAPTICS_RIGHT, .6f, 250, 0, 320);
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    hd_haptics_render(&h, buf, RATE / 2, CH, HD_HAPTICS_MAP_DUALSENSE);
    channel(buf, RATE / 2, 2, mono);
    CHECK(fabs(dominant(mono, RATE / 2, 50, 400) - 100) <= 1 && power_at(mono, RATE / 2, 250) < 1e-6, "left mixes");
    channel(buf, RATE / 2, 3, mono);
    CHECK(fabs(dominant(mono, RATE / 2, 50, 400) - 250) <= 1 && power_at(mono, RATE / 2, 100) < 1e-6, "right mixes");

    // The channel order is the caller's (SDL's mapping is measured separately): swapped, and a stereo buffer.
    hd_haptics_render(&h, buf, RATE / 4, CH, (HdHapticsMap){3, 2});
    channel(buf, RATE / 4, 3, mono);
    CHECK(fabs(dominant(mono, RATE / 4, 50, 400) - 100) <= 2, "swapped map: left not on channel 3");
    float st[2 * 4800];
    hd_haptics_render(&h, st, 4800, 2, (HdHapticsMap){0, 1});
    float l = 0, r = 0;
    for (int i = 0; i < 4800; i++) l = fmaxf(l, fabsf(st[2 * i])), r = fmaxf(r, fabsf(st[2 * i + 1]));
    CHECK(l > .2f && r > .2f, "stereo map %.3f %.3f", l, r);
    // A channel the buffer does not have, or -1, drops that side without writing out of bounds.
    float two[2 * 480 + 1];
    two[2 * 480] = 42;
    hd_haptics_render(&h, two, 480, 2, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = 0; i < 2 * 480; i++) CHECK(two[i] == 0, "out-of-range map wrote %d", i);
    CHECK(two[2 * 480] == 42, "wrote past the buffer");
    hd_haptics_render(&h, buf, 480, CH, (HdHapticsMap){-1, 3});
    for (int i = 0; i < 480; i++) CHECK(buf[i * CH + 2] == 0, "disabled left written");
    return 0;
}

static int test_continuity(void) {
    HdHaptics h;
    hd_haptics_init(&h, NULL);
    // Every change at a random-looking instant, some at full amplitude and mid-cycle: a phase reset or an amplitude
    // step would jump by up to 0.5; a click-free signal moves at most by its own slope, 2 pi f peak / rate.
    struct { float la, lf, ha, hf; int frames; } seq[] = {
        {1, 100, 0, 320, 4801}, {0, 100, 0, 320, 777}, {1, 300, 0, 320, 1201}, {.2f, 120, 0, 320, 333},
        {1, 60, 0, 320, 2900},  {1, 300, 0, 320, 17},  {0, 60, 0, 320, 4000},  {.7f, 200, .7f, 300, 1500},
        {0, 160, 1, 120, 999},  {0, 160, 0, 120, 2400},
    };
    int total = 0;
    for (size_t i = 0; i < sizeof seq / sizeof *seq; i++) {
        tone(&h, HD_HAPTICS_LEFT, seq[i].la, seq[i].lf, seq[i].ha, seq[i].hf);
        hd_haptics_render(&h, buf + total * CH, seq[i].frames, CH, HD_HAPTICS_MAP_DUALSENSE);
        total += seq[i].frames;
    }
    channel(buf, total, 2, mono);
    // The steepest segment above: gain 0.5 * (0.7 * 200 Hz + 0.7 * 300 Hz), plus the amplitude ramp (0.5 per 4 ms).
    float bound = (float)(tau * .5 * (.7 * 200 + .7 * 300) / RATE) * 1.1f + .5f / (RATE * 4 / 1000) + 1e-3f;
    float step = max_step(mono, total);
    CHECK(step <= bound, "click: max sample step %.4f > %.4f", step, bound);

    // The same with ramps off jumps: proves the measurement can see a click.
    HdHapticsParams p;
    hd_haptics_default_params(&p);
    p.ramp_ms = 0;
    hd_haptics_init(&h, &p);
    hd_haptics_render(&h, buf, 120, CH, HD_HAPTICS_MAP_DUALSENSE);  // silent, the phase runs a quarter cycle on
    tone(&h, HD_HAPTICS_LEFT, 1, 100, 0, 320);                      // so this starts mid-cycle
    hd_haptics_render(&h, buf + 120 * CH, 120, CH, HD_HAPTICS_MAP_DUALSENSE);
    channel(buf, 240, 2, mono);
    CHECK(max_step(mono, 240) > .2f, "ramp-less onset should click (%.3f)", max_step(mono, 240));
    return 0;
}

static int test_silence(void) {
    HdHaptics h;
    hd_haptics_init(&h, NULL);
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);  // at rest from the start
    for (int i = 0; i < RATE / 10 * CH; i++) CHECK(buf[i] == 0, "rest not silent at %d", i);
    tone(&h, HD_HAPTICS_LEFT, 1, 160, 1, 320);
    tone(&h, HD_HAPTICS_RIGHT, 1, 90, 1, 1000);
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    VibrationValue zero = {0, 160, 0, 320};
    hd_haptics_set(&h, HD_HAPTICS_LEFT, &zero, 0);
    hd_haptics_set(&h, HD_HAPTICS_RIGHT, &zero, 0);
    int ramp = RATE * 4 / 1000 + RATE / 1000;  // 4 ms ramp, picked up within 1 ms
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = ramp * CH; i < RATE / 10 * CH; i++) CHECK(buf[i] == 0, "not exactly 0 after the ramp: %d", i);
    // The game's rest value with a frequency outside the band, and expiry of a stale target, also end in 0.
    VibrationValue odd = {0, 9999, 0, -5};
    hd_haptics_set(&h, HD_HAPTICS_LEFT, &odd, 0);
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = 0; i < RATE / 10 * CH; i++) CHECK(buf[i] == 0, "rest with odd frequencies not silent");

    VibrationValue on = {.5f, 160, 0, 320};
    hd_haptics_set(&h, HD_HAPTICS_LEFT, &on, 10.0);
    hd_haptics_set(&h, HD_HAPTICS_RIGHT, &on, 10.05);
    hd_haptics_expire(&h, 10.08, .1);  // neither is stale
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    channel(buf, RATE / 10, 2, mono);
    CHECK(rms(mono, RATE / 10) > .1, "expired too early");
    hd_haptics_expire(&h, 10.12, .1);  // left is stale, right is not
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = ramp; i < RATE / 10; i++) CHECK(buf[i * CH + 2] == 0, "stale left still on");
    channel(buf, RATE / 10, 3, mono);
    CHECK(rms(mono, RATE / 10) > .1, "fresh right expired");
    // The audio thread's expiry never waits: with a writer in the middle it gives up, and works once it is gone.
    hd_haptics_set(&h, HD_HAPTICS_RIGHT, &on, 20.0);
    atomic_flag_test_and_set(&h.writer);
    CHECK(!hd_haptics_try_expire(&h, 30.0, .1), "try_expire waited for or ignored a writer");
    atomic_flag_clear(&h.writer);
    CHECK(hd_haptics_try_expire(&h, 30.0, .1), "try_expire failed with no writer");
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = ramp; i < RATE / 10; i++) CHECK(buf[i * CH + 3] == 0, "try_expire left the stale right on");
    return 0;
}

static int finite_bounded(const float *x, int n, float limit) {
    for (int i = 0; i < n; i++)
        if (!isfinite(x[i]) || fabsf(x[i]) > limit) return 0;
    return 1;
}

static int test_sanitize(void) {
    HdHaptics h;
    hd_haptics_init(&h, NULL);
    // Non-finite and negative amplitudes are 0.
    VibrationValue bad[] = {{NAN, 160, NAN, 320}, {-1, 160, -.5f, 320}, {-INFINITY, NAN, -0.0f, INFINITY}};
    for (int k = 0; k < 3; k++) {
        hd_haptics_set(&h, HD_HAPTICS_LEFT, &bad[k], 0);
        hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
        for (int i = 0; i < RATE / 10 * CH; i++) CHECK(buf[i] == 0, "bad amplitude %d not silent", k);
    }
    // Amplitude above 1 is 1.
    int n = steady(&h, HD_HAPTICS_LEFT, 1, 200, 0, 320);
    double r1 = rms(mono, n);
    n = steady(&h, HD_HAPTICS_LEFT, 7, 200, 0, 320);
    CHECK(fabs(rms(mono, n) - r1) < 1e-6, "amplitude 7 not clamped to 1");
    // Frequencies: clamped to the band, non-finite to the rest frequency.
    struct { float lf, want; } low[] = {{5000, 626.25f}, {-3, 40.875f}, {0, 40.875f}, {NAN, 160}, {INFINITY, 160}};
    for (int k = 0; k < 5; k++) {
        n = steady(&h, HD_HAPTICS_LEFT, .5f, low[k].lf, 0, 320);
        double f = dominant(mono, n, 20, 800);
        CHECK(fabs(f - low[k].want) <= 1, "low %.1f Hz -> %.2f, want %.3f", low[k].lf, f, low[k].want);
        CHECK(finite_bounded(mono, n, 1), "low %.1f Hz not finite", low[k].lf);
    }
    struct { float hf, want; } high[] = {{1e9f, 1252.5f}, {10, 81.75f}, {NAN, 320}};
    for (int k = 0; k < 3; k++) {
        n = steady(&h, HD_HAPTICS_RIGHT, 0, 160, .5f, high[k].hf);
        double f = dominant(mono, n, 40, 1400);
        CHECK(fabs(f - high[k].want) <= 1, "high %.1f Hz -> %.2f, want %.3f", high[k].hf, f, high[k].want);
    }
    // Unknown sides and NULL are ignored.
    VibrationValue loud = {1, 160, 1, 320};
    hd_haptics_init(&h, NULL);
    hd_haptics_set(&h, 2, &loud, 0);
    hd_haptics_set(&h, -1, &loud, 0);
    hd_haptics_set(&h, HD_HAPTICS_LEFT, NULL, 0);
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = 0; i < RATE / 10 * CH; i++) CHECK(buf[i] == 0, "bad side drove an actuator");
    // Parameters: garbage falls back to defaults, a bad curve to flat.
    HdHapticsParams p;
    hd_haptics_default_params(&p);
    p.sample_rate = NAN, p.ramp_ms = -1, p.gain = INFINITY, p.low_gain = NAN, p.limit = -2, p.curve_points = 99;
    hd_haptics_init(&h, &p);
    CHECK(h.p.sample_rate == 48000 && h.p.ramp_ms == 4 && h.p.gain == .5f && h.p.low_gain == 1 && h.p.limit == 1 &&
              h.p.curve_points == 0, "parameters not sanitized");
    hd_haptics_default_params(&p);
    p.curve_points = 2, p.curve_hz[0] = 300, p.curve_hz[1] = 100;  // descending
    hd_haptics_init(&h, &p);
    CHECK(h.p.curve_points == 0, "unordered curve kept");
    // Per-side gain: the right actuator at half, the left untouched; garbage falls back to 1.
    hd_haptics_default_params(&p);
    p.side_gain[1] = .5f;
    hd_haptics_init(&h, &p);
    tone(&h, HD_HAPTICS_LEFT, .8f, 160, 0, 320);
    tone(&h, HD_HAPTICS_RIGHT, .8f, 160, 0, 320);
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    hd_haptics_render(&h, buf, RATE / 10, CH, HD_HAPTICS_MAP_DUALSENSE);
    float pl = 0, pr = 0;
    for (int i = 0; i < RATE / 10; i++) pl = fmaxf(pl, fabsf(buf[i * CH + 2])), pr = fmaxf(pr, fabsf(buf[i * CH + 3]));
    CHECK(fabsf(pl - .4f) < .01f && fabsf(pr - .2f) < .01f, "side gain: left %.3f right %.3f", pl, pr);
    p.side_gain[0] = NAN, p.side_gain[1] = -1;
    hd_haptics_init(&h, &p);
    CHECK(h.p.side_gain[0] == 1 && h.p.side_gain[1] == 1, "side gain not sanitized");
    // Full scale on both bands, both sides, with a big gain: the limiter keeps it finite and under the limit.
    hd_haptics_default_params(&p);
    p.gain = 20;
    hd_haptics_init(&h, &p);
    tone(&h, HD_HAPTICS_LEFT, 1, 160, 1, 320);
    tone(&h, HD_HAPTICS_RIGHT, 1, 626.25f, 1, 1252.5f);
    hd_haptics_render(&h, buf, RATE / 4, CH, HD_HAPTICS_MAP_DUALSENSE);
    CHECK(finite_bounded(buf, RATE / 4 * CH, 1), "limiter let a sample past 1");
    return 0;
}

static int test_curve_and_gains(void) {
    HdHapticsParams p;
    hd_haptics_default_params(&p);
    p.curve_points = 3;
    p.curve_hz[0] = 100, p.curve_hz[1] = 200, p.curve_hz[2] = 400;
    p.curve_gain[0] = .5f, p.curve_gain[1] = 1, p.curve_gain[2] = .25f;
    p.high_gain = .5f;
    HdHaptics h;
    hd_haptics_init(&h, &p);
    struct { float hz, gain; } at[] = {{50, .5f}, {100, .5f}, {141.42136f, .75f}, {200, 1}, {282.84271f, .625f}, {600, .25f}};
    for (int k = 0; k < 6; k++) {
        int n = steady(&h, HD_HAPTICS_LEFT, .8f, at[k].hz < 40.875f ? 40.875f : at[k].hz, 0, 320);
        double want = .5 * .8 * at[k].gain / sqrt(2);
        CHECK(fabs(rms(mono, n) - want) < want * .01, "curve at %.1f Hz: rms %.4f want %.4f", at[k].hz, rms(mono, n), want);
    }
    int n = steady(&h, HD_HAPTICS_LEFT, 0, 160, .8f, 200);  // high band: its own gain times the curve
    double want = .5 * .8 * .5 / sqrt(2);
    CHECK(fabs(rms(mono, n) - want) < want * .01, "high band gain: rms %.4f want %.4f", rms(mono, n), want);
    hd_haptics_set_gain(&h, .25f);
    n = steady(&h, HD_HAPTICS_LEFT, 0, 160, .8f, 200);
    CHECK(fabs(rms(mono, n) - want / 2) < want * .01, "set_gain: rms %.4f want %.4f", rms(mono, n), want / 2);
    // Another sample rate keeps the frequency.
    hd_haptics_default_params(&p);
    p.sample_rate = 44100;
    hd_haptics_init(&h, &p);
    tone(&h, HD_HAPTICS_LEFT, .5f, 200, 0, 320);
    hd_haptics_render(&h, buf, 44100, CH, HD_HAPTICS_MAP_DUALSENSE);
    int crossings = 0;
    for (int i = 4411; i < 44100; i++) crossings += (buf[(i - 1) * CH + 2] < 0) != (buf[i * CH + 2] < 0);
    CHECK(abs(crossings - 360) <= 2, "44.1 kHz: %d zero crossings in 0.9 s, want 360", crossings);
    return 0;
}

// low_freq_scale moves the low band's output frequency: 1 (the default) changes no sample, .75 plays 160 Hz at 120.
static int test_low_freq_scale(void) {
    static float a[RATE * CH], b[RATE * CH], x[RATE];
    HdHaptics h;
    HdHapticsParams p;
    hd_haptics_default_params(&p);
    CHECK(p.low_freq_scale == 1, "default scale %g", p.low_freq_scale);
    static const float bad[] = {0, -1, NAN, INFINITY};
    for (int k = 0; k < 4; k++) {
        p.low_freq_scale = bad[k];
        hd_haptics_init(&h, &p);
        CHECK(h.p.low_freq_scale == 1, "scale %g became %g", bad[k], h.p.low_freq_scale);
    }
    p.low_freq_scale = .01f; hd_haptics_init(&h, &p);
    CHECK(h.p.low_freq_scale == HD_HAPTICS_FREQ_SCALE_MIN, "low limit");
    p.low_freq_scale = 50; hd_haptics_init(&h, &p);
    CHECK(h.p.low_freq_scale == HD_HAPTICS_FREQ_SCALE_MAX, "high limit");

    for (int run = 0; run < 2; run++) {  // against no parameters at all, both bands, with changes on the way
        p.low_freq_scale = 1;
        hd_haptics_init(&h, run ? &p : NULL);
        for (int k = 0; k < 10; k++) {
            tone(&h, k & 1, .1f * (float)k, 41 + 60.0f * (float)k, .3f, 90 + 100.0f * (float)k);
            hd_haptics_render(&h, (run ? b : a) + k * 4800 * CH, 4800, CH, HD_HAPTICS_MAP_DUALSENSE);
        }
    }
    CHECK(memcmp(a, b, sizeof a) == 0, "scale 1 changes the output");

    p.low_freq_scale = .75f;
    for (int side = 0; side < 2; side++) {
        hd_haptics_init(&h, &p);
        tone(&h, side, .5f, 160, 0, 320);
        hd_haptics_render(&h, a, 4800, CH, HD_HAPTICS_MAP_DUALSENSE);  // (past the ramp)
        hd_haptics_render(&h, a, RATE, CH, HD_HAPTICS_MAP_DUALSENSE);
        channel(a, RATE, 2 + side, x);
        double hz = dominant(x, RATE, 40, 400), level = rms(x, RATE);
        CHECK(fabs(hz - 120) <= 1, "160 Hz at .75 plays %g Hz", hz);
        CHECK(fabs(level - .25 / sqrt(2)) < .002, "the level changed: rms %g", level);
    }
    // The high band keeps its frequency; the low one stays inside its band; the curve sees the frequency played.
    hd_haptics_init(&h, &p);
    tone(&h, HD_HAPTICS_LEFT, 0, 160, .5f, 320);
    hd_haptics_render(&h, a, RATE, CH, HD_HAPTICS_MAP_DUALSENSE);
    channel(a, RATE, 2, x);
    CHECK(fabs(dominant(x, RATE, 81, 600) - 320) <= 1, "the high band moved");
    tone(&h, HD_HAPTICS_LEFT, .5f, 45, 0, 320);
    hd_haptics_render(&h, a, RATE, CH, HD_HAPTICS_MAP_DUALSENSE);
    CHECK(h.voice[0].target[1] == HD_HAPTICS_LOW_MIN_HZ, "45 Hz at .75: %g", h.voice[0].target[1]);
    p.curve_points = 2;
    p.curve_hz[0] = 120; p.curve_gain[0] = .5f;
    p.curve_hz[1] = 160; p.curve_gain[1] = 1;
    hd_haptics_init(&h, &p);
    tone(&h, HD_HAPTICS_LEFT, .5f, 160, 0, 320);
    hd_haptics_render(&h, a, 4800, CH, HD_HAPTICS_MAP_DUALSENSE);
    hd_haptics_render(&h, a, RATE, CH, HD_HAPTICS_MAP_DUALSENSE);
    channel(a, RATE, 2, x);
    CHECK(fabs(rms(x, RATE) - .125 / sqrt(2)) < .002, "the curve at 120 Hz: rms %g", rms(x, RATE));
    // Changed while a tone plays: it glides to the new frequency (no jump in the output) and keeps its level.
    hd_haptics_init(&h, NULL);
    tone(&h, HD_HAPTICS_LEFT, .5f, 160, 0, 320);
    hd_haptics_render(&h, a, 4800, CH, HD_HAPTICS_MAP_DUALSENSE);
    float last = a[4799 * CH + 2];
    static const struct { float set; double hz; } live[] = {{.75f, 120}, {NAN, 160}, {.01f, 40.875}, {1, 160}};
    for (int k = 0; k < 4; k++) {
        hd_haptics_set_low_freq_scale(&h, live[k].set);
        hd_haptics_render(&h, a, RATE, CH, HD_HAPTICS_MAP_DUALSENSE);
        channel(a, RATE, 2, x);
        float jump = fabsf(x[0] - last);
        for (int i = 1; i < RATE; i++) jump = fmaxf(jump, fabsf(x[i] - x[i - 1]));
        CHECK(jump < .25 * 2 * 3.1416 * 161 / RATE, "live scale %g: a jump of %g", live[k].set, jump);
        last = x[RATE - 1];
        double hz = dominant(x, RATE, 40, 400);
        CHECK(fabs(hz - live[k].hz) <= 1, "live scale %g plays %g Hz", live[k].set, hz);
    }
    return 0;
}

static int test_deterministic(void) {
    static float a[RATE * CH], b[RATE * CH];
    for (int run = 0; run < 2; run++) {
        HdHaptics h;
        hd_haptics_init(&h, NULL);
        float *out = run ? b : a;
        int done = 0;
        for (int k = 0; k < 40; k++) {  // block sizes and values vary, identically in both runs
            tone(&h, k & 1, (k % 7) / 6.0f, 40 + 15.0f * k, (k % 5) / 4.0f, 90 + 29.0f * k);
            int frames = 100 + (k * 337) % 1100;
            hd_haptics_render(&h, out + done * CH, frames, CH, HD_HAPTICS_MAP_DUALSENSE);
            done += frames;
        }
        CHECK(done <= RATE, "test buffer");
    }
    CHECK(memcmp(a, b, sizeof a) == 0, "two identical runs differ");
    // Splitting the same render into other block sizes changes nothing either (targets are read on 1 ms steps).
    HdHaptics h;
    hd_haptics_init(&h, NULL);
    tone(&h, HD_HAPTICS_LEFT, .9f, 77, .3f, 500);
    hd_haptics_render(&h, a, 9600, CH, HD_HAPTICS_MAP_DUALSENSE);
    hd_haptics_init(&h, NULL);
    tone(&h, HD_HAPTICS_LEFT, .9f, 77, .3f, 500);
    for (int i = 0; i < 9600; i += 480) hd_haptics_render(&h, b + i * CH, 480, CH, HD_HAPTICS_MAP_DUALSENSE);
    CHECK(memcmp(a, b, 9600 * CH * sizeof *a) == 0, "block size changes the output");
    return 0;
}

static HdHaptics shared;
static atomic_int stop;
static void *writer(void *arg) {
    int side = (int)(intptr_t)arg;
    for (unsigned k = 0; !stop; k++) {
        VibrationValue v = {(k % 11) / 10.0f, 40 + (k % 500), (k % 3) / 2.0f, 80 + (k % 1100)};
        hd_haptics_set(&shared, side, &v, k);
        if (side) hd_haptics_expire(&shared, k, 1e9);
    }
    return NULL;
}

static int test_threads(void) {
    hd_haptics_init(&shared, NULL);
    pthread_t t[2];
    pthread_create(&t[0], NULL, writer, (void *)(intptr_t)0);
    pthread_create(&t[1], NULL, writer, (void *)(intptr_t)1);
    int ok = 1;
    for (int k = 0; k < 40 && ok; k++) {
        hd_haptics_render(&shared, buf, 4800, CH, HD_HAPTICS_MAP_DUALSENSE);
        ok = finite_bounded(buf, 4800 * CH, 1);
    }
    stop = 1;
    pthread_join(t[0], NULL);
    pthread_join(t[1], NULL);
    CHECK(ok, "render under concurrent writers produced a bad sample");
    return 0;
}

int main(void) {
    int fails = test_frequency_amplitude() + test_left_right() + test_continuity() + test_silence() + test_sanitize() +
                test_curve_and_gains() + test_low_freq_scale() + test_deterministic() + test_threads();
    if (fails) return 1;
    puts("hd_haptics: frequency, amplitude, left/right, continuity, silence, sanitizing, curve, frequency scale, determinism and thread checks passed");
    return 0;
}
