// Link's weapon as haptic effects (ds_weapon.h).
#include "ds_weapon.h"

#include "../game_sites.h"
#include "../hle.h"
#include "ds_effects.h"

static bool guest(uint64_t a, uint64_t size) { return a >= GUEST_LO && a < GUEST_HI && size <= GUEST_HI - a; }

// The pouch keeps its entries in a list: the head at +0x68 (the first link at +0x70), the link's offset in an entry at
// +0x7c, the next one 8 past it. An entry: type +0x18, equipped +0x24, name +0x30. As the game's own store of an
// equipped item's wear walks it (tools/patches.py _no_wear).
DsGear ds_weapon_equipped(void) {
    uint64_t slot = guest(g_site.replace_pouch_manager_slot, 8) ? LD64(g_site.replace_pouch_manager_slot) : 0;
    uint64_t mgr = guest(slot, 8) ? LD64(slot) : 0;  // (runtime/quick_drop_action.c reads it the same way)
    if (!guest(mgr, 0x80)) return DS_GEAR_OTHER;
    uint64_t head = mgr + 0x68, link = LD64(mgr + 0x70);
    int64_t off = (int32_t)LD32(mgr + 0x7c);
    for (int i = 0; i < 600 && link != head; i++) {
        uint64_t item = link - (uint64_t)off;
        if (!guest(link, 16) || !guest(item, 0x38)) break;
        if (LD32(item + 0x18) == 0 && LD8(item + 0x24)) {
            uint64_t name = LD64(item + 0x30);
            return guest(name, 64) ? ds_gear_of(0, (const char *)(uintptr_t)name) : DS_GEAR_OTHER;
        }
        link = LD64(link + 8);
    }
    return DS_GEAR_OTHER;
}

static void swing(DsGear gear, float intensity) {
    switch (gear) {
    case DS_GEAR_SWORD: ds_effect_play(DS_EFFECT_SWING_SWORD, intensity, 0); break;
    case DS_GEAR_LSWORD: ds_effect_play(DS_EFFECT_SWING_LSWORD, intensity, 0); break;
    case DS_GEAR_SPEAR: ds_effect_play(DS_EFFECT_SWING_SPEAR, intensity, 0); break;
    case DS_GEAR_BOW: case DS_GEAR_SHIELD: case DS_GEAR_OTHER: break;
    }
}

void ds_weapon_action(LinkAction a) {
    switch (a) {
    case LINK_ACTION_PlayerCutNormal: case LINK_ACTION_PlayerCutDash: case LINK_ACTION_PlayerCutAfterJump:
    case LINK_ACTION_PlayerCutAfterJust: case LINK_ACTION_PlayerStepAttack: case LINK_ACTION_PlayerWeaponThrow:
    case LINK_ACTION_PlayerCutTurn:  // (the one-handed and spear spin: the two-handed one has the game's own)
        swing(ds_weapon_equipped(), 1);
        break;
    default: break;
    }
}
