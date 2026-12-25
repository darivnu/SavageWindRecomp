// L2 and R2 in the game's own moments (runtime/dualsense/effects_triggers.c), on a made-up Link; no game files.
// make test-effects-triggers
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <sys/mman.h>
#include <time.h>
#endif

#include "../runtime/dualsense/effects_triggers.c"

// Effects as mode * 1000 + zone * 100 + strength; hz apart.
static DsTriggerEffect now_on[DS_TRIGGER_COUNT];
static int hz_now;
DsTriggerEffect ds_trigger_resist(int zone, int strength) {
    assert(strength >= 1 && strength <= DS_TRIGGER_MAX_STRENGTH);
    return (DsTriggerEffect)(1000 + zone * 100 + strength);
}
DsTriggerEffect ds_trigger_vibrate(int zone, int strength, int hz) {
    assert(strength >= 1 && strength <= DS_TRIGGER_MAX_STRENGTH && hz > 0 && hz < 256);
    hz_now = hz;
    return (DsTriggerEffect)(2000 + zone * 100 + strength);
}
DsTriggerEffect ds_trigger_slope(int zone, int from, int to) {
    assert(from >= 1 && to > from && to <= 8 + 1);  // (8 is the most there is: ds_triggers.c clamps)
    return (DsTriggerEffect)(30000 + zone * 100 + from * 10 + to);
}
static bool in_event;
bool framepace_in_event(void) { return in_event; }
void ds_trigger_hold(DsTrigger t, DsTriggerEffect e) { now_on[t] = e; }
#define L2 now_on[DS_TRIGGER_L2]
#define R2 now_on[DS_TRIGGER_R2]

static bool in_use = true;
bool ds_triggers_in_use(void) { return in_use; }

static DsItem gear[4];
static int pouch_reads;
DsItem ds_equipped_item(DsItemType type) { pouch_reads++; return gear[type]; }
static bool unmapped;  // (Link's memory went away)
bool control_mem_peek(uint64_t at, void *buf, size_t n) {
    if (unmapped) return false;
    memcpy(buf, (const void *)(uintptr_t)at, n);
    return true;
}
static GameItem items[] = {{.actor = "Weapon_Shield_040", .guard = 3}, {.actor = "Weapon_Shield_003", .guard = 70},
                           {.actor = "Weapon_Bow_001", .attack = 5}, {.actor = "Weapon_Bow_009", .attack = 44}};
const GameItem *items_by_actor(const char *actor) {
    for (size_t i = 0; i < sizeof items / sizeof *items; i++)
        if (!strcmp(items[i].actor, actor)) return &items[i];
    return NULL;
}
static uint64_t ms = 5000;
uint64_t plat_now_ns(void) { return ms * 1000000ull; }

#ifndef _WIN32
static void frame(void) { L2 = 9999; effects_triggers_frame(); }
static void settle(Stat *s, const char *name) {  // (the look-up is another thread's)
    for (int i = 0; i < 2000 && stat_of(s, name) < 0; i++) nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    assert(stat_of(s, name) >= 0);
}
#endif

int main(void) {
    effects_triggers_frame();  // (no Link yet)
    assert(!L2 && !R2);
#ifndef _WIN32
    uint64_t base = GUEST_LO, action = base + 0x100, link = base + 0x1000;
    assert(mmap((void *)(uintptr_t)base, 0x10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) ==
           (void *)(uintptr_t)base);
    ST64(action + 8, link);
    ST64(link + 0x10, base + 0x4000);
    strcpy((char *)(uintptr_t)(base + 0x4000), "GameROMPlayer");
#define ACT(x) effects_triggers_action(LINK_ACTION_##x, action)

    // The shield: up, its guard sets the force. While the guard is not known yet, a middle one.
    ACT(PlayerWait); frame(); assert(L2 == 9999);  // (nothing asked)
    ST8(link + 0xc40, 0x10); frame(); assert(L2 == 9999);  // (no shield)
    gear[DS_ITEM_SHIELD].name = "Weapon_Shield_040";
    frame(); assert(L2 == 1603 || L2 == 1602);
    settle(&shield_guard, "Weapon_Shield_040"); frame(); assert(L2 == 1602);
    gear[DS_ITEM_SHIELD].name = "Weapon_Shield_003";
    settle(&shield_guard, "Weapon_Shield_003"); frame(); assert(L2 == 1605);
    // A blow shakes it, a parry clicks, a broken guard lets it go: each for a moment, and back.
    ACT(PlayerGuardSlip); frame(); assert(L2 == 2606);
    ms += 130; frame(); assert(L2 == 1605);
    effects_triggers_parry(); frame(); assert(L2 == 2606);
    ms += 70; frame(); assert(L2 == 1605);
    ACT(PlayerGuardBreak); frame(); assert(L2 == DS_TRIGGER_OFF);
    ms += 510; frame(); assert(L2 == 1605);
    // The parry's swing is still the shield.
    ST8(link + 0xc40, 0); ACT(PlayerGuardJust); frame(); assert(L2 == 1605);
    ACT(PlayerWait);
    // Lowered: loose at once, and nothing more asked.
    ST8(link + 0xc40, 0); frame(); assert(L2 == DS_TRIGGER_OFF);
    frame(); assert(L2 == 9999);
    // ZL without a shield up: barely there. Another actor where Link was: nothing.
    ACT(PlayerAtnMove); frame(); assert(L2 == 1601);
    ACT(PlayerWait); ST8(link + 0xc40, 0x10); frame(); assert(L2 == 1605);
    strcpy((char *)(uintptr_t)(base + 0x4000), "Npc_Zora001"); frame(); assert(L2 == DS_TRIGGER_OFF);
    strcpy((char *)(uintptr_t)(base + 0x4000), "GameROMPlayer"); ST8(link + 0xc40, 0);
    effects_triggers_action(LINK_ACTION_PlayerWait, 0);  // (an action that is no guest object is not read)
    frame(); frame(); assert(L2 == 9999);

    // His memory gone after a load, with the shield up just before: nothing is read, and L2 goes loose.
    ACT(PlayerAtnWait); ST8(link + 0xc40, 0x10); frame(); assert(L2 == 1605);
    ACT(PlayerWait); unmapped = true; frame(); assert(L2 == DS_TRIGGER_OFF); unmapped = false;
    // Nobody to feel it (another controller, adaptive_triggers = 0): no work, and back again when there is.
    frame(); assert(L2 == 1605);
    in_use = false; pouch_reads = 0; R2 = 9999;
    frame(); effects_triggers_bow(); assert(L2 == 9999 && R2 == 9999 && !pouch_reads);
    in_use = true; frame(); assert(L2 == 1605 && pouch_reads);
    ST8(link + 0xc40, 0); frame(); assert(L2 == DS_TRIGGER_OFF);

    // Shocked and frozen: both, from where the fingers rest, until the next action or for a while at most.
    ACT(PlayerElectric); frame(); assert(L2 == 2104 && R2 == 2104);
    ACT(PlayerWait); assert(R2 == DS_TRIGGER_OFF); frame(); assert(L2 == DS_TRIGGER_OFF && R2 == DS_TRIGGER_OFF);
    ACT(PlayerIce); frame(); assert(L2 == 1105 && R2 == 1105);
    ms += 10001; R2 = 0; frame(); assert(L2 == DS_TRIGGER_OFF && R2 == 0);
    ACT(PlayerDead); frame(); assert(!R2 && L2 == 9999);
#endif

    // The bow's string: there while he could shoot, the same however far it is drawn, harder with a stronger bow.
#define BOW() (R2 = 9999, effects_triggers_bow())
    gear[DS_ITEM_ARROW] = (DsItem){"NormalArrow", 20};
    gear[DS_ITEM_BOW] = (DsItem){"Weapon_Bow_999", 2000};
    BOW(); assert(R2 == 30127);  // (nothing is known of this bow: a normal one)
#ifndef _WIN32
    gear[DS_ITEM_BOW].name = "Weapon_Bow_001"; settle(&bow_attack, "Weapon_Bow_001"); BOW(); assert(R2 == 30126);
    gear[DS_ITEM_BOW].name = "Weapon_Bow_009"; settle(&bow_attack, "Weapon_Bow_009"); BOW(); assert(R2 == 30128);
    // It is there before he takes the bow out, whatever he does that lets him; on a wall, on the cycle and in anything
    // else it is not, and the next action brings it back.
#define FRAME_R2() (R2 = 9999, effects_triggers_frame(), R2)
    ACT(PlayerMove); assert(FRAME_R2() == 30128);
    effects_triggers_hands_busy(); assert(FRAME_R2() == 9999);
    ACT(PlayerFall); assert(FRAME_R2() == 30128);
    ACT(PlayerSwimMove); assert(FRAME_R2() == 9999);
    ACT(PlayerGrabWait); assert(FRAME_R2() == 9999);
    ACT(PlayerTalk); assert(FRAME_R2() == 9999);
    ACT(PlayerCutNormal); assert(FRAME_R2() == 30128);
    // Shocked or frozen, R2 is not the string's.
    ACT(PlayerIce); BOW(); assert(R2 == 9999);
    ACT(PlayerWait); BOW(); assert(R2 == 30128);
#endif
    // Shot: loose at once, and for a moment, until the next arrow is on the string.
    effects_triggers_bow_shot(); assert(R2 == DS_TRIGGER_OFF);
    ms += 300; BOW(); assert(R2 == 9999);
    ms += 60; BOW(); assert(R2 != 9999);
    // No arrows, no bow, a cutscene: nothing is asked for, and it runs out by itself.
    gear[DS_ITEM_ARROW].value = 0; BOW(); assert(R2 == 9999);
    gear[DS_ITEM_ARROW].value = 20; in_event = true; BOW(); assert(R2 == 9999); in_event = false;
    DsItem bow = gear[DS_ITEM_BOW];
    gear[DS_ITEM_BOW].name = NULL; BOW(); assert(R2 == 9999);
    gear[DS_ITEM_BOW] = bow; BOW(); assert(R2 != 9999);
    // The three feels, each harder than the one before (tools/dualsense/bow_feel.c).
    DsTriggerEffect medium = R2;
    effects_triggers_bow_feel(BOW_SOFT); BOW(); assert(R2 < medium);
    effects_triggers_bow_feel(BOW_HARD); BOW(); assert(R2 > medium);
    puts("effects_triggers: shield, blow, parry, broken guard, shock, ice and bow checks passed");
    return 0;
}
