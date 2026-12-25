// The haptic effects of the spin attack's charge and of Magnesis (runtime/dualsense/effects_charge.c), with no game.
// make test-effects-charge
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../runtime/hle.h"
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (the test's own memory stands for the game's)
#define GUEST_HI UINT64_MAX
#include "../runtime/dualsense/effects_charge.c"

static uint64_t now_ns;
uint64_t plat_now_ns(void) { return now_ns; }
static int holds;
static DsEffect effect;
static float level_now, pitch_now;
void ds_effect_hold(DsEffect e, float intensity, float side, float pitch) {
    assert(intensity > 0 && intensity <= 1 && side >= -1 && side <= 1 && pitch >= .5f && pitch <= 2);
    holds++, effect = e, level_now = intensity, pitch_now = pitch;
}

static float level_s = 1, start_s = .2f;
static uint64_t action[0x20];
static void charge(float rate, float frames) {
    uint32_t r, f;
    memcpy(&r, &rate, 4), memcpy(&f, &frames, 4);
    rt_spin_charge((uint64_t)(uintptr_t)action, r, f);
}

int main(void) {
    action[0xb0 / 8] = (uint64_t)(uintptr_t)&level_s, action[0xb8 / 8] = (uint64_t)(uintptr_t)&start_s;
    float last_level = 0, last_pitch = 0;
    for (int i = 0; i < 54; i++) {  // (1.8 s to the second level)
        charge(1, (float)i);
        assert(holds == i + 1 && effect == DS_EFFECT_SPIN_CHARGE && level_now > last_level && pitch_now > last_pitch);
        last_level = level_now, last_pitch = pitch_now;
    }
    charge(1, 55);
    float full = level_now;
    assert(full < last_level && pitch_now >= last_pitch);
    charge(1, 1e9f);
    assert(level_now == full && holds == 56);
    charge(2, 10); float fast = pitch_now;  // (a faster weapon charges sooner)
    charge(1, 10); assert(fast > pitch_now);
    holds = 0;
    charge(NAN, 1), charge(1, -1e6f);
    level_s = 0, start_s = 0, charge(1, 0), charge(1, 1);
    action[0xb0 / 8] = 0, charge(1, 1);
    rt_spin_charge(0, 0, 0);
    assert(holds == 0);
    // Two-handed: up with the speed while he spins, and nothing once he lets go.
    static uint64_t link[0x1848 / 8 + 1];
    static float first = 5, last = 15, add = .1f;
    float frames = 0;
    action[1] = (uint64_t)(uintptr_t)link, action[0x48 / 8] = (uint64_t)(uintptr_t)&first;
    action[0x50 / 8] = (uint64_t)(uintptr_t)&last, action[0x58 / 8] = (uint64_t)(uintptr_t)&add;
    rt_spin_heavy((uint64_t)(uintptr_t)action);
    assert(holds == 1 && level_now == .3f);
    for (int i = 1; i < 100; i++) {
        frames = (float)i, last_level = level_now, memcpy((uint8_t *)link + 0x1844, &frames, 4);
        rt_spin_heavy((uint64_t)(uintptr_t)action);
        assert(holds == i + 1 && effect == DS_EFFECT_SPIN_CHARGE && level_now > last_level);
    }
    frames = 1e6f, memcpy((uint8_t *)link + 0x1844, &frames, 4);
    rt_spin_heavy((uint64_t)(uintptr_t)action);
    assert(holds == 101 && level_now == full);
    ((uint8_t *)link)[0x17f0] = 1, rt_spin_heavy((uint64_t)(uintptr_t)action);
    assert(holds == 101);
    ((uint8_t *)link)[0x17f0] = 0;
    last = first, frames = 0, memcpy((uint8_t *)link + 0x1844, &frames, 4);  // (0 / 0)
    rt_spin_heavy((uint64_t)(uintptr_t)action), rt_spin_heavy(0);
    action[1] = 0, rt_spin_heavy((uint64_t)(uintptr_t)action);
    assert(holds == 101);
    holds = 0;
    float lo = 9, hi = 0;
    for (int i = 0; i < 200; i++, now_ns += 16666667) {
        rt_magnesis_hold();
        assert(effect == DS_EFFECT_MAGNESIS);
        lo = fminf(lo, level_now), hi = fmaxf(hi, level_now);
    }
    assert(holds == 200 && lo < .65f && hi > .95f);
    puts("effects_charge: charge, full charge, two-handed spin, bad values and Magnesis checks passed");
    return 0;
}
