// HD rumble -> DualSense haptic audio. The game sends one VibrationValue per Joy-Con (two bands, each an amplitude and
// a frequency); this turns them into interleaved audio for the DualSense's voice-coil actuators, which a USB DualSense
// exposes as audio channels 3 and 4 (0-based 2 and 3; channels 1 and 2 are the speaker). No SDL, no I/O: the caller
// owns the audio device (docs/dualsense/motor.md).
//
// Threads: hd_haptics_set / hd_haptics_expire / hd_haptics_set_gain / hd_haptics_set_low_freq_scale may be called from
// any thread (the game's HID thread, the event loop) while one other thread calls hd_haptics_render. render never blocks or waits on a writer: a
// target being written while render reads it is picked up on its next 1 ms step. hd_haptics_init / hd_haptics_configure
// only while nothing else uses the state.
#pragma once
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#include "../vibration.h"

enum { HD_HAPTICS_LEFT = 0, HD_HAPTICS_RIGHT = 1, HD_HAPTICS_CURVE_MAX = 16 };

// Joy-Con HD rumble's band limits; values outside them are clamped, non-finite ones fall back to the rest frequency.
#define HD_HAPTICS_LOW_MIN_HZ 40.875f
#define HD_HAPTICS_LOW_MAX_HZ 626.25f
#define HD_HAPTICS_HIGH_MIN_HZ 81.75f
#define HD_HAPTICS_HIGH_MAX_HZ 1252.5f
#define HD_HAPTICS_LOW_REST_HZ 160.0f
#define HD_HAPTICS_HIGH_REST_HZ 320.0f
#define HD_HAPTICS_FREQ_SCALE_MIN 0.25f
#define HD_HAPTICS_FREQ_SCALE_MAX 2.0f

typedef struct {
    float sample_rate;  // Hz (48000)
    float ramp_ms;      // time a new target takes to reach the output, amplitude and frequency alike (4 ms)
    float gain;         // global gain before the limiter (0.5: both bands at full amplitude peak at 1.0)
    float low_gain, high_gain;  // per band (1, 1)
    // Low band's output frequency over the game's (1; .75 plays 160 Hz at 120, where the actuators answer more). The
    // result stays inside the band's limits, and the curve below sees it.
    float low_freq_scale;
    float side_gain[2];         // per actuator, left / right (1, 1): evens out actuators that feel unequal
    // Frequency response correction (DualSense actuator vs. Joy-Con LRA): gain at each point, interpolated linearly on
    // a log2 frequency axis, held flat past the ends. curve_points 0 = flat (the default). Points in ascending Hz.
    int curve_points;
    float curve_hz[HD_HAPTICS_CURVE_MAX], curve_gain[HD_HAPTICS_CURVE_MAX];
    float limit;  // soft limiter: |output| <= limit, linear up to half of it (1.0)
} HdHapticsParams;

// Output channel of each actuator, 0-based; -1 (or a channel the buffer does not have) leaves that side out.
typedef struct { int left, right; } HdHapticsMap;
#define HD_HAPTICS_MAP_DUALSENSE ((HdHapticsMap){2, 3})

typedef struct {  // a side's target, published by a writer with a sequence lock
    atomic_uint seq;
    atomic_uint bits[4];  // VibrationValue's four floats, as bits (low amp, low Hz, high amp, high Hz)
    _Atomic double t;     // the caller's time of the last hd_haptics_set
} HdHapticsTarget;

typedef struct {  // the render thread's own state for one side
    float target[4];          // last consistent target read
    float cur[4], step[4];    // amplitudes linear, frequencies as log2 Hz
    int left_steps;           // samples until cur == target
    double phase[2];          // cycles in [0, 1), low and high band
} HdHapticsVoice;

// Adds frames samples to each side, on the render thread (hd_haptics_set_mix).
typedef void (*HdHapticsMix)(float *left, float *right, int frames, float sample_rate);

typedef struct {
    HdHapticsParams p;
    HdHapticsMix mix;
    HdHapticsTarget target[2];
    HdHapticsVoice voice[2];
    atomic_uint gain_bits;  // p.gain, changeable while rendering (hd_haptics_set_gain)
    atomic_uint low_freq_scale_bits;  // p.low_freq_scale, the same (hd_haptics_set_low_freq_scale)
    atomic_flag writer;     // serializes writers among themselves; render never takes it
    int ramp_samples, block_samples;
} HdHaptics;

void hd_haptics_default_params(HdHapticsParams *p);
// params NULL = defaults. Both sides start at rest (amplitude 0, 160 / 320 Hz) with phase 0.
void hd_haptics_init(HdHaptics *h, const HdHapticsParams *params);
// Replaces the parameters, keeping the current targets and voices; sanitizes them (rate, ramp, gains, curve).
void hd_haptics_configure(HdHaptics *h, const HdHapticsParams *params);
void hd_haptics_set_gain(HdHaptics *h, float gain);
// What is playing glides to the new frequency over ramp_ms. Sanitized as the parameter is.
void hd_haptics_set_low_freq_scale(HdHaptics *h, float scale);
// Something else to play with the game's values (NULL: nothing), added before the limiter and with the side gains, but
// not the global or the band ones. Only while nothing else uses the state.
void hd_haptics_set_mix(HdHaptics *h, HdHapticsMix mix);

// New target for a side (HD_HAPTICS_LEFT / RIGHT; others are ignored). t: the caller's clock, in seconds, only used by
// hd_haptics_expire. Amplitudes are clamped to [0, 1] (NaN -> 0), frequencies to their band.
void hd_haptics_set(HdHaptics *h, int side, const VibrationValue *value, double t);
// Silences each side whose last hd_haptics_set is older than now - lease (same clock): a stalled game or event loop
// must not leave the actuators buzzing, as SDL_RumbleGamepad's 100 ms duration does for motors.
void hd_haptics_expire(HdHaptics *h, double now, double lease);
// The same, but gives up at once (false) while a writer holds the state: for the audio thread, which never waits.
bool hd_haptics_try_expire(HdHaptics *h, double now, double lease);

// Fills frames * channels interleaved floats: the two actuators on map's channels, every other channel 0. Ramps each
// change over ramp_ms with continuous phase; at amplitude 0 (after the ramp) the output is exactly 0.
void hd_haptics_render(HdHaptics *h, float *out, int frames, int channels, HdHapticsMap map);
