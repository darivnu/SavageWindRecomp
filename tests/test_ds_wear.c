// The wear of Link's gear as haptic events (runtime/dualsense/ds_wear.c), with no game. make test-ds-wear
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../runtime/dualsense/ds_wear.c"

uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}
static int plays;
static DsEffect last;
static float last_side;
void ds_effect_play(DsEffect e, float intensity, float side) { assert(intensity > 0); plays++; last = e; last_side = side; }

int main(void) {
    assert(ds_gear_of(0, "Weapon_Sword_001") == DS_GEAR_SWORD);
    assert(ds_gear_of(0, "Weapon_Lsword_036") == DS_GEAR_LSWORD);
    assert(ds_gear_of(0, "Weapon_Spear_027") == DS_GEAR_SPEAR);
    assert(ds_gear_of(1, "Weapon_Bow_001") == DS_GEAR_BOW && ds_gear_of(3, NULL) == DS_GEAR_SHIELD);
    assert(ds_gear_of(0, NULL) == DS_GEAR_OTHER && ds_gear_of(0, "Armor_001") == DS_GEAR_OTHER && ds_gear_of(2, "x") == DS_GEAR_OTHER);

    // A weapon that wears has hit something: one hit, of its kind.
    ds_gear_worn(DS_GEAR_SWORD, 1700, 1600); assert(plays == 1 && last == DS_EFFECT_HIT_SWORD);
    ds_gear_worn(DS_GEAR_LSWORD, 1700, 1600); assert(plays == 2 && last == DS_EFFECT_HIT_LSWORD);
    ds_gear_worn(DS_GEAR_SPEAR, 1700, 1600); assert(plays == 3 && last == DS_EFFECT_HIT_SPEAR);
    // Broken: the break instead of the hit; a repair, an equal value or an already broken one is nothing.
    plays = 0;
    ds_gear_worn(DS_GEAR_SWORD, 100, 0); assert(plays == 1 && last == DS_EFFECT_WEAPON_BREAK);
    ds_gear_worn(DS_GEAR_LSWORD, 100, -20); ds_gear_worn(DS_GEAR_SPEAR, 1, 0); assert(plays == 3);
    ds_gear_worn(DS_GEAR_SWORD, 0, 0); ds_gear_worn(DS_GEAR_SWORD, 500, 500); ds_gear_worn(DS_GEAR_SWORD, 100, 1700);
    ds_gear_worn(DS_GEAR_BOW, 100, 0); ds_gear_worn(DS_GEAR_SHIELD, 1700, 1600);
    // The game's call: no entry to read a name from, arrows, and a value that rises.
    rt_equipped_wear(0, 0, 100, 0); rt_equipped_wear(2, 0, 5, 0); rt_equipped_wear(0, 1700, 0, 0);
    assert(plays == 3);
    ds_gear_worn(DS_GEAR_SHIELD, 100, 0); assert(plays == 4 && last == DS_EFFECT_SHIELD_BREAK && last_side < 0);
    puts("ds_wear: gear kinds, wear and break checks passed");
    return 0;
}
