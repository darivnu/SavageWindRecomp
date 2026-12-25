// Link's actions as they start (link_actions.h). SAVAGEWIND_LINK_ACTIONS=1 logs each one.
#include "link_actions.h"

#include <math.h>

#include "../hle.h"
#include "ds_effects.h"
#include "ds_weapon.h"
#include "effects_champions.h"
#include "effects_moves.h"
#include "hit_side.h"

static const struct { uint32_t crc; const char *name; } k_actions[LINK_ACTION_COUNT] = {
#define X(name, crc) {crc, #name},
#include "link_actions_table.h"
#undef X
};

const char *link_action_name(LinkAction a) { return (unsigned)a < LINK_ACTION_COUNT ? k_actions[a].name : "?"; }

static LinkAction find(uint32_t crc) {
    int i = 0;
    while (i < LINK_ACTION_COUNT && k_actions[i].crc != crc) i++;
    return (LinkAction)i;
}

static float guest_float(uint64_t at) {
    union { uint32_t u; float f; } v = {.u = LD32(at)};
    return v.f;
}

// How hard a fall that hurts lands, 0.6..1: the game's own scale for it, 0 at a drop of 20 m and 1 at 50. Link's highest
// point is at +0x20d0 and his height at +0x1774 (1.9.0's PlayerLandDamage).
static float fall_force(uint64_t action) {
    uint64_t link = LD64(action + 8);
    if (link < GUEST_LO || link >= GUEST_HI - 0x20d4) return 1;
    float x = (guest_float(link + 0x20d0) - guest_float(link + 0x1774) - 20) / 30;
    return isfinite(x) ? .6f + .4f * fminf(fmaxf(x, 0), 1) : 1;
}

// The side a blow comes from; `unknown` when the game doesn't tell.
static float blow_side(uint64_t action, float unknown) {
    if (action < GUEST_LO || action >= GUEST_HI - 16) return unknown;
    return hit_attacker_side(LD64(action + 8), unknown);
}

// Which effect follows which action. Runs before the action's own code: read guest memory only, never write or call it.
static void play_effects(LinkAction a, uint64_t action) {
    ds_weapon_action(a);
    effects_moves_action(a);
    effects_champions_action(a);
    switch (a) {
    // Combat taken, on the side it comes from: when that is not known, on both, and on the left arm for the shield.
    case LINK_ACTION_PlayerDamage:
    case LINK_ACTION_PlayerSquatDamage:
    case LINK_ACTION_PlayerSwimDamage: ds_effect_play(DS_EFFECT_DAMAGE_LIGHT, 1, blow_side(action, 0)); break;
    case LINK_ACTION_PlayerMiddleDamage: ds_effect_play(DS_EFFECT_DAMAGE_MEDIUM, 1, blow_side(action, 0)); break;
    case LINK_ACTION_PlayerLargeDamage:
    case LINK_ACTION_PlayerSuperBlow:
    case LINK_ACTION_PlayerLaunch: ds_effect_play(DS_EFFECT_DAMAGE_HEAVY, 1, blow_side(action, 0)); break;
    case LINK_ACTION_PlayerElectric: ds_effect_play(DS_EFFECT_SHOCKED, 1, 0); break;
    case LINK_ACTION_PlayerIce: ds_effect_play(DS_EFFECT_FROZEN, 1, 0); break;
    case LINK_ACTION_PlayerIceBreak: ds_effect_play(DS_EFFECT_ICE_BREAK, 1, 0); break;
    case LINK_ACTION_PlayerGuardSlip: ds_effect_play(DS_EFFECT_GUARD_HIT, 1, blow_side(action, -.7f)); break;  // (a blow on the shield)
    case LINK_ACTION_PlayerGuardBreak: ds_effect_play(DS_EFFECT_GUARD_BREAK, 1, blow_side(action, -.7f)); break;
    case LINK_ACTION_PlayerLandDamage: ds_effect_play(DS_EFFECT_FALL_DAMAGE, fall_force(action), 0); break;
    default: break;
    }
}

void rt_link_action(uint32_t crc, uint64_t action) {
    LinkAction a = find(crc);
    if (a == LINK_ACTION_COUNT) return;  // (game code from another build of the generator)
    if (ENV("SAVAGEWIND_LINK_ACTIONS")) LOG("[link_action] %.3f %s\n", (double)plat_now_ns() / 1e9, link_action_name(a));
    play_effects(a, action);
}
