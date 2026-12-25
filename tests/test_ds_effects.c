// The haptic effects (runtime/dualsense/ds_effects.c), alone and mixed into the game's vibration. No SDL, no game.
// make test-ds-effects
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <stdio.h>

#define DS_EFFECTS_TEST
#include "../runtime/dualsense/ds_effects.c"
#include "../runtime/dualsense/hd_haptics.h"

uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}
uint64_t plat_now_ns(void) { return 1500000000ull; }
static bool paused;
bool framepace_paused(void) { return paused; }

enum { RATE = 48000 };
static float l[RATE * 2], r[RATE * 2];
static void run(int ms) {  // in 1 ms blocks, as hd_haptics_render does
    int n = ms * RATE / 1000;
    assert(n <= RATE * 2);
    memset(l, 0, sizeof l);
    memset(r, 0, sizeof r);
    for (int i = 0; i < n; i += 48) ds_effects_mix(l + i, r + i, 48, RATE);
}
static float peak(const float *x, int from_ms, int to_ms) {
    float p = 0;
    for (int i = from_ms * 48; i < to_ms * 48; i++) p = fmaxf(p, fabsf(x[i]));
    return p;
}
static int crossings(const float *x, int ms) {  // upward zero crossings: the frequency of a tone
    int n = 0;
    for (int i = 1; i < ms * 48; i++) n += x[i - 1] < 0 && x[i] >= 0;
    return n;
}
static void fresh(void) {
    ds_effects_reset();
    ds_effects_set_gain(1, 1);
    ds_effects_set_live(true);
    paused = false;
}
static int length(int e) { return (int)(table[e].attack + table[e].body + table[e].decay); }
static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void *hammer(void *arg) {
    for (int i = 0; i < 200000; i++) {
        if (i & 1) ds_effect_play(DS_EFFECT_HIT_SWORD, .5f, (float)(intptr_t)arg);
        else ds_effect_hold(DS_EFFECT_HIT_SWORD, .5f, (float)(intptr_t)arg, 1);
    }
    return NULL;
}

int main(void) {
    const DsEffect hit = DS_EFFECT_HIT_SWORD;
    const float amp = table[hit].amp;
    const int len = length(hit), gap = (int)table[hit].gap;

    // The table: every line is playable.
    for (int e = 0; e < DS_EFFECT_COUNT; e++) {
        const Effect *f = &table[e];
        bool ok = (f->kind == HIT || f->kind == STEP || f->kind == SOFT) && f->hz0 >= 20 && f->hz0 <= 1000 && f->hz1 >= 20 && f->hz1 <= 1000 &&
                  f->noise >= 0 && f->noise <= 1 && f->amp > 0 && f->amp <= 1 && f->attack >= 1 && f->body >= 0 &&
                  f->decay >= 5 && f->gap >= 0 && length(e) <= 2000;
        if (!ok) fprintf(stderr, "bad line in ds_effects_table.h: %s\n", f->name);
        assert(ok);
    }

    // Nothing asked: exact silence. A one-shot: both sides, near its amplitude, then exact silence again.
    fresh();
    run(50);
    assert(peak(l, 0, 50) == 0 && peak(r, 0, 50) == 0);
    ds_effect_play(hit, 1, 0);
    run(len + 200);
    float full = peak(l, 0, len);
    assert(full > amp * .6f && full <= amp && full == peak(r, 0, len));
    assert(peak(l, len + 5, len + 200) == 0 && peak(r, len + 5, len + 200) == 0);
    // No clicks: no jump beyond the slope of the wave and its attack.
    fresh(); ds_effect_play(hit, 1, 0); run(len + 50);
    float jump = 0;
    for (int i = 1; i < (len + 50) * 48; i++) jump = fmaxf(jump, fabsf(l[i] - l[i - 1]));
    assert(jump < .06f);

    // Intensity, gain and side.
    fresh(); ds_effect_play(hit, .5f, 0); run(len); assert(near(peak(l, 0, len), full * .5f, .1f));
    fresh(); ds_effect_play(hit, 9, 0); run(len); assert(peak(l, 0, len) <= amp);
    fresh(); ds_effects_set_gain(.25f, 1); ds_effect_play(hit, 1, 0); run(len); assert(near(peak(l, 0, len), full * .25f, .05f));
    fresh(); ds_effects_set_gain(0, 1); ds_effect_play(hit, 1, 0); run(len); assert(peak(l, 0, len) == 0);
    fresh(); ds_effect_play(hit, 1, -1); run(len); assert(peak(l, 0, len) > amp * .6f && peak(r, 0, len) == 0);
    fresh(); ds_effect_play(hit, 1, 1); run(len); assert(peak(l, 0, len) == 0 && peak(r, 0, len) > amp * .6f);
    fresh(); ds_effect_play(hit, 1, .5f); run(len); assert(near(peak(l, 0, len), peak(r, 0, len) * .5f, .001f));
    // haptics_steps turns down the repeating effects only.
    for (int e = 0; e < DS_EFFECT_COUNT; e++) {
        fresh(); ds_effects_set_gain(1, 0); ds_effect_play((DsEffect)e, 1, 0); run(len);
        assert((peak(l, 0, len) == 0) == (table[e].kind != HIT));
    }
    fresh(); ds_effects_set_gain(1, .4f); ds_effect_play(DS_EFFECT_TEST_STEP, 1, 0); run(80);
    assert(near(peak(l, 0, 80), .2f, .01f));
    // Feet, hands and hooves are round: both ends start flat, the loudest point is well inside, and it is over before the
    // next one (a sprint's steps come every 230 ms, and a hand and a foot climbing every 100).
    for (int e = 0; e < DS_EFFECT_COUNT; e++) {
        if (table[e].kind != SOFT) continue;
        int ms = length(e);
        fresh(); ds_effect_play((DsEffect)e, 1, 0); run(250);
        float top = peak(l, 0, 250);
        assert(top > table[e].amp * .5f && top <= table[e].amp);
        assert(peak(l, 0, 3) < top * .2f && peak(l, ms - 8, ms) < top * .1f && peak(l, ms + 5, 250) == 0);
        assert(table[e].attack >= 12 && ms >= 65 && ms <= 180);
    }
    // A pure tone plays at the table's frequency, and at twice it with pitch 2.
    for (int k = 1; k <= 2; k++) {
        fresh();
        int n = 0;
        for (int j = 0; j < 50; j++) { ds_effect_hold(DS_EFFECT_TEST_STEP, 1, 0, (float)k); run(20); n += crossings(l, 20); }
        assert(n >= 100 * k - 52 && n <= 100 * k + 2);  // (one second; a crossing between two runs is not seen)
    }

    // Refused: bad values, off, paused.
    fresh();
    ds_effect_play(hit, NAN, 0); ds_effect_play(hit, 1, NAN); ds_effect_play(hit, -1, 0); ds_effect_play(hit, 0, 0);
    ds_effect_hold(hit, 1, 0, NAN);
    ds_effect_play((DsEffect)-1, 1, 0); ds_effect_play(DS_EFFECT_COUNT, 1, 0);
    paused = true; ds_effect_play(hit, 1, 0); ds_effect_hold(hit, 1, 0, 1); paused = false;
    ds_effects_set_live(false); ds_effect_play(hit, 1, 0); ds_effect_hold(hit, 1, 0, 1); ds_effects_set_live(true);
    run(200);
    assert(peak(l, 0, 200) == 0 && peak(r, 0, 200) == 0);
    // Turned off while one plays: gone in a few ms, and it does not come back.
    ds_effect_play(hit, 1, 0); run(10); assert(peak(l, 0, 10) > 0);
    ds_effects_set_live(false); run(50); assert(peak(l, 0, 4) > 0 && peak(l, 6, 50) == 0);
    ds_effects_set_live(true); run(100); assert(peak(l, 0, 100) == 0);

    // The gap: one swing that hits three enemies is one hit; after the gap it plays again.
    fresh();
    for (int i = 0; i < 3; i++) ds_effect_play(hit, 1, 0);
    run(len); assert(peak(l, 0, len) <= amp);
    fresh();
    ds_effect_play(hit, .2f, 0); run(1);
    ds_effect_play(hit, 1, 0); run(gap - 5); assert(peak(l, 0, gap - 5) <= amp * .2f);  // (the weak one alone)
    run(10); ds_effect_play(hit, 1, 0); run(len); assert(peak(l, 0, len) > amp * .6f);

    // A held effect lasts while it is called, follows its intensity and pitch, and fades out by itself.
    fresh();
    for (int k = 0; k < 40; k++) { ds_effect_hold(hit, 1, 0, 1); run(33); assert(k < 1 || peak(l, 0, 33) > amp * .5f); }
    for (int k = 0; k < 10; k++) { ds_effect_hold(hit, .3f, 0, 1); run(33); }
    assert(peak(l, 0, 33) <= amp * .32f && peak(l, 0, 33) > amp * .1f);
    int tail = (int)(DS_EFFECT_HOLD_S * 1000 + table[hit].decay);
    run(tail + 200);
    assert(peak(l, 0, 60) > amp * .1f && peak(l, tail + 10, tail + 200) == 0);
    int hz[2];
    for (int k = 0; k < 2; k++) {
        fresh();
        hz[k] = 0;
        for (int j = 0; j < 40; j++) { ds_effect_hold(hit, 1, 0, k ? 2 : 1); run(25); if (j >= 20) hz[k] += crossings(l, 25); }
    }
    assert(hz[1] > hz[0] * 3 / 2);  // (counted over half a second, with this effect's noise)

    // Many at once: bounded voices and queue, finite output.
    fresh();
    for (int k = 0; k < 1000; k++) { ds_effect_play(hit, 1, 0); if (k % 10 == 0) run(gap + 1); }
    run(500);
    for (int i = 0; i < 500 * 48; i++) assert(isfinite(l[i]) && fabsf(l[i]) < VOICES);

    // In the engine: with no effect the output is the game's, bit for bit; an effect adds to it, before the limiter.
    enum { N = RATE / 2 };
    static float a[N * 4], b[N * 4];
    HdHaptics h;
    VibrationValue v = {.6f, 160, .2f, 320};
    fresh();
    hd_haptics_init(&h, NULL); hd_haptics_set(&h, 0, &v, 0); hd_haptics_render(&h, a, N, 4, HD_HAPTICS_MAP_DUALSENSE);
    hd_haptics_init(&h, NULL); hd_haptics_set_mix(&h, ds_effects_mix); hd_haptics_set(&h, 0, &v, 0);
    hd_haptics_render(&h, b, N, 4, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = 0; i < N * 4; i++) assert(a[i] == b[i]);
    hd_haptics_init(&h, NULL); hd_haptics_set_mix(&h, ds_effects_mix);
    ds_effect_play(hit, 1, 1);
    hd_haptics_render(&h, b, N, 4, HD_HAPTICS_MAP_DUALSENSE);
    float ch[4] = {0};
    for (int i = 0; i < N * 4; i++) ch[i % 4] = fmaxf(ch[i % 4], fabsf(b[i]));
    assert(ch[0] == 0 && ch[1] == 0 && ch[2] == 0 && ch[3] > amp * .5f);  // (the right actuator only)
    hd_haptics_set_gain(&h, 8);
    v = (VibrationValue){1, 160, 1, 320};
    hd_haptics_set(&h, 1, &v, 0); ds_effect_play(hit, 1, 0);
    hd_haptics_render(&h, b, N, 4, HD_HAPTICS_MAP_DUALSENSE);
    for (int i = 0; i < N * 4; i++) assert(fabsf(b[i]) <= 1);

    // Two game threads against the audio thread.
    fresh();
    pthread_t t[2];
    pthread_create(&t[0], NULL, hammer, (void *)(intptr_t)-1);
    pthread_create(&t[1], NULL, hammer, (void *)(intptr_t)1);
    for (int k = 0; k < 100; k++) {
        run(20);
        for (int i = 0; i < 20 * 48; i++) assert(isfinite(l[i]) && isfinite(r[i]));
    }
    pthread_join(t[0], NULL);
    pthread_join(t[1], NULL);

    puts("ds_effects: table, one-shot, held, pitch, sides, gains, off, pause, gap, mixing, limiter and thread checks passed");
    return 0;
}
