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
static DsEffect last, before_last;
void ds_effect_play(DsEffect e, float intensity, float side) { (void)intensity; (void)side; plays++; before_last = last; last = e; }
static uint64_t now_ms = 1000;
uint64_t plat_now_ns(void) { return now_ms * 1000000ull; }

#define POOL GUEST_LO
enum { SITE = 0, SLOT = 8, MGR = 0x100, ITEMS = 0x1000, ITEM = 0x100, OFFSET = 8 };
static void item(int i, uint32_t type, bool equipped, const char *name) {
    uint64_t a = POOL + ITEMS + (uint64_t)i * ITEM;
    ST32(a + 0x18, type);
    ST32(a + 0x20, (uint32_t)(100 + i));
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
    DsItem shield = ds_equipped_item(DS_ITEM_SHIELD);
    assert(!strcmp(shield.name, "Weapon_Shield_001") && shield.value == 101 && !ds_equipped_item(DS_ITEM_ARROW).name);

    static const struct { const char *name; DsEffect e; } kinds[] = {
        {"Weapon_Sword_044", DS_EFFECT_SWING_SWORD}, {"Weapon_Lsword_036", DS_EFFECT_SWING_LSWORD},
        {"Weapon_Spear_027", DS_EFFECT_SWING_SPEAR}};
    for (int k = 0; k < 3; k++) {
        item(3, 0, true, kinds[k].name);
        plays = 0; ds_weapon_action(LINK_ACTION_PlayerCutNormal);
        assert(plays == 1 && last == kinds[k].e);
    }
    // Only swings, none of those the game vibrates for itself, and not the flurry rush (effects_moves.c).
    int swings = 0;
    for (int a = 0; a < LINK_ACTION_COUNT; a++) { plays = 0; ds_weapon_action((LinkAction)a); swings += plays; }
    assert(swings == 6);
    static const LinkAction games_own[] = {LINK_ACTION_PlayerCutTurnLSword, LINK_ACTION_PlayerCutFall, LINK_ACTION_PlayerCutHorseJump,
                                           LINK_ACTION_PlayerCutReverse, LINK_ACTION_PlayerJump, LINK_ACTION_PlayerWait};
    for (int i = 0; i < 6; i++) { plays = 0; ds_weapon_action(games_own[i]); assert(plays == 0); }

    // A broken list ends: a link outside the game's memory, or one that never comes back to the head.
    ST64(POOL + ITEMS + OFFSET + 8, 0x1234); assert(ds_weapon_equipped() == DS_GEAR_OTHER);
    ST64(POOL + ITEMS + OFFSET + 8, POOL + ITEMS + OFFSET); assert(ds_weapon_equipped() == DS_GEAR_OTHER);

    // A weapon in someone's hands: its life object, the weapon, its link to who holds it, and his name.
    enum { LIFE = 0x4000, WEAPON = 0x5000, HOLDER = 0x6000, SLOT_OF = 0x6100, NAMES = 0x6200 };
    char *weapon_name = (char *)(uintptr_t)(POOL + NAMES), *holder_name = weapon_name + 0x80;
    ST64(POOL + LIFE + 0x18, POOL + WEAPON);
    ST64(POOL + WEAPON + 0x10, POOL + NAMES);
    ST64(POOL + WEAPON + 0x938, POOL + SLOT_OF);
    ST32(POOL + WEAPON + 0x940, 77);
    ST32(POOL + SLOT_OF + 0x40, 77);
    ST64(POOL + SLOT_OF + 0x48, POOL + HOLDER);
    ST64(POOL + HOLDER + 0x10, POOL + NAMES + 0x80);
    strcpy(weapon_name, "Weapon_Sword_013"); strcpy(holder_name, "GameROMPlayer");
#define HIT(cost, taken, left) rt_weapon_cost(POOL + LIFE, cost, taken, left)
#define ALONE() (now_ms += 1000, plays = 0)
    // Link's hit: the blow; on a body nothing more. Unbreakable (nothing taken): the same.
    ALONE(); HIT(100, 100, 600); assert(plays == 1 && last == DS_EFFECT_HIT_SWORD);
    ds_weapon_contact(CONTACT_NORMAL_HIT, MATERIAL_RAGDOLL); assert(plays == 1);
    ALONE(); HIT(100, 0, 600); assert(plays == 1 && last == DS_EFFECT_HIT_SWORD);
    ALONE(); HIT(100, 0, 50); assert(plays == 1);
    // The hit that breaks it is left to the break.
    ALONE(); HIT(100, 100, 100); assert(plays == 0);
    // What it lands on, on top; whichever event comes first.
    static const struct { unsigned m; DsEffect e; } on[] = {{MATERIAL_STONE, DS_EFFECT_HIT_ON_STONE},
        {MATERIAL_METAL, DS_EFFECT_HIT_ON_METAL}, {MATERIAL_WOOD, DS_EFFECT_HIT_ON_WOOD}};
    for (int i = 0; i < 3; i++) {
        ALONE(); HIT(100, 100, 600); now_ms += 5; ds_weapon_contact(CONTACT_NORMAL_HIT, on[i].m);
        assert(plays == 2 && before_last == DS_EFFECT_HIT_SWORD && last == on[i].e);
        ds_weapon_contact(CONTACT_NORMAL_HIT, on[i].m); assert(plays == 2);  // (one hit, one contact)
        ALONE(); ds_weapon_contact(CONTACT_NORMAL_HIT, on[i].m); assert(plays == 0);
        now_ms += 20; HIT(100, 100, 600); assert(plays == 2 && before_last == DS_EFFECT_HIT_SWORD && last == on[i].e);
    }
    // Too far apart, or a contact that is no hit: only the blow.
    ALONE(); HIT(100, 100, 600); now_ms += 200; ds_weapon_contact(CONTACT_NORMAL_HIT, MATERIAL_STONE); assert(plays == 1);
    ALONE(); HIT(100, 100, 600); ds_weapon_contact(CONTACT_DEFAULT, MATERIAL_STONE); assert(plays == 1);
    // The other kinds of weapon, and what is none.
    strcpy(weapon_name, "Weapon_Lsword_001"); ALONE(); HIT(100, 100, 600); assert(plays == 1 && last == DS_EFFECT_HIT_LSWORD);
    strcpy(weapon_name, "Weapon_Spear_001"); ALONE(); HIT(100, 100, 600); assert(plays == 1 && last == DS_EFFECT_HIT_SPEAR);
    strcpy(weapon_name, "Weapon_Shield_002"); ALONE(); HIT(100, 100, 600); assert(plays == 0);
    // Anyone else's weapon, a holder that is gone (the slot was given again), no holder, and bad objects.
    strcpy(weapon_name, "Weapon_Spear_001");
    strcpy(holder_name, "Enemy_Moriblin_Junior"); ALONE(); HIT(100, 100, 600); assert(plays == 0);
    strcpy(holder_name, "GameROMPlayer2"); ALONE(); HIT(100, 100, 600); assert(plays == 0);
    strcpy(holder_name, "GameROMPlayer");
    ST32(POOL + SLOT_OF + 0x40, 78); ALONE(); HIT(100, 100, 600); assert(plays == 0);
    ST32(POOL + SLOT_OF + 0x40, UINT32_MAX); ST32(POOL + WEAPON + 0x940, UINT32_MAX); ALONE(); HIT(100, 100, 600); assert(plays == 0);
    ALONE(); rt_weapon_cost(0, 100, 100, 600); rt_weapon_cost(GUEST_HI - 8, 100, 100, 600); assert(plays == 0);
#endif
    puts("ds_weapon: equipped weapon, swing, hit and material checks passed");
    return 0;
}
