// The wear of Link's equipped gear (ds_wear.h).
#include "ds_wear.h"

#include <stdlib.h>
#include <string.h>

#include "../hle.h"
#include "ds_effects.h"

DsGear ds_gear_of(uint32_t type, const char *name) {
    if (type == 1) return DS_GEAR_BOW;
    if (type == 3) return DS_GEAR_SHIELD;
    if (type != 0 || !name) return DS_GEAR_OTHER;
    if (!strncmp(name, "Weapon_Sword_", 13)) return DS_GEAR_SWORD;
    if (!strncmp(name, "Weapon_Lsword_", 14)) return DS_GEAR_LSWORD;
    if (!strncmp(name, "Weapon_Spear_", 13)) return DS_GEAR_SPEAR;
    return DS_GEAR_OTHER;
}

void ds_gear_worn(DsGear gear, int32_t oldv, int32_t newv) {
    if (newv >= oldv || oldv <= 0) return;
    // A weapon wears out when it hits something, and only Link's passes here: this is his hit landing. The game's
    // contact event of the same hit names who is hit, not who hits (haptic_contacts.h).
    bool broke = newv <= 0;
    switch (gear) {
    case DS_GEAR_SWORD: ds_effect_play(broke ? DS_EFFECT_WEAPON_BREAK : DS_EFFECT_HIT_SWORD, 1, 0); break;
    case DS_GEAR_LSWORD: ds_effect_play(broke ? DS_EFFECT_WEAPON_BREAK : DS_EFFECT_HIT_LSWORD, 1, 0); break;
    case DS_GEAR_SPEAR: ds_effect_play(broke ? DS_EFFECT_WEAPON_BREAK : DS_EFFECT_HIT_SPEAR, 1, 0); break;
    case DS_GEAR_SHIELD:  // (on the left arm; a blow it takes plays with Link's action, link_actions.c)
        if (broke) ds_effect_play(DS_EFFECT_SHIELD_BREAK, 1, -.7f);
        break;
    case DS_GEAR_BOW: case DS_GEAR_OTHER: break;
    }
}

static const char *item_name(uint64_t item) {  // (the entry's name string: +0x30, as runtime/equip_set.c reads it)
    if (item < GUEST_LO || item >= GUEST_HI - 0x38) return NULL;
    uint64_t name = LD64(item + 0x30);
    return name >= GUEST_LO && name < GUEST_HI - 64 ? (const char *)(uintptr_t)name : NULL;
}

void rt_equipped_wear(uint32_t type, int32_t newv, int32_t oldv, uint64_t item) {
    if (newv >= oldv || type == 2) return;  // (arrows: a count)
    const char *name = item_name(item);
    DsGear gear = ds_gear_of(type, name);
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS"))
        LOG("[haptics] wear type %u gear %d %.40s: %d -> %d\n", type, (int)gear, name ? name : "?", oldv, newv);
    ds_gear_worn(gear, oldv, newv);
}
