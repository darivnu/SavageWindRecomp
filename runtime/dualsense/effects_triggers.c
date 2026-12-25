// The adaptive triggers in the game's own moments (effects_triggers.h).
#include "effects_triggers.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "../control_mem.h"
#include "../hle.h"
#include "../items.h"
#include "ds_triggers.h"
#include "ds_weapon.h"

extern bool framepace_in_event(void);  // runtime/hle/framepace.c

enum { ZONE = DS_TRIGGER_PAST_PRESS, FROM_REST = 1 };
enum { SHOCK_MS = 2500, FROZEN_MS = 10000 };  // (at most: the next action ends them)

static _Atomic uint64_t link_at;         // Link, from his last action
static _Atomic int last = LINK_ACTION_COUNT;
static _Atomic uint64_t last_ms;
static _Atomic uint64_t blow_until, loose_until, parry_until;  // L2, in ms
static _Atomic uint64_t nocked_at;                             // R2: after a shot, when the next arrow is on the string
static atomic_bool hands_busy;  // since his last action he took hold of a wall or got on the cycle
RT_ON_RESET(effects_triggers_reset) {
    atomic_store(&hands_busy, false);
    atomic_store(&link_at, 0);
    atomic_store(&last, LINK_ACTION_COUNT);
    atomic_store(&blow_until, 0), atomic_store(&loose_until, 0), atomic_store(&parry_until, 0), atomic_store(&nocked_at, 0);
}

static uint64_t now_ms(void) { return plat_now_ns() / 1000000; }

// ---- What Link carries. The game's item list (runtime/items.c) is read from its files the first time, which takes too
// long for a game frame: another thread looks each new piece up, and until it answers the stat is -1.
typedef struct {
    _Atomic uint32_t asked;   // the hash of the name last looked up
    _Atomic uint64_t answer;  // the hash, and the stat below it
    bool guard;               // the shield's guard, or the bow's attack
} Stat;
static Stat shield_guard = {.guard = true}, bow_attack;
typedef struct { Stat *s; uint32_t hash; char name[64]; } Lookup;

static void *look_up(void *arg) {
    Lookup *l = arg;
    const GameItem *it = items_by_actor(l->name);
    uint64_t answer = (uint64_t)l->hash << 32 | (uint32_t)(it ? l->s->guard ? it->guard : it->attack : 0);
    static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;  // (two look-ups may end in the other order: the last piece asked stays)
    pthread_mutex_lock(&one);
    if (atomic_load(&l->s->asked) == l->hash) atomic_store(&l->s->answer, answer);
    pthread_mutex_unlock(&one);
    free(l);
    return NULL;
}

static int stat_of(Stat *s, const char *name) {
    uint32_t h = 2166136261u;
    for (const char *p = name; *p && p < name + 63; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    uint64_t a = atomic_load(&s->answer);
    if ((uint32_t)(a >> 32) == h) return (int32_t)(uint32_t)a;
    if (atomic_exchange(&s->asked, h) == h) return -1;
    Lookup *l = malloc(sizeof *l);
    pthread_t t;
    if (!l) return -1;
    l->s = s, l->hash = h;
    snprintf(l->name, sizeof l->name, "%s", name);
    if (pthread_create(&t, NULL, look_up, l) == 0) pthread_detach(t);
    else free(l);
    return -1;
}

// ---- L2

static int shield_strength(void) {  // 0: no shield. A pot lid gives 2, a good shield 5
    DsItem shield = ds_equipped_item(DS_ITEM_SHIELD);
    if (!shield.name) return 0;
    int guard = stat_of(&shield_guard, shield.name);
    return guard < 0 ? 3 : guard < 10 ? 2 : guard < 30 ? 3 : guard < 60 ? 4 : 5;
}

static bool peek(uint64_t at, void *out, size_t n) {
    return at >= GUEST_LO && at < GUEST_HI && n <= GUEST_HI - at && control_mem_peek(at, out, n);
}

// Link's state byte: 0x10 while his shield is up (runtime/assists.c rt_guard_just_read). The actor is remembered from
// his last action and may be gone by now (a load, a warp), its memory with it: control_mem_peek then says no.
static bool link_state(uint64_t actor, uint8_t *state) {
    uint64_t name;
    char text[14];
    return peek(actor + 0x10, &name, sizeof name) && peek(name, text, sizeof text) &&
           !memcmp(text, "GameROMPlayer", 14) && peek(actor + 0xc40, state, 1);
}

static DsTriggerEffect left(uint64_t link, LinkAction a, uint64_t now) {
    if (now < atomic_load(&loose_until)) return DS_TRIGGER_OFF;
    if (now < atomic_load(&parry_until)) return ds_trigger_vibrate(ZONE, 6, 60);
    if (now < atomic_load(&blow_until)) return ds_trigger_vibrate(ZONE, 6, 25);
    uint8_t state;  // (the parry's swing takes the raised shield's state away)
    if (link_state(link, &state) && (state & 0x10 || a == LINK_ACTION_PlayerGuardJust)) {
        int strength = shield_strength();
        if (strength) return ds_trigger_resist(ZONE, strength);
    }
    bool aimed = a == LINK_ACTION_PlayerAtnWait || a == LINK_ACTION_PlayerAtnMove;  // (ZL held, no shield up)
    return aimed ? ds_trigger_resist(ZONE, 1) : DS_TRIGGER_OFF;
}

// Whether he could take out his bow now. With it in his hand the game itself says so (rt_bow_draw), but the first pull
// comes before that. Attacks and dodges count too: ZR does nothing else there, and R2 does not come and go in a fight.
static bool can_draw(LinkAction a) {
    if (atomic_load(&hands_busy)) return false;
    switch (a) {
    case LINK_ACTION_PlayerWait: case LINK_ACTION_PlayerMove: case LINK_ACTION_PlayerTurnInner:
    case LINK_ACTION_PlayerAtnWait: case LINK_ACTION_PlayerAtnMove:
    case LINK_ACTION_PlayerSquatWait: case LINK_ACTION_PlayerSquatMove: case LINK_ACTION_PlayerFrontRoll:
    case LINK_ACTION_PlayerJump: case LINK_ACTION_PlayerFall: case LINK_ACTION_PlayerLand: case LINK_ACTION_PlayerStopInAir:
    case LINK_ACTION_PlayerBackJump: case LINK_ACTION_PlayerBackJumpLand:
    case LINK_ACTION_PlayerSideStep: case LINK_ACTION_PlayerSideStepLand:
    case LINK_ACTION_PlayerRideJump: case LINK_ACTION_PlayerHorseJump: case LINK_ACTION_PlayerShieldRideMove:
    case LINK_ACTION_PlayerCutNormal: case LINK_ACTION_PlayerCutDash: case LINK_ACTION_PlayerCutAfterJump:
    case LINK_ACTION_PlayerCutTurn: case LINK_ACTION_PlayerGuardSlip: case LINK_ACTION_PlayerGuardJust: return true;
    default: return false;
    }
}
void effects_triggers_hands_busy(void) { atomic_store(&hands_busy, true); }

void effects_triggers_frame(void) {
    static bool on;  // L2 has something
    LinkAction a = (LinkAction)atomic_load(&last);
    if (a == LINK_ACTION_COUNT || !ds_triggers_in_use()) {
        on = false;  // (what was held is loose already, and runs out by itself)
        return;
    }
    uint64_t now = now_ms(), since = now - atomic_load(&last_ms);
    // Both, also with the fingers only resting on them.
    DsTriggerEffect both = a == LINK_ACTION_PlayerElectric && since < SHOCK_MS ? ds_trigger_vibrate(FROM_REST, 4, 60)
                         : a == LINK_ACTION_PlayerIce && since < FROZEN_MS     ? ds_trigger_resist(FROM_REST, 5)
                                                                               : DS_TRIGGER_OFF;
    if (both) ds_trigger_hold(DS_TRIGGER_R2, both);
    else if (can_draw(a)) effects_triggers_bow();
    DsTriggerEffect l2 = both ? both : left(atomic_load(&link_at), a, now);
    if (l2) ds_trigger_hold(DS_TRIGGER_L2, l2);
    if (on && !l2) ds_trigger_hold(DS_TRIGGER_L2, DS_TRIGGER_OFF);  // (at once: only when it ends)
    on = l2 != DS_TRIGGER_OFF;
}

void effects_triggers_action(LinkAction a, uint64_t action) {
    uint64_t now = now_ms(), link = action >= GUEST_LO && action < GUEST_HI - 16 ? LD64(action + 8) : 0;
    atomic_store(&link_at, link);
    atomic_store(&last_ms, now);
    LinkAction before = (LinkAction)atomic_exchange(&last, a);
    atomic_store(&hands_busy, false);
    if (before == LINK_ACTION_PlayerElectric || before == LINK_ACTION_PlayerIce)
        ds_trigger_hold(DS_TRIGGER_R2, DS_TRIGGER_OFF);
    if (a == LINK_ACTION_PlayerGuardSlip) atomic_store(&blow_until, now + 120);
    if (a == LINK_ACTION_PlayerGuardBreak) atomic_store(&loose_until, now + 500);
}

void effects_triggers_parry(void) { atomic_store(&parry_until, now_ms() + 60); }

// ---- R2: the bow's string

// It is there before the finger pulls: a spring over the whole travel, light at first and hard at the end, that stays
// as it is while he aims. How it feels, by hand: tools/dualsense/bow_feel.c.
static const struct { int from, to; } k_feel[BOW_COUNT] = {[BOW_SOFT] = {1, 5}, [BOW_MEDIUM] = {2, 7}, [BOW_HARD] = {3, 8}};
static BowFeel feel = BOW_MEDIUM;
void effects_triggers_bow_feel(BowFeel f) { feel = f; }

enum { NOCK_MS = 350 };

void effects_triggers_bow(void) {
    if (!ds_triggers_in_use() || now_ms() < atomic_load(&nocked_at)) return;
    LinkAction a = (LinkAction)atomic_load(&last);
    if (a == LINK_ACTION_PlayerElectric || a == LINK_ACTION_PlayerIce) return;  // (R2 is theirs)
    DsItem bow = ds_equipped_item(DS_ITEM_BOW), arrow = ds_equipped_item(DS_ITEM_ARROW);
    if (!bow.name || !arrow.name || arrow.value <= 0 || framepace_in_event()) return;  // (it goes loose by itself)
    int attack = stat_of(&bow_attack, bow.name);
    int weight = attack < 0 ? 0 : attack < 12 ? -1 : attack < 30 ? 0 : 1;  // (a light bow, a heavy one)
    ds_trigger_hold(DS_TRIGGER_R2, ds_trigger_slope(FROM_REST, k_feel[feel].from, k_feel[feel].to + weight));
}

void effects_triggers_bow_shot(void) {
    atomic_store(&nocked_at, now_ms() + NOCK_MS);
    ds_trigger_hold(DS_TRIGGER_R2, DS_TRIGGER_OFF);
}
