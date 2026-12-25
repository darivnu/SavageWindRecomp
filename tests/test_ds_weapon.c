// Link's weapon as haptic effects (runtime/dualsense/ds_weapon.c): which weapon a made-up pouch has equipped, and which
// actions are swings. No game. make test-ds-weapon
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#ifndef _WIN32
#include <sys/mman.h>
#endif
#include "../runtime/dualsense/ds_weapon.c"
#include "../runtime/dualsense/ds_wear.c"

GameSites g_site;
uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}
static int plays;
static DsEffect last;
void ds_effect_play(DsEffect e, float intensity, float side) { (void)intensity; (void)side; plays++; last = e; }

#define POOL GUEST_LO
enum { SITE = 0, SLOT = 8, MGR = 0x100, ITEMS = 0x1000, ITEM = 0x100, OFFSET = 8 };
static void item(int i, uint32_t type, bool equipped, const char *name) {
    uint64_t a = POOL + ITEMS + (uint64_t)i * ITEM;
    ST32(a + 0x18, type);
    ST8(a + 0x24, equipped);
    ST64(a + 0x30, a + 0x80);
    strcpy((char *)(uintptr_t)(a + 0x80), name);
}
static void chain(int n) {  // the entries in a circle through the head
    uint64_t head = POOL + MGR + 0x68, at = head;
    ST32(POOL + MGR + 0x7c, OFFSET);
    for (int i = 0; i < n; i++) {
        uint64_t link = POOL + ITEMS + (uint64_t)i * ITEM + OFFSET;
        ST64(at + 8, link);
        at = link;
    }
    ST64(at + 8, head);
}

int main(void) {
    // No game yet: no site, no weapon, no swing.
    assert(ds_weapon_equipped() == DS_GEAR_OTHER);
    ds_weapon_action(LINK_ACTION_PlayerCutNormal);
    assert(plays == 0);
#ifndef _WIN32
    void *mem = mmap((void *)(uintptr_t)POOL, 0x10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0);
    assert(mem == (void *)(uintptr_t)POOL);
    g_site.replace_pouch_manager_slot = POOL + SITE;
    assert(ds_weapon_equipped() == DS_GEAR_OTHER);  // (the game has not made its pouch)
    ST64(POOL + SITE, POOL + SLOT);
    ST64(POOL + SLOT, POOL + MGR);
    item(0, 0, false, "Weapon_Lsword_001");
    item(1, 3, true, "Weapon_Shield_001");
    item(2, 1, true, "Weapon_Bow_001");
    item(3, 0, true, "Weapon_Sword_044");
    chain(3); assert(ds_weapon_equipped() == DS_GEAR_OTHER);  // (a shield and a bow, no weapon in hand)
    chain(4); assert(ds_weapon_equipped() == DS_GEAR_SWORD);

    static const struct { const char *name; DsEffect e; } kinds[] = {
        {"Weapon_Sword_044", DS_EFFECT_SWING_SWORD}, {"Weapon_Lsword_036", DS_EFFECT_SWING_LSWORD},
        {"Weapon_Spear_027", DS_EFFECT_SWING_SPEAR}};
    for (int k = 0; k < 3; k++) {
        item(3, 0, true, kinds[k].name);
        plays = 0; ds_weapon_action(LINK_ACTION_PlayerCutNormal);
        assert(plays == 1 && last == kinds[k].e);
    }
    // Only swings, and none of those the game vibrates for itself.
    int swings = 0;
    for (int a = 0; a < LINK_ACTION_COUNT; a++) { plays = 0; ds_weapon_action((LinkAction)a); swings += plays; }
    assert(swings == 7);
    static const LinkAction games_own[] = {LINK_ACTION_PlayerCutTurnLSword, LINK_ACTION_PlayerCutFall, LINK_ACTION_PlayerCutHorseJump,
                                           LINK_ACTION_PlayerCutReverse, LINK_ACTION_PlayerJump, LINK_ACTION_PlayerWait};
    for (int i = 0; i < 6; i++) { plays = 0; ds_weapon_action(games_own[i]); assert(plays == 0); }

    // A broken list ends: a link outside the game's memory, or one that never comes back to the head.
    ST64(POOL + ITEMS + OFFSET + 8, 0x1234); assert(ds_weapon_equipped() == DS_GEAR_OTHER);
    ST64(POOL + ITEMS + OFFSET + 8, POOL + ITEMS + OFFSET); assert(ds_weapon_equipped() == DS_GEAR_OTHER);
#endif
    puts("ds_weapon: equipped weapon and swing checks passed");
    return 0;
}
