// The haptic effects of explosions (runtime/dualsense/effects_explosion.c) on made-up objects. make test-effects-explosion
#undef NDEBUG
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
uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}
#include "../runtime/dualsense/effects_explosion.c"

GameSites g_site;
static int plays;
static float level;
void ds_effect_play(DsEffect e, float intensity, float side) {
    assert(e == DS_EFFECT_EXPLOSION && intensity > 0 && intensity <= 1 && side == 0);
    plays++, level = intensity;
}

static _Alignas(8) unsigned char actor[0x400], player[0x100];
static uint64_t action[2], player_global;

static float *matrix(void) { return (float *)(void *)(actor + ACTOR_MATRIX); }
static void place(float x, float y, float z) {
    const float m[12] = {0, 0, 1, x, 0, 1, 0, y, -1, 0, 0, z};  // (turned a quarter round)
    memcpy(matrix(), m, sizeof m);
}
static void blow_up(void) { rt_explosion((uint64_t)(uintptr_t)action); }

int main(void) {
    action[1] = (uint64_t)(uintptr_t)actor;
    player_global = (uint64_t)(uintptr_t)player;
    g_site.player_info = (uint64_t)(uintptr_t)&player_global;
    const float link[3] = {100, 20, -30};
    memcpy(player + PLAYER_POSITION, link, sizeof link);

    // The nearer, the stronger; all of it up close and nothing far away.
    place(100, 20, -30); blow_up(); assert(plays == 1 && level == 1);
    place(103, 20, -30); blow_up(); assert(plays == 2 && level == 1);
    place(100, 20, -10); blow_up(); assert(plays == 3 && level < 1);
    float at_20 = level;
    place(100, 60, -30); blow_up(); assert(plays == 4 && level < at_20);
    place(149, 20, -30); blow_up(); assert(plays == 5 && level >= .15f && level < .2f);  // (far, but still felt)
    plays = 4;
    place(160, 20, -30); blow_up(); assert(plays == 4);

    // What is not an actor's matrix, no actor, no Link: nothing, and no crash.
    place(100, 20, -30); matrix()[2] = 7; blow_up();
    place(NAN, 20, -30); blow_up();
    memset(matrix(), 0, 48); blow_up();
    place(100, 20, -30);
    action[1] = 0; blow_up();
    action[1] = (uint64_t)(uintptr_t)actor;
    rt_explosion(0);
    memset(player, 0, sizeof player); blow_up();
    player_global = 0; blow_up();
    g_site.player_info = 0; blow_up();
    assert(plays == 4);
    puts("effects_explosion: distance, bad objects and no Link checks passed");
    return 0;
}
