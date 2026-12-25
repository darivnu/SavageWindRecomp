// The haptic effects of free fall and teleporting (runtime/dualsense/effects_fall.c), with no game. make test-effects-fall
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../runtime/hle.h"
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (the test's own memory stands for the game's)
#define GUEST_HI UINT64_MAX
#include "../runtime/dualsense/effects_fall.c"

static uint64_t now_ns = 5000000000ull;
uint64_t plat_now_ns(void) { return now_ns; }
static int holds;
static DsEffect effect;
static float level, pitch_now;
void ds_effect_hold(DsEffect e, float intensity, float side, float pitch) {
    assert(intensity > 0 && intensity <= 1 && side == 0 && pitch >= .5f && pitch <= 2);
    holds++, effect = e, level = intensity, pitch_now = pitch;
}

static uint64_t link[0x408 / 8 + 1], action[2];
static void fall(float vy) {
    memcpy((uint8_t *)link + 0x404, &vy, 4);
    rt_fall_tick((uint64_t)(uintptr_t)action);
}

int main(void) {
    action[1] = (uint64_t)(uintptr_t)link;
    fall(0), fall(.8f), fall(-.2f), fall(NAN), fall(-INFINITY), rt_fall_tick(0);
    assert(holds == 0);  // (still, going up, a hop, bad values)
    float last = 0, last_pitch = 0;
    for (int i = 0; i < 8; i++) {
        fall(-.41f - .1f * (float)i);
        assert(holds == i + 1 && effect == DS_EFFECT_FALL_WIND && level > last && pitch_now > last_pitch);
        last = level, last_pitch = pitch_now;
    }
    fall(-5); assert(level == 1);
    action[1] = 0; holds = 0; fall(-1); assert(holds == 0);

    rt_warp_tick(0); float start = level;
    assert(effect == DS_EFFECT_WARP);
    for (int i = 0; i < 100; i++) { last = level, now_ns += 16666667, rt_warp_tick(0); assert(level > last); }
    for (int i = 0; i < 100; i++) now_ns += 16666667, rt_warp_tick(0);
    assert(level == 1);
    now_ns += 1000000000ull, rt_warp_tick(0); assert(level == start);  // (the next one starts again)
    puts("effects_fall: wind, still and bad values, and teleport checks passed");
    return 0;
}
