// Link's weapon as haptic effects (ds_weapon.h).
#include "ds_weapon.h"

#include <stdatomic.h>
#include <string.h>

#include "../game_sites.h"
#include "../hle.h"
#include "ds_effects.h"
#include "haptic_contacts.h"

static bool guest(uint64_t a, uint64_t size) { return a >= GUEST_LO && a < GUEST_HI && size <= GUEST_HI - a; }

// The pouch keeps its entries in a list: the head at +0x68 (the first link at +0x70), the link's offset in an entry at
// +0x7c, the next one 8 past it. An entry: type +0x18, value +0x20, equipped +0x24, name +0x30. As the game's own store of an
// equipped item's wear walks it (tools/patches.py _no_wear), but without its lock: this only reads, and the worst a change
// in the middle can do is a swing of another weapon's kind, or none.
DsItem ds_equipped_item(DsItemType type) {
    uint64_t slot = guest(g_site.replace_pouch_manager_slot, 8) ? LD64(g_site.replace_pouch_manager_slot) : 0;
    uint64_t mgr = guest(slot, 8) ? LD64(slot) : 0;  // (runtime/quick_drop_action.c reads it the same way)
    if (!guest(mgr, 0x80)) return (DsItem){0};
    uint64_t head = mgr + 0x68, link = LD64(mgr + 0x70);
    int64_t off = (int32_t)LD32(mgr + 0x7c);
    for (int i = 0; i < 600 && link != head; i++) {
        uint64_t item = link - (uint64_t)off;
        if (!guest(link, 16) || !guest(item, 0x38)) break;
        if (LD32(item + 0x18) == (uint32_t)type && LD8(item + 0x24)) {
            uint64_t name = LD64(item + 0x30);
            return (DsItem){guest(name, 64) ? (const char *)(uintptr_t)name : NULL, (int32_t)LD32(item + 0x20)};
        }
        link = LD64(link + 8);
    }
    return (DsItem){0};
}

DsGear ds_weapon_equipped(void) { return ds_gear_of(0, ds_equipped_item(DS_ITEM_WEAPON).name); }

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

// ---- Hits

enum { HIT_WINDOW_MS = 60 };  // between a hit's cost and its contact
static _Atomic uint64_t hit_ns, contact_ns;  // the last ones still without the other; 0: none
static _Atomic unsigned contact_struck;
RT_ON_RESET(ds_weapon_reset) { atomic_store(&hit_ns, 0); atomic_store(&contact_ns, 0); }

static bool recent(_Atomic uint64_t *at, uint64_t now) {  // (takes it: one cost goes with one contact)
    uint64_t t = atomic_exchange(at, 0);
    return t && now - t < HIT_WINDOW_MS * 1000000ull;
}

static void material(unsigned struck) {
    switch (struck) {
    case MATERIAL_STONE: case MATERIAL_BONE: case MATERIAL_ICE: case MATERIAL_GLASS:
        ds_effect_play(DS_EFFECT_HIT_ON_STONE, 1, 0);
        break;
    case MATERIAL_METAL: case MATERIAL_WIRE_NET: ds_effect_play(DS_EFFECT_HIT_ON_METAL, 1, 0); break;
    case MATERIAL_WOOD: ds_effect_play(DS_EFFECT_HIT_ON_WOOD, 1, 0); break;
    default: break;  // (a body, or anything soft: the blow alone)
    }
}

static const char *actor_name(uint64_t actor) {  // (+0x10, as in haptic_contacts.c)
    uint64_t name = guest(actor, 0x18) ? LD64(actor + 0x10) : 0;
    return guest(name, 64) ? (const char *)(uintptr_t)name : NULL;
}

// Who holds a weapon: its link to an actor at +0x938 is a slot and the id the slot had then; the slot's id now is at
// +0x40 and its actor at +0x48. The game asks "is he the player" through the same link before it wears Link's gear.
static bool held_by_link(uint64_t weapon) {
    if (!guest(weapon, 0x948)) return false;
    uint64_t slot = LD64(weapon + 0x938);
    uint32_t id = LD32(weapon + 0x940);
    if (id == UINT32_MAX || !guest(slot, 0x50) || LD32(slot + 0x40) != id) return false;
    const char *holder = actor_name(LD64(slot + 0x48));
    return holder && !strncmp(holder, "GameROMPlayer", 14);
}

void rt_weapon_cost(uint64_t life, uint32_t cost, uint32_t taken, int32_t left) {
    uint64_t weapon = guest(life, 0x20) ? LD64(life + 0x18) : 0;
    const char *name = actor_name(weapon);
    bool link = held_by_link(weapon);
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS"))
        LOG("[haptics] cost %u (taken %u of %d) %.40s%s\n", cost, taken, left, name ? name : "?", link ? " by Link" : "");
    if (!link) return;
    if (taken && (int64_t)left - taken <= 0) return;  // (it breaks: ds_wear.c)
    DsEffect e;
    switch (ds_gear_of(0, name)) {
    case DS_GEAR_SWORD: e = DS_EFFECT_HIT_SWORD; break;
    case DS_GEAR_LSWORD: e = DS_EFFECT_HIT_LSWORD; break;
    case DS_GEAR_SPEAR: e = DS_EFFECT_HIT_SPEAR; break;
    default: return;  // (his shield, his bow)
    }
    ds_effect_play(e, 1, 0);
    uint64_t now = plat_now_ns();
    if (recent(&contact_ns, now)) material(atomic_load(&contact_struck));
    else atomic_store(&hit_ns, now);
}

void ds_weapon_contact(unsigned type, unsigned struck) {
    if (type != CONTACT_NORMAL_HIT && type != CONTACT_IMPACT_HIT && type != CONTACT_WOODCUTTER) return;
    uint64_t now = plat_now_ns();
    if (recent(&hit_ns, now)) {
        material(struck);
        return;
    }
    atomic_store(&contact_struck, struck);
    atomic_store(&contact_ns, now);
}
