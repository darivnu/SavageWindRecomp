// Haptic effects of our own (ds_effects.h): a lock-free queue from the game's threads to the audio thread, which owns
// the playing voices and adds them to each side before the limiter (hd_haptics_render).
#include "ds_effects.h"

#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../hle.h"

extern bool framepace_paused(void);  // runtime/hle/framepace.c: reads the game's memory, so on its threads only

enum { HIT, STEP, SOFT };
typedef struct {
    const char *name;
    int kind;
    float hz0, hz1, noise, amp, attack, body, decay, gap;  // (ds_effects_table.h; times in ms)
} Effect;
#ifndef DS_EFFECTS_TUNE  // (tools/dualsense/feel_steps.c changes its lines as it runs)
const
#endif
static Effect table[DS_EFFECT_COUNT] = {
#define X(name, ...) {#name, __VA_ARGS__},
#include "ds_effects_table.h"
#undef X
};

// Bounded queue, many writers and one reader (D. Vyukov's): each slot's seq says whose turn it is. Full: dropped.
enum { QUEUE = 64, VOICES = 12 };
typedef struct {
    int effect;
    float level[2], pitch;
    bool hold;
} Event;
static struct {
    _Atomic uint32_t turn;  // (the slot's index is taken off, so that all zero is an empty queue)
    Event e;
} queue[QUEUE];
static _Atomic uint32_t queue_tail;
static uint32_t queue_head;  // reader only

static atomic_bool live;
static _Atomic float gain = 1, steps_gain = 1;

static bool push(const Event *e) {
    uint32_t pos = atomic_load_explicit(&queue_tail, memory_order_relaxed);
    for (;;) {
        uint32_t i = pos % QUEUE, turn = atomic_load_explicit(&queue[i].turn, memory_order_acquire) + i;
        if (turn == pos) {
            if (atomic_compare_exchange_weak_explicit(&queue_tail, &pos, pos + 1, memory_order_relaxed, memory_order_relaxed)) {
                queue[i].e = *e;
                atomic_store_explicit(&queue[i].turn, pos + 1 - i, memory_order_release);
                return true;
            }
        } else if ((int32_t)(turn - pos) < 0) {
            return false;
        } else {
            pos = atomic_load_explicit(&queue_tail, memory_order_relaxed);
        }
    }
}

static bool pop(Event *e) {
    uint32_t i = queue_head % QUEUE;
    if (atomic_load_explicit(&queue[i].turn, memory_order_acquire) + i != queue_head + 1) return false;
    *e = queue[i].e;
    atomic_store_explicit(&queue[i].turn, queue_head + QUEUE - i, memory_order_release);
    queue_head++;
    return true;
}

// One line per call, with the time, which tools/dualsense/effects_report.c reads. The first one ties that clock to the
// wall clock, as a vibration capture (vib_capture.h) does with its own.
static void log_event(const char *name, float intensity, float side, float pitch, bool hold, const char *off) {
    static atomic_bool tied;
    double now = (double)plat_now_ns() / 1e9;
    if (!atomic_exchange(&tied, true)) {
        struct timespec wall;
        clock_gettime(CLOCK_REALTIME, &wall);
        LOG("[haptics] clock %.3f unix_ms %.0f\n", now, (double)wall.tv_sec * 1000 + (double)wall.tv_nsec / 1e6);
    }
    LOG("[haptics] %.3f %s %s intensity %.2f side %.2f pitch %.2f%s%s\n", now, hold ? "hold" : "play", name, intensity,
        side, pitch, off ? ": " : "", off ? off : "");
}

static void send(DsEffect effect, float intensity, float side, float pitch, bool hold) {
    if ((int)effect < 0 || effect >= DS_EFFECT_COUNT || !isfinite(intensity) || !isfinite(side) || !isfinite(pitch)) return;
    if (intensity <= 0) return;
    const char *off = !atomic_load_explicit(&live, memory_order_relaxed) ? "off" : framepace_paused() ? "paused" : NULL;
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) log_event(table[effect].name, intensity, side, pitch, hold, off);
    if (off) return;
    intensity = fminf(intensity, 1);
    side = fminf(fmaxf(side, -1), 1);
    Event e = {(int)effect, {intensity * fminf(1, 1 - side), intensity * fminf(1, 1 + side)},
               fminf(fmaxf(pitch, .5f), 2), hold};
    push(&e);
}

void ds_effect_play(DsEffect effect, float intensity, float side) { send(effect, intensity, side, 1, false); }
void ds_effect_hold(DsEffect effect, float intensity, float side, float pitch) { send(effect, intensity, side, pitch, true); }

void ds_effects_set_live(bool on) { atomic_store(&live, on); }
void ds_effects_set_gain(float g, float steps) {
    atomic_store(&gain, isfinite(g) && g > 0 ? g : 0);
    atomic_store(&steps_gain, isfinite(steps) && steps > 0 ? steps : 0);
}

// ---- The audio thread's.
typedef struct {
    bool on, hold;
    int effect;
    double age, since, release;  // ms: since the start, since the last ds_effect_hold, since it began to end (-1: no)
    double end_ms;               // how long the end takes: the table's decay, or a few ms when turned off
    double phase;                // cycles
    float level[2], target[2], pitch, pitch_to;
    float rough, rough_to;       // noise: a line between random points, two per cycle
    double rough_phase;
} Voice;
static Voice voices[VOICES];
static double last_start[DS_EFFECT_COUNT];  // ms on `clock_ms`
static double clock_ms;
static uint32_t seed = 0x2545f491;

static float random_unit(void) {  // -1..1 (xorshift)
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return (float)(int32_t)seed / 2147483648.0f;
}

void ds_effects_reset(void) {
    Event e;
    while (pop(&e)) {}
    memset(voices, 0, sizeof voices);
    for (int i = 0; i < DS_EFFECT_COUNT; i++) last_start[i] = -1e9;
    clock_ms = 0;
}

static void start(const Event *e) {
    const Effect *f = &table[e->effect];
    if (e->hold)
        for (int i = 0; i < VOICES; i++) {
            Voice *v = &voices[i];
            if (!v->on || !v->hold || v->effect != e->effect || v->release >= 0) continue;
            memcpy(v->target, e->level, sizeof v->target);
            v->pitch_to = e->pitch;
            v->since = 0;
            return;
        }
    else if (clock_ms - last_start[e->effect] < f->gap) return;
    Voice *pick = &voices[0];
    for (int i = 0; i < VOICES; i++) {  // a free one, else the oldest one-shot
        if (!voices[i].on) { pick = &voices[i]; break; }
        if (pick->hold || (!voices[i].hold && voices[i].age > pick->age)) pick = &voices[i];
    }
    if (pick->on && pick->hold) return;
    *pick = (Voice){.on = true, .hold = e->hold, .effect = e->effect, .release = -1, .end_ms = f->decay,
                    .pitch = e->pitch, .pitch_to = e->pitch, .rough_to = random_unit()};
    memcpy(pick->level, e->level, sizeof pick->level);
    memcpy(pick->target, e->level, sizeof pick->target);
    if (!e->hold) last_start[e->effect] = clock_ms;
}

static double swell(double x) { return .5 - .5 * cos(3.141592653589793 * x); }  // 0..1, flat at both ends

static void mix_voice(Voice *v, float *left, float *right, int frames, double ms, float g) {
    const Effect *f = &table[v->effect];
    double sweep = v->hold ? fmax(f->body, 1) : f->attack + f->body + f->decay;
    double octaves = log2(f->hz1 / f->hz0);
    float follow = (float)(1 - exp(-ms / 8));  // (a held effect's changes, over some 8 ms)
    for (int i = 0; i < frames; i++) {
        if (v->release < 0 && (v->hold ? v->since > DS_EFFECT_HOLD_S * 1000 : v->age >= f->attack + f->body)) v->release = 0;
        double env = fmin(v->age / f->attack, 1);
        if (f->kind == SOFT) env = swell(env);
        if (v->release >= 0) {
            double x = v->release / v->end_ms;
            if (x >= 1) { v->on = false; return; }
            env *= f->kind == SOFT ? swell(1 - x) : (1 - x) * (1 - x);
            v->release += ms;
        }
        for (int s = 0; s < 2; s++) v->level[s] += (v->target[s] - v->level[s]) * follow;
        v->pitch += (v->pitch_to - v->pitch) * follow;
        double cycles = f->hz0 * exp2(octaves * fmin(v->age / sweep, 1)) * v->pitch * ms / 1000;
        float s = (float)sin(6.283185307179586 * v->phase);
        if (f->noise > 0) {
            float n = v->rough + (v->rough_to - v->rough) * (float)v->rough_phase;
            s += (n - s) * f->noise;
            v->rough_phase += 2 * cycles;
            if (v->rough_phase >= 1) {
                v->rough_phase -= 1;
                v->rough = v->rough_to;
                v->rough_to = random_unit();
            }
        }
        s *= f->amp * g * (float)env;
        left[i] += s * v->level[0];
        right[i] += s * v->level[1];
        v->phase += cycles;
        v->phase -= floor(v->phase);
        v->age += ms;
        v->since += ms;
    }
}

void ds_effects_mix(float *left, float *right, int frames, float sample_rate) {
    bool on = atomic_load_explicit(&live, memory_order_relaxed);
    Event e;
    for (int i = 0; i < QUEUE && pop(&e); i++)
        if (on) start(&e);
    double ms = 1000.0 / sample_rate;
    float g = atomic_load_explicit(&gain, memory_order_relaxed), s = atomic_load_explicit(&steps_gain, memory_order_relaxed);
    for (int i = 0; i < VOICES; i++) {
        Voice *v = &voices[i];
        if (!v->on) continue;
        if (!on && (v->release < 0 || v->end_ms > 5)) {  // (turned off: 5 ms from where it is)
            double x = v->release < 0 ? 0 : v->release / v->end_ms;
            v->end_ms = 5;
            v->release = x * 5;
        }
        mix_voice(v, left, right, frames, ms, table[v->effect].kind == HIT ? g : g * s);
    }
    clock_ms += frames * ms;
}
