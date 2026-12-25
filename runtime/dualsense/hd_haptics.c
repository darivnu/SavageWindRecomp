// HD rumble -> DualSense haptic audio (hd_haptics.h, docs/dualsense/motor.md).
#include "hd_haptics.h"

#include <math.h>
#include <string.h>

enum { HD_HAPTICS_BLOCK_MAX = 384 };  // 1 ms at the highest sample rate taken
static const double tau = 6.283185307179586;
static const float rest[4] = {0, HD_HAPTICS_LOW_REST_HZ, 0, HD_HAPTICS_HIGH_REST_HZ};
static const float band_min[2] = {HD_HAPTICS_LOW_MIN_HZ, HD_HAPTICS_HIGH_MIN_HZ};
static const float band_max[2] = {HD_HAPTICS_LOW_MAX_HZ, HD_HAPTICS_HIGH_MAX_HZ};

static unsigned float_bits(float f) {
    unsigned u;
    memcpy(&u, &f, sizeof u);
    return u;
}

static float bits_float(unsigned u) {
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

static float amplitude(float a) { return !isfinite(a) || a < 0 ? 0 : a > 1 ? 1 : a; }

static float frequency(float hz, int band) {
    if (!isfinite(hz)) return rest[1 + 2 * band];
    return hz < band_min[band] ? band_min[band] : hz > band_max[band] ? band_max[band] : hz;
}

static float positive(float v, float fallback) { return isfinite(v) && v >= 0 ? v : fallback; }

static float freq_scale(float v) {
    if (!isfinite(v) || v <= 0) return 1;
    return fminf(fmaxf(v, HD_HAPTICS_FREQ_SCALE_MIN), HD_HAPTICS_FREQ_SCALE_MAX);
}

void hd_haptics_default_params(HdHapticsParams *p) {
    *p = (HdHapticsParams){.sample_rate = 48000, .ramp_ms = 4, .gain = .5f, .low_gain = 1, .high_gain = 1,
                            .low_freq_scale = 1, .side_gain = {1, 1}, .limit = 1};
}

void hd_haptics_configure(HdHaptics *h, const HdHapticsParams *params) {
    HdHapticsParams d, p;
    hd_haptics_default_params(&d);
    p = params ? *params : d;
    if (!isfinite(p.sample_rate) || p.sample_rate < 8000 || p.sample_rate > 384000) p.sample_rate = d.sample_rate;
    p.ramp_ms = positive(p.ramp_ms, d.ramp_ms);
    if (p.ramp_ms > 1000) p.ramp_ms = 1000;
    p.gain = positive(p.gain, d.gain);
    p.low_gain = positive(p.low_gain, d.low_gain);
    p.high_gain = positive(p.high_gain, d.high_gain);
    p.low_freq_scale = freq_scale(p.low_freq_scale);
    for (int s = 0; s < 2; s++) p.side_gain[s] = positive(p.side_gain[s], d.side_gain[s]);
    p.limit = isfinite(p.limit) && p.limit > 0 ? p.limit : d.limit;
    // A curve that is not usable as a whole (bad count, non-finite or unordered points) is dropped: flat.
    if (p.curve_points < 0 || p.curve_points > HD_HAPTICS_CURVE_MAX) p.curve_points = 0;
    for (int i = 0; i < p.curve_points; i++)
        if (!isfinite(p.curve_hz[i]) || p.curve_hz[i] <= 0 || (i && p.curve_hz[i] <= p.curve_hz[i - 1]) ||
            !isfinite(p.curve_gain[i]) || p.curve_gain[i] < 0)
            p.curve_points = 0;
    h->p = p;
    atomic_store(&h->gain_bits, float_bits(p.gain));
    atomic_store(&h->low_freq_scale_bits, float_bits(p.low_freq_scale));
    h->ramp_samples = (int)lroundf(p.ramp_ms * p.sample_rate / 1000);
    h->block_samples = (int)lroundf(p.sample_rate / 1000);  // targets are read once per millisecond
    if (h->block_samples < 1) h->block_samples = 1;
}

void hd_haptics_init(HdHaptics *h, const HdHapticsParams *params) {
    memset(h, 0, sizeof *h);
    atomic_flag_clear(&h->writer);
    for (int s = 0; s < 2; s++) {
        atomic_init(&h->target[s].seq, 0);
        for (int k = 0; k < 4; k++) atomic_init(&h->target[s].bits[k], float_bits(rest[k]));
        atomic_init(&h->target[s].t, 0.0);
        HdHapticsVoice *v = &h->voice[s];
        for (int k = 0; k < 4; k++) {
            v->target[k] = rest[k];
            v->cur[k] = k & 1 ? log2f(rest[k]) : 0;
        }
    }
    atomic_init(&h->gain_bits, 0);
    atomic_init(&h->low_freq_scale_bits, 0);
    hd_haptics_configure(h, params);
}

void hd_haptics_set_gain(HdHaptics *h, float gain) {
    atomic_store_explicit(&h->gain_bits, float_bits(positive(gain, h->p.gain)), memory_order_relaxed);
}

void hd_haptics_set_low_freq_scale(HdHaptics *h, float scale) {
    atomic_store_explicit(&h->low_freq_scale_bits, float_bits(freq_scale(scale)), memory_order_relaxed);
}

void hd_haptics_set_mix(HdHaptics *h, HdHapticsMix mix) { h->mix = mix; }

static void publish(HdHapticsTarget *t, const float v[4], const double *when) {
    unsigned seq = atomic_load_explicit(&t->seq, memory_order_relaxed);
    atomic_store_explicit(&t->seq, seq + 1, memory_order_relaxed);
    atomic_thread_fence(memory_order_release);
    for (int k = 0; k < 4; k++) atomic_store_explicit(&t->bits[k], float_bits(v[k]), memory_order_relaxed);
    if (when) atomic_store_explicit(&t->t, *when, memory_order_relaxed);
    atomic_store_explicit(&t->seq, seq + 2, memory_order_release);
}

static void lock_writers(HdHaptics *h) {
    while (atomic_flag_test_and_set_explicit(&h->writer, memory_order_acquire)) {}
}

static void unlock_writers(HdHaptics *h) { atomic_flag_clear_explicit(&h->writer, memory_order_release); }

void hd_haptics_set(HdHaptics *h, int side, const VibrationValue *value, double t) {
    if ((side != HD_HAPTICS_LEFT && side != HD_HAPTICS_RIGHT) || !value) return;
    float v[4] = {amplitude(value->low_amplitude), frequency(value->low_frequency, 0),
                  amplitude(value->high_amplitude), frequency(value->high_frequency, 1)};
    lock_writers(h);
    publish(&h->target[side], v, &t);
    unlock_writers(h);
}

static void expire_locked(HdHaptics *h, double now, double lease) {
    for (int s = 0; s < 2; s++) {
        HdHapticsTarget *t = &h->target[s];
        float amp_low = bits_float(atomic_load_explicit(&t->bits[0], memory_order_relaxed));
        float amp_high = bits_float(atomic_load_explicit(&t->bits[2], memory_order_relaxed));
        if ((amp_low > 0 || amp_high > 0) && now - atomic_load_explicit(&t->t, memory_order_relaxed) > lease) {
            float v[4] = {0, bits_float(atomic_load_explicit(&t->bits[1], memory_order_relaxed)), 0,
                          bits_float(atomic_load_explicit(&t->bits[3], memory_order_relaxed))};
            publish(t, v, NULL);  // (keeps the frequencies: no glide while fading out)
        }
    }
}

void hd_haptics_expire(HdHaptics *h, double now, double lease) {
    lock_writers(h);
    expire_locked(h, now, lease);
    unlock_writers(h);
}

bool hd_haptics_try_expire(HdHaptics *h, double now, double lease) {
    if (atomic_flag_test_and_set_explicit(&h->writer, memory_order_acquire)) return false;
    expire_locked(h, now, lease);
    unlock_writers(h);
    return true;
}

// Reader side of the sequence lock: false while a writer is in the middle, and the voice keeps its previous target.
static int read_target(HdHapticsTarget *t, float v[4]) {
    unsigned seq = atomic_load_explicit(&t->seq, memory_order_acquire);
    if (seq & 1) return 0;
    for (int k = 0; k < 4; k++) v[k] = bits_float(atomic_load_explicit(&t->bits[k], memory_order_relaxed));
    atomic_thread_fence(memory_order_acquire);
    return atomic_load_explicit(&t->seq, memory_order_relaxed) == seq;
}

static float curve(const HdHapticsParams *p, float hz) {
    int n = p->curve_points;
    if (n <= 0) return 1;
    if (hz <= p->curve_hz[0]) return p->curve_gain[0];
    if (hz >= p->curve_hz[n - 1]) return p->curve_gain[n - 1];
    int i = 1;
    while (p->curve_hz[i] < hz) i++;
    float a = log2f(p->curve_hz[i - 1]), b = log2f(p->curve_hz[i]), x = (log2f(hz) - a) / (b - a);
    return p->curve_gain[i - 1] + (p->curve_gain[i] - p->curve_gain[i - 1]) * x;
}

// Linear up to half the limit, then a tanh knee towards the limit: continuous slope, never past it.
static float soft_limit(float x, float limit) {
    float knee = limit * .5f, ax = fabsf(x);
    if (ax <= knee) return x;
    float y = knee + (limit - knee) * tanhf((ax - knee) / (limit - knee));
    return x < 0 ? -y : y;
}

static void retarget(HdHaptics *h, HdHapticsVoice *v, const float t[4]) {
    memcpy(v->target, t, sizeof v->target);
    int n = h->ramp_samples;
    for (int k = 0; k < 4; k++) {
        float goal = k & 1 ? log2f(t[k]) : t[k];
        if (n <= 0) v->cur[k] = goal;
        v->step[k] = n > 0 ? (goal - v->cur[k]) / (float)n : 0;
    }
    v->left_steps = n > 0 ? n : 0;
}

static void render_side(HdHaptics *h, HdHapticsVoice *v, float gain, const float *add, float *out, int frames,
                        int channels, int ch) {
    const HdHapticsParams *p = &h->p;
    double inc[2] = {exp2((double)v->cur[1]) / p->sample_rate, exp2((double)v->cur[3]) / p->sample_rate};
    float shape[2] = {p->low_gain * curve(p, exp2f(v->cur[1])), p->high_gain * curve(p, exp2f(v->cur[3]))};
    for (int i = 0; i < frames; i++) {
        if (v->left_steps > 0) {
            for (int k = 0; k < 4; k++) v->cur[k] += v->step[k];
            if (--v->left_steps == 0)  // land exactly on the target: amplitude 0 means 0
                for (int k = 0; k < 4; k++) v->cur[k] = k & 1 ? log2f(v->target[k]) : v->target[k];
            for (int b = 0; b < 2; b++) {
                float hz = exp2f(v->cur[1 + 2 * b]);
                inc[b] = (double)hz / p->sample_rate;
                shape[b] = (b ? p->high_gain : p->low_gain) * curve(p, hz);
            }
        }
        float s = 0;
        if (v->cur[0] > 0 || v->cur[2] > 0) {
            s = v->cur[0] * shape[0] * (float)sin(tau * v->phase[0]) +
                v->cur[2] * shape[1] * (float)sin(tau * v->phase[1]);
            s *= gain;
        }
        if (add) s += add[i];
        s = soft_limit(s, p->limit);
        for (int b = 0; b < 2; b++) {  // the phase runs on in silence too: a band that comes back does not restart
            v->phase[b] += inc[b];
            v->phase[b] -= floor(v->phase[b]);
        }
        if (ch >= 0) out[(long)i * channels + ch] = s;
    }
}

void hd_haptics_render(HdHaptics *h, float *out, int frames, int channels, HdHapticsMap map) {
    if (!out || frames <= 0 || channels <= 0) return;
    memset(out, 0, (size_t)frames * (size_t)channels * sizeof *out);
    float gain = bits_float(atomic_load_explicit(&h->gain_bits, memory_order_relaxed));
    float low_scale = bits_float(atomic_load_explicit(&h->low_freq_scale_bits, memory_order_relaxed));
    int ch[2] = {map.left >= 0 && map.left < channels ? map.left : -1,
                 map.right >= 0 && map.right < channels ? map.right : -1};
    if (ch[0] >= 0 && ch[0] == ch[1]) ch[1] = -1;  // (one channel for both: the left side only, never a sum)
    for (int done = 0; done < frames;) {
        int n = frames - done < h->block_samples ? frames - done : h->block_samples;
        float add[2][HD_HAPTICS_BLOCK_MAX];
        if (h->mix) {
            memset(add, 0, sizeof add);
            h->mix(add[0], add[1], n, h->p.sample_rate);
            for (int s = 0; s < 2; s++)
                for (int i = 0; i < n; i++) add[s][i] *= h->p.side_gain[s];
        }
        for (int s = 0; s < 2; s++) {
            HdHapticsVoice *v = &h->voice[s];
            float t[4];
            if (read_target(&h->target[s], t)) {
                t[1] = frequency(t[1] * low_scale, 0);
                if (memcmp(t, v->target, sizeof t)) retarget(h, v, t);
            }
            render_side(h, v, gain * h->p.side_gain[s], h->mix ? add[s] : NULL, out + (long)done * channels, n, channels, ch[s]);
        }
        done += n;
    }
}
