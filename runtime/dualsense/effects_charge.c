// The haptic effects of Link's charge and of Magnesis (effects_charge.h). What each one feels like: ds_effects_table.h.
#include "effects_charge.h"

#include <math.h>

#include "../hle.h"
#include "ds_effects.h"

#define WEAPON_SIDE .3f    // the weapon is in his right hand, or in both
#define FULL_CHARGE 2      // the charge level where the game stops counting (ChargeLv1..3)
#define LINK_SPIN_END 0x17f0     // in Link while he spins a two-handed weapon: a byte, 1 once he lets go (the last blow),
#define LINK_SPIN_FRAMES 0x1844  // and the frames he has spun
#define MAGNESIS_BEAT_NS 1400000000ull

static float to_float(uint32_t bits) {
    union { uint32_t u; float f; } v = {.u = bits};
    return v.f;
}

// A parameter of the action: the float behind the pointer at `at`. NAN when it is not there.
static float param(uint64_t at) {
    uint64_t p = LD64(at);
    return p >= GUEST_LO && p < GUEST_HI - 4 ? to_float(LD32(p)) : NAN;
}

static void hum(float x, float side) {
    x = fminf(x, 1);
    ds_effect_hold(DS_EFFECT_SPIN_CHARGE, x < 1 ? .3f + .7f * x : .5f, side, .8f + 1.1f * x);
}

// The hum grows louder and higher as the game's own charge level does. Fully charged, he may wait for long: softer.
void rt_spin_charge(uint64_t action, uint32_t rate, uint32_t frames) {
    if (action < GUEST_LO || action >= GUEST_HI - 0xc0) return;
    float level_s = param(action + 0xb0), start_s = param(action + 0xb8);
    float level = (to_float(rate) * to_float(frames) + start_s * 30) / (level_s * 30);  // (as the game does)
    if (!isfinite(level) || level < 0) return;
    hum(level / FULL_CHARGE, WEAPON_SIDE);
}

// The same hum follows the spin's speed: the parameters are its first speed, its last one and what each frame adds.
void rt_spin_heavy(uint64_t action) {
    if (action < GUEST_LO || action >= GUEST_HI - 0x60) return;
    uint64_t link = LD64(action + 8);
    if (link < GUEST_LO || link >= GUEST_HI - 0x1848) return;
    if (LD8(link + LINK_SPIN_END)) return;  // (the game vibrates for the last blow itself)
    float first = param(action + 0x48), last = param(action + 0x50), add = param(action + 0x58);
    float x = add * to_float(LD32(link + LINK_SPIN_FRAMES)) / (last - first);
    if (isfinite(x) && x >= 0) hum(x, 0);
}

// A low magnetic hum with a slow beat, on both sides: soft, as it can last for minutes.
void rt_magnesis_hold(void) {
    double beat = sin(6.283185307179586 * (double)(plat_now_ns() % MAGNESIS_BEAT_NS) / (double)MAGNESIS_BEAT_NS);
    ds_effect_hold(DS_EFFECT_MAGNESIS, .8f + .2f * (float)beat, 0, 1 + .08f * (float)beat);
}
