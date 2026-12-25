// rt_link_action (runtime/dualsense/link_actions.c): names, unknown actions and the log. make test-link-actions
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/hle.h"
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (the test's own memory stands for the game's)
#define GUEST_HI UINT64_MAX

static char last[256];
static int logs;
static void test_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(last, sizeof last, fmt, ap);
    va_end(ap);
    logs++;
}
#undef LOG
#define LOG(...) test_log(__VA_ARGS__)
#include "../runtime/dualsense/link_actions.c"
static DsEffect played = DS_EFFECT_COUNT;
static float force, at_side;
void ds_effect_play(DsEffect e, float intensity, float side) { played = e; force = intensity; at_side = side; }
uint64_t plat_now_ns(void) { return 1500000000ull; }

static _Alignas(8) unsigned char link[0x2100];
static float attacker = NAN;  // (hit_side.c: NAN, nobody known)
float hit_attacker_side(uint64_t at, float unknown) { assert(at == (uint64_t)(uintptr_t)link); return isnan(attacker) ? unknown : attacker; }

static LinkAction told = LINK_ACTION_COUNT;
void ds_weapon_action(LinkAction a) { told = a; }
static LinkAction trigger_told = LINK_ACTION_COUNT;
void effects_triggers_action(LinkAction a, uint64_t action) { (void)action; trigger_told = a; }
void effects_movement_action(LinkAction a) { assert(a == told); }
void effects_moves_action(LinkAction a) { assert(a == told); }
void effects_champions_action(LinkAction a) { assert(a == told); }

int main(void) {
#ifdef _WIN32
    _putenv_s("SAVAGEWIND_LINK_ACTIONS", "1");
#else
    setenv("SAVAGEWIND_LINK_ACTIONS", "1", 1);
#endif
    for (int i = 0; i < LINK_ACTION_COUNT; i++) {
        for (int j = 0; j < i; j++) assert(k_actions[i].crc != k_actions[j].crc);
        assert(find(k_actions[i].crc) == (LinkAction)i);
    }
    assert(!strcmp(link_action_name(LINK_ACTION_PlayerJump), "PlayerJump"));
    assert(!strcmp(link_action_name(LINK_ACTION_COUNT), "?") && !strcmp(link_action_name((LinkAction)-1), "?"));
    // (an action that is no guest object is not read: 0 would crash)
    rt_link_action(k_actions[LINK_ACTION_PlayerLargeDamage].crc, 0);
    assert(logs == 1 && !strcmp(last, "[link_action] 1.500 PlayerLargeDamage\n"));
    assert(told == LINK_ACTION_PlayerLargeDamage && trigger_told == told);
    rt_link_action(0x12345678, 0);
    assert(logs == 1);
    assert(played == DS_EFFECT_DAMAGE_HEAVY && force == 1 && at_side == 0);

    played = DS_EFFECT_COUNT;
    rt_link_action(k_actions[LINK_ACTION_PlayerGuardJust].crc, 0);  // (the gesture: it starts with nothing to parry too)
    rt_link_action(k_actions[LINK_ACTION_PlayerJump].crc, 0);
    assert(played == DS_EFFECT_COUNT);
    rt_link_action(k_actions[LINK_ACTION_PlayerGuardSlip].crc, 0);
    assert(played == DS_EFFECT_GUARD_HIT && at_side < 0);
    rt_link_action(k_actions[LINK_ACTION_PlayerGuardBreak].crc, 0);
    assert(played == DS_EFFECT_GUARD_BREAK && at_side < 0);
    // A fall whose actor is no guest object still plays, at full force, without reading it.
    static uint64_t action[2] = {0, 0x10};
    rt_link_action(k_actions[LINK_ACTION_PlayerLandDamage].crc, (uint64_t)(uintptr_t)action);
    assert(played == DS_EFFECT_FALL_DAMAGE && force == 1);
    // A higher fall lands harder. The game's own copies of the highest point (+0x860, +0x20d0) are already down at the
    // ground: the drop is from where the fall started.
    action[1] = (uint64_t)(uintptr_t)link;
    static const struct { float drop, force; } falls[] = {{10, .6f}, {20, .6f}, {35, .8f}, {50, 1}, {200, 1}, {35, .8f}};
    for (size_t i = 0; i < sizeof falls / sizeof *falls; i++) {
        float ground = 260, top = ground + falls[i].drop;
        memcpy(link + 0x860, &ground, 4);
        memcpy(link + 0x20d0, &ground, 4);
        memcpy(link + 0x1774, &top, 4);
        rt_link_action(k_actions[LINK_ACTION_PlayerFall].crc, (uint64_t)(uintptr_t)action);
        memcpy(link + 0x1774, &ground, 4);
        rt_link_action(k_actions[LINK_ACTION_PlayerLandDamage].crc, (uint64_t)(uintptr_t)action);
        assert(fabsf(force - falls[i].force) < .001f);
    }
    // Blows lean to the side they come from; what is not a blow doesn't.
    attacker = .5f;
    static const struct { LinkAction a; float side; } blows[] = {
        {LINK_ACTION_PlayerDamage, .5f}, {LINK_ACTION_PlayerSquatDamage, .5f}, {LINK_ACTION_PlayerMiddleDamage, .5f},
        {LINK_ACTION_PlayerLargeDamage, .5f}, {LINK_ACTION_PlayerLaunch, .5f}, {LINK_ACTION_PlayerGuardSlip, .5f},
        {LINK_ACTION_PlayerGuardBreak, .5f}, {LINK_ACTION_PlayerElectric, 0}, {LINK_ACTION_PlayerLandDamage, 0},
    };
    for (size_t i = 0; i < sizeof blows / sizeof *blows; i++) {
        at_side = 9;
        rt_link_action(k_actions[blows[i].a].crc, (uint64_t)(uintptr_t)action);
        assert(at_side == blows[i].side);
    }
    attacker = NAN;
    rt_link_action(k_actions[LINK_ACTION_PlayerGuardSlip].crc, (uint64_t)(uintptr_t)action);
    assert(at_side < 0);
    puts("link_actions: names, unknown actions, log and combat effects checks passed");
    return 0;
}
