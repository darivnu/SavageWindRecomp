// The heartbeat of low life and stamina (runtime/dualsense/effects_heartbeat.c). make test-effects-heartbeat
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../runtime/hle.h"
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (the test's own memory stands for the game's)
#define GUEST_HI UINT64_MAX
#include "../runtime/dualsense/effects_heartbeat.c"

static double clock_s = 100;
uint64_t plat_now_ns(void) { return (uint64_t)(clock_s * 1e9); }
static bool paused, event;
bool framepace_paused(void) { return paused; }
bool framepace_in_event(void) { return event; }

static int thumps;
static float strongest;
void ds_effect_play(DsEffect e, float intensity, float side) {
    assert(e == DS_EFFECT_HEARTBEAT && intensity > 0 && intensity <= 1 && side == 0);
    thumps++;
    strongest = fmaxf(strongest, intensity);
}

static _Alignas(8) unsigned char info[0x100];
static int life = 12;
static float stamina = 1000;
static int play(double seconds) {  // thumps in that long, at 60 fps
    memcpy(info + STAMINA, &stamina, sizeof stamina);
    thumps = 0, strongest = 0;
    for (int i = 0; i < seconds * 60; i++, clock_s += 1.0 / 60) effects_heartbeat_frame(life, 12, (uint64_t)(uintptr_t)info);
    return thumps;
}

int main(void) {
    assert(play(5) == 0);
    life = 5; assert(play(5) == 0);

    // The last heart: pairs of thumps, quicker the less is left, softer after a while; none once he recovers or dies.
    life = 4; int slow = play(10); assert(slow >= 10 && slow <= 14 && strongest == 1);
    play(5); int calm = play(10); assert(calm < slow && strongest < 1);
    life = 1; int quick = play(10); assert(quick > slow && strongest == 1);
    life = 5; assert(play(5) == 0);
    life = 0; assert(play(5) == 0);
    life = 12;

    // Stamina: on below 200, off only over 350.
    stamina = 250; assert(play(3) == 0);
    stamina = 150; assert(play(5) >= 8 && strongest < 1);
    stamina = 300; assert(play(3) > 0);
    stamina = 400; assert(play(3) == 0);
    stamina = 0; assert(play(3) > 0);
    stamina = NAN; assert(play(3) == 0);
    stamina = 1000;

    // Nothing in menus and cutscenes, nor right after.
    life = 2; assert(play(3) > 0);
    paused = true; assert(play(5) == 0);
    paused = false; assert(play(.3) == 0 && play(3) > 0);
    event = true; assert(play(5) == 0);
    event = false; assert(play(3) > 0);
    clock_s += 10; assert(play(.3) == 0);  // (no frames meanwhile)

    // No PlayerInfo: life alone.
    life = 12; effects_heartbeat_frame(life, 12, 0);
    puts("effects_heartbeat: life, stamina, calming down, menus and events checks passed");
    return 0;
}
