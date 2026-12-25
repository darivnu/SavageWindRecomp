// The haptic effects of a Guardian's beam (runtime/dualsense/effects_guardian.c). make test-effects-guardian
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../runtime/hle.h"
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (the test's own memory stands for the game's)
#define GUEST_HI UINT64_MAX
uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}
#include "../runtime/dualsense/effects_guardian.c"

static double clock_s = 100;
uint64_t plat_now_ns(void) { return (uint64_t)(clock_s * 1e9); }
static bool link_known = true;
bool hit_link_position(float p[3]) { p[0] = 100, p[1] = 20, p[2] = -30; return link_known; }
bool hit_actor_position(uint64_t actor, float p[3]) { p[0] = p[1] = p[2] = 0; return actor == 0x2000; }
float hit_side_of(const float p[3]) { (void)p; return -.5f; }

static int pulses, shots;
static float last, side;
void ds_effect_play(DsEffect e, float intensity, float s) {
    assert(intensity > 0 && intensity <= 1);
    if (e == DS_EFFECT_BEAM_AIM) pulses++; else { assert(e == DS_EFFECT_BEAM_FIRE); shots++; }
    last = intensity, side = s;
}

static _Alignas(8) unsigned char sight[2][0x100];
static float target[3] = {100, 21, -30};
static uint64_t at(const void *p) { return (uint64_t)(uintptr_t)p; }
static int aim(int who, float spread, double seconds) {  // pulses in that long, at 60 fps
    memcpy(sight[who] + SIGHT_SPREAD, &spread, sizeof spread);
    pulses = 0;
    for (int i = 0; i < seconds * 60; i++, clock_s += 1.0 / 60) rt_beam_sight(at(sight[who]), at(target));
    return pulses;
}

int main(void) {
    const uint64_t actor = 0x2000;
    memcpy(sight[0], &actor, 8), memcpy(sight[1], &actor, 8);

    // Slow and soft at first, quicker and harder as it closes, then one shot. On the Guardian's side.
    aim(0, 2, .1); assert(pulses == 1 && last < .45f && side == -.5f);
    int slow = aim(0, 2, 1.4); assert(slow >= 3 && last < .6f);
    int half = aim(0, 0, 1.5); assert(half > slow && last > .8f && last < 1);  // (locked, but the shot is not near yet)
    int full = aim(0, 0, 1.5), end = aim(0, 0, .5); assert(full > half && end >= 3 && last == 1);
    rt_beam_fire(at(sight[0])); assert(shots == 1 && last == 1 && side == -.5f);
    rt_beam_fire(at(sight[0])); assert(shots == 1);  // (nobody aims any more)

    // It begins again after a pause, and two at a time keep apart.
    aim(0, 2, .2); clock_s += 1; aim(0, 1, .1); assert(last < .5f);
    aim(1, 2, .1); assert(last < .5f);
    aim(0, 0, .5); assert(last > .6f);

    // Aimed at something else, no Link, bad values: nothing.
    target[0] = 140; assert(aim(0, 1, 1) == 0); rt_beam_fire(at(sight[0])); assert(shots == 1);
    target[0] = 100; link_known = false; assert(aim(0, 1, 1) == 0); link_known = true;
    assert(aim(0, NAN, 1) == 0);
    rt_beam_sight(0, at(target)); rt_beam_fire(0);
    pulses = 0; clock_s += 1; aim(0, 1, 0); rt_beam_sight(at(sight[0]), 0); assert(pulses == 0);
    puts("effects_guardian: pulses, lock, shot, two at a time and bad values checks passed");
    return 0;
}
