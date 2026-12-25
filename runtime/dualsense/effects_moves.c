// The haptic effects of Link's moves and Stasis (effects_moves.h). What each one feels like: ds_effects_table.h.
#include "effects_moves.h"

#include "ds_effects.h"

void effects_moves_action(LinkAction a) {
    switch (a) {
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

void effects_moves_contact(const HapticContact *k) {
    switch (k->type) {
    // The game's name for Stasis is "BitaLock".
    case CONTACT_BITA_LOCK_START: ds_effect_play(DS_EFFECT_STASIS_LOCK, 1, 0); break;
    case CONTACT_BITA_LOCK_HIT: ds_effect_play(DS_EFFECT_STASIS_HIT, 1, 0); break;
    case CONTACT_BITA_LOCK_END: ds_effect_play(DS_EFFECT_STASIS_END, 1, 0); break;
    }
}
