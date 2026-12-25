// The haptic effects of Link's moves and Stasis (effects_moves.h). What each one feels like: ds_effects_table.h.
#include "effects_moves.h"

#include <math.h>
#include <stdatomic.h>

#include "../hle.h"
#include "ds_effects.h"
#include "effects_triggers.h"
#include "hit_side.h"

// Link was seen on his feet since he last rode: the next ride is a new one. Not a time without riding, which a pause
// menu gives too.
static atomic_bool on_foot;
RT_ON_RESET(effects_moves_reset) { atomic_store(&on_foot, false); }

void effects_moves_action(LinkAction a) {
    switch (a) {
    case LINK_ACTION_PlayerWait: case LINK_ACTION_PlayerMove: atomic_store(&on_foot, true); break;
    case LINK_ACTION_PlayerFrontRoll: ds_effect_play(DS_EFFECT_ROLL, 1, 0); break;
    // (the plain jump, PlayerJump, plays nothing: its landing already does)
    case LINK_ACTION_PlayerBackJump: case LINK_ACTION_PlayerSideStep: ds_effect_play(DS_EFFECT_HOP, 1, 0); break;
    case LINK_ACTION_PlayerSlide: case LINK_ACTION_PlayerWallSlip: ds_effect_play(DS_EFFECT_SLIDE, 1, 0); break;
    // The attack after a perfect dodge: this instead of a swing (ds_weapon.c); each of its blows plays as it lands.
    case LINK_ACTION_PlayerCutAfterJust: ds_effect_play(DS_EFFECT_FLURRY, 1, 0); break;
    case LINK_ACTION_PlayerHorseGetOff: ds_effect_play(DS_EFFECT_MOUNT, .7f, 0); break;
    case LINK_ACTION_PlayerHorseJump: case LINK_ACTION_PlayerRideJump: ds_effect_play(DS_EFFECT_HOP, 1, 0); break;
    default: break;
    }
}

void rt_parry_hit(uint64_t link) {
    enum { FLAGS = 0xc40, DARUK = 1 << 15 };  // (1.9.0) set just before when Daruk's Protection takes the blow
    bool daruk = link >= GUEST_LO && link < GUEST_HI - FLAGS - 4 && LD32(link + FLAGS) & DARUK;
    if (daruk) {
        ds_effect_play(DS_EFFECT_DARUK, 1, 0);
        return;
    }
    ds_effect_play(DS_EFFECT_PARRY, 1, -.4f);  // (the shield is on the left arm)
    effects_triggers_parry();
}

void rt_climb_slip(void) { ds_effect_play(DS_EFFECT_SLIDE, 1, 0); }

void effects_moves_ride(void) {
    if (atomic_load(&on_foot) && atomic_exchange(&on_foot, false)) ds_effect_play(DS_EFFECT_MOUNT, 1, 0);
}

// A tree comes down: Link's axe, but also a far bomb or an enemy. All of it up to 4 m and nothing from 25 m on. Its event
// has no actor (seen in play), only the place.
static void tree(const float t[3]) {
    float l[3];
    bool known = isfinite(t[0]) && isfinite(t[1]) && isfinite(t[2]) && hit_link_position(l);
    float d = known ? sqrtf((t[0] - l[0]) * (t[0] - l[0]) + (t[1] - l[1]) * (t[1] - l[1]) + (t[2] - l[2]) * (t[2] - l[2])) : 0;
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) {
        if (known) LOG("[haptics] a tree comes down %.1f m from Link\n", d);
        else LOG("[haptics] a tree comes down somewhere unknown: no effect\n");
    }
    float force = known ? fminf((25 - d) / 21, 1) : 0;
    if (force > .15f) ds_effect_play(DS_EFFECT_TREE_SPLIT, force, hit_side_of(t));  // (less is hardly felt)
}

void effects_moves_contact(const HapticContact *k) {
    switch (k->type) {
    // The game's name for Stasis is "BitaLock".
    case CONTACT_BITA_LOCK_START: ds_effect_play(DS_EFFECT_STASIS_LOCK, 1, 0); break;
    case CONTACT_BITA_LOCK_HIT: ds_effect_play(DS_EFFECT_STASIS_HIT, 1, 0); break;
    case CONTACT_TREE_SPLIT: tree(k->at); break;
    case CONTACT_BITA_LOCK_END: ds_effect_play(DS_EFFECT_STASIS_END, 1, 0); break;
    }
}
