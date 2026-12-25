// The haptic effects of Link's movement (effects_movement.h). What each one feels like: ds_effects_table.h.
#include "effects_movement.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>

#include "../hle.h"
#include "ds_effects.h"

#define FOOT_SIDE .8f  // a foot is felt on its side, and a little on the other

static float side_of(unsigned limb) {
    switch (limb) {
    case CONTACT_FOOT_L: case CONTACT_HAND_L: return -FOOT_SIDE;
    case CONTACT_FOOT_R: case CONTACT_HAND_R: return FOOT_SIDE;
    }
    return 0;
}

static DsEffect step_effect(unsigned material) {
    switch (material) {
    case MATERIAL_STONE: case MATERIAL_ICE: case MATERIAL_GLASS: case MATERIAL_BONE: return DS_EFFECT_STEP_STONE;
    case MATERIAL_WOOD: return DS_EFFECT_STEP_WOOD;
    case MATERIAL_METAL: case MATERIAL_WIRE_NET: return DS_EFFECT_STEP_METAL;
    case MATERIAL_GRASS: return DS_EFFECT_STEP_GRASS;
    case MATERIAL_SAND: case MATERIAL_HEAVY_SAND: case MATERIAL_SNOW: case MATERIAL_HEAVY_SNOW: return DS_EFFECT_STEP_SAND;
    case MATERIAL_WATER: case MATERIAL_BOG: return DS_EFFECT_STEP_WATER;
    }
    return DS_EFFECT_STEP_SOIL;
}

static float clamp01(float v) { return v > 0 ? fminf(v, 1) : 0; }  // (NaN: 0)

// Walking (.05) .36, running (.19) .81, all of it from .25 on.
static float step_intensity(float speed) { return clamp01(.2f + 3.2f * speed); }

// The game's own steps for a landing's sound are at 10 and 100: a hop .3, .55 at 10, all of it from 100 on.
static float land_intensity(float power) {
    if (!(power > 0)) return .3f;
    return power < 10 ? .3f + .025f * power : clamp01(.55f + .45f * log10f(power / 10));
}

void effects_movement_contact(const HapticContact *k) {
    switch (k->type) {
    case CONTACT_PLAYER_STEP:
        ds_effect_play(step_effect(k->material_b), step_intensity(k->speed), side_of(k->limb));
        break;
    case CONTACT_PLAYER_LAND:  // (one contact per foot, close together: the table's gap keeps the first)
        ds_effect_play(DS_EFFECT_LAND, land_intensity(k->land_power), 0);
        ds_effect_play(step_effect(k->material_b), 1, 0);
        break;
    case CONTACT_PLAYER_CLIMB:
        ds_effect_play(DS_EFFECT_CLIMB, k->climb == 1 ? .6f : k->climb == 3 ? 1 : .8f, side_of(k->limb));
        break;
    case CONTACT_PLAYER_LADDER_STEP:
        ds_effect_play(step_effect(k->material_b), .7f, side_of(k->limb));
        break;
    }
}

// ---- The ridden horse. Its update tells which horse it is; the hooves come as contacts, as every other horse's do.
#define RIDE_NS 500000000ull  // no update for this long: Link got off
static _Atomic uint64_t ridden, ridden_ns;

static bool guest(uint64_t a, uint64_t size) { return a >= GUEST_LO && a < GUEST_HI && size <= GUEST_HI - a; }

void effects_movement_ride(uint64_t action) {
    if (!guest(action, 16)) return;
    atomic_store(&ridden, LD64(action + 8));
    atomic_store(&ridden_ns, plat_now_ns());
}

static DsEffect hoof_effect(unsigned material) {
    switch (step_effect(material)) {
    case DS_EFFECT_STEP_STONE: case DS_EFFECT_STEP_METAL: return DS_EFFECT_HOOF_HARD;
    case DS_EFFECT_STEP_WOOD: return DS_EFFECT_HOOF_WOOD;
    case DS_EFFECT_STEP_WATER: return DS_EFFECT_STEP_WATER;
    default: return DS_EFFECT_HOOF_SOFT;
    }
}

void effects_movement_other(const HapticContact *k) {
    if (k->type != CONTACT_HORSE_STEP && k->type != CONTACT_HORSE_WILD_STEP) return;
    if (!k->actor_at || k->actor_at != atomic_load(&ridden) || plat_now_ns() - atomic_load(&ridden_ns) > RIDE_NS) return;
    ds_effect_play(hoof_effect(k->material_b), clamp01(.35f + 1.6f * k->speed), k->limb & 1 ? FOOT_SIDE / 2 : -FOOT_SIDE / 2);
}

// ---- The paraglider.
#define GLIDE_NS 250000000ull  // no update for this long: it was put away, and the next one opens it
enum { ACTOR_VELOCITY = 0x400 };  // three floats, metres per frame at 30 fps

void rt_glide_tick(uint64_t action) {
    static _Atomic uint64_t last_ns;
    if (!guest(action, 16)) return;
    uint64_t link = LD64(action + 8), now = plat_now_ns(), before = atomic_exchange(&last_ns, now);
    if (!guest(link, ACTOR_VELOCITY + 12)) return;
    float v[3];
    memcpy(v, (const void *)(uintptr_t)(link + ACTOR_VELOCITY), sizeof v);
    float speed = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!isfinite(speed)) return;
    if (now - before > GLIDE_NS) ds_effect_play(DS_EFFECT_GLIDE_OPEN, 1, 0);
    float wind = clamp01(speed / .5f);
    ds_effect_hold(DS_EFFECT_GLIDE_WIND, .35f + .65f * wind, 0, .8f + .7f * wind);
}
