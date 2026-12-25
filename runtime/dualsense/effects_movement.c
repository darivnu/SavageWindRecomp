// The haptic effects of Link's movement (effects_movement.h). What each one feels like: ds_effects_table.h.
#include "effects_movement.h"

#include <math.h>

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
