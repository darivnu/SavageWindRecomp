// The effects of Link's movement (runtime/dualsense/effects_movement.c): which one follows each contact, how strong and
// on which side. make test-effects-movement
#include <assert.h>
#include <stdio.h>

#include "../runtime/hle.h"
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (the test's own memory stands for the game's)
#define GUEST_HI UINT64_MAX
#include "../runtime/dualsense/effects_movement.c"

static uint64_t now_ns = 10000000000ull;
uint64_t plat_now_ns(void) { return now_ns; }
static int holds;
static DsEffect held[DS_EFFECT_COUNT];
static float hold_i, hold_p;
void ds_effect_hold(DsEffect e, float i, float s, float p) {
    assert(e < DS_EFFECT_COUNT && holds < DS_EFFECT_COUNT && i > 0 && i <= 1 && s == 0 && p >= .5f && p <= 2);
    held[holds++] = e, hold_i = i, hold_p = p;
}

static DsEffect effect[4];
static float intensity[4], side[4];
static int plays, rides;
void effects_moves_ride(void) { rides++; }
static int busy;
void effects_triggers_hands_busy(void) { busy++; }
void ds_effect_play(DsEffect e, float i, float s) {
    assert(plays < 4 && e < DS_EFFECT_COUNT && i > 0 && i <= 1 && s >= -1 && s <= 1);
    effect[plays] = e, intensity[plays] = i, side[plays++] = s;
}
static void send(HapticContact k) { plays = 0; effects_movement_contact(&k); }
#define STEP(m, v, l) ((HapticContact){.type = CONTACT_PLAYER_STEP, .limb = l, .material_b = m, .speed = v})
#define LAND(p) ((HapticContact){.type = CONTACT_PLAYER_LAND, .limb = 0x18, .material_b = MATERIAL_WOOD, .land_power = p})
static void land(float power) { now_ns += 1000000000; send(LAND(power)); }

#define AT(p) ((uint64_t)(uintptr_t)(p))
static void put(void *base, unsigned at, float v) { memcpy((char *)base + at, &v, 4); }

static _Alignas(8) unsigned char swimmer[LINK_CONTROLLER + 8], pad[CONTROLLER_STICK + 8];
static int strokes(int frames, float push) {
    uint64_t action[2] = {0, AT(swimmer)};
    put(pad, CONTROLLER_STICK, 0), put(pad, CONTROLLER_STICK + 4, push);
    int n = 0;
    for (int i = 0; i < frames; i++) { now_ns += 16666667; plays = 0; rt_swim_tick(AT(action)); n += plays; }
    return n;
}

static void swimming(void) {
    memcpy(swimmer + LINK_CONTROLLER, &(uint64_t){AT(pad)}, 8);
    now_ns += SWIM_NS + 1;
    assert(strokes(35, 1) == 0 && strokes(10, 1) == 1 && effect[0] < DS_EFFECT_COUNT);  // (the first pull at .67 s)
    assert(strokes(600, 1) == 9);  // (10 s: one every 1.11 s)
    now_ns += SWIM_NS + 1;
    assert(strokes(600, .6f) == 5);  // (one every 1.85 s, the first at 1.1 s)
    assert(strokes(600, 0) == 0 && strokes(60, NAN) == 0);
    rt_swim_tick(0);

    plays = 0;
    effects_movement_action(LINK_ACTION_PlayerFall), effects_movement_action(LINK_ACTION_PlayerSwimWait);
    assert(plays == 1 && effect[0] == DS_EFFECT_WATER_SPLASH);
    effects_movement_action(LINK_ACTION_PlayerSwimMove); assert(plays == 1);  // (already in the water)
    effects_movement_action(LINK_ACTION_PlayerSwimDash); assert(plays == 2 && effect[1] == DS_EFFECT_SWIM_DASH);
    effects_movement_action(LINK_ACTION_PlayerMove), effects_movement_action(LINK_ACTION_PlayerSwimWait);
    assert(plays == 2);  // (he walked in)
}

static void surfing(void) {
    static _Alignas(8) unsigned char link[ACTOR_VELOCITY + 12];
    uint64_t action[2] = {0, AT(link)};
    HapticContact k = {.type = CONTACT_DEFAULT, .material_a = MATERIAL_SNOW, .material_b = MATERIAL_SURFING, .land_power = 12};
    put(link, ACTOR_VELOCITY, .3f);
    now_ns += 1000000000, holds = 0;
    for (int i = 0; i < 6; i++) { now_ns += 100000000; rt_surf_tick(AT(action)); }
    assert(!holds);  // (in the air)
    send(k); assert(plays == 1 && effect[0] == DS_EFFECT_LAND);
    now_ns += 200000000;
    send(k); assert(!plays);
    rt_surf_tick(AT(action)); assert(holds == 1 && held[0] == DS_EFFECT_SLIDE_SOFT);
    float i0 = hold_i;
    put(link, ACTOR_VELOCITY, .7f);
    k.material_a = MATERIAL_GRASS, send(k), rt_surf_tick(AT(action));
    assert(holds == 2 && held[1] == DS_EFFECT_SLIDE_GRASS && hold_i > i0);
    put(link, ACTOR_VELOCITY, 0), rt_surf_tick(AT(action)); assert(holds == 2);  // (standing still)
    put(link, ACTOR_VELOCITY, NAN), rt_surf_tick(AT(action)), rt_surf_tick(0); assert(holds == 2);
    // A menu: no updates and no contacts for a while, and no landing when it closes, whichever comes first.
    now_ns += 5000000000, send(k); assert(!plays);
    rt_surf_tick(AT(action)), now_ns += 200000000, send(k); assert(!plays);
    now_ns += 5000000000, rt_surf_tick(AT(action)), send(k); assert(!plays);
    k.material_b = MATERIAL_STONE, now_ns += 1000000000; send(k); assert(!plays);  // (not the shield)
}

static void cycling(void) {
    static _Alignas(8) unsigned char cycle_at[CYCLE_SPEED + 8], wheel[2][WHEEL_ON_GROUND + 1];
    uint64_t action[2] = {0, AT(cycle_at)};
    for (int i = 0; i < 2; i++) memcpy(cycle_at + CYCLE_WHEELS + 8 * i, &(uint64_t){AT(wheel[i])}, 8), wheel[i][WHEEL_ON_GROUND] = 1;
    HapticContact k = {.type = CONTACT_DEFAULT, .material_a = MATERIAL_STONE, .material_b = CYCLE_TYRE, .actor_at = AT(cycle_at)};
    now_ns += RIDE_NS + 1, plays = holds = 0;
    rt_cycle_tick(AT(action));
    assert(holds == 1 && held[0] == DS_EFFECT_CYCLE_ENGINE && !plays && rides == 1 && busy == 2);
    float idle = hold_i, low = hold_p;
    put(cycle_at, CYCLE_THROTTLE, 1), put(cycle_at, CYCLE_SPEED, 16), rt_cycle_tick(AT(action));
    assert(holds == 2 && hold_i > 2 * idle && hold_p > low);
    effects_movement_other(&k), rt_cycle_tick(AT(action));
    assert(holds == 4 && held[3] == DS_EFFECT_SLIDE_HARD && !plays);
    wheel[0][WHEEL_ON_GROUND] = wheel[1][WHEEL_ON_GROUND] = 0;
    for (int i = 0; i < 8; i++) { holds = 0, now_ns += 100000000; rt_cycle_tick(AT(action)); assert(holds == 1 && !plays); }
    wheel[1][WHEEL_ON_GROUND] = 1, rt_cycle_tick(AT(action)); assert(plays == 1 && effect[0] == DS_EFFECT_LAND);
    k.actor_at++, now_ns += GROUND_NS + 1, holds = 0;
    effects_movement_other(&k), rt_cycle_tick(AT(action)); assert(holds == 1);  // (another cycle's wheels)
    put(cycle_at, CYCLE_SPEED, NAN), holds = 0, rt_cycle_tick(AT(action)), rt_cycle_tick(0); assert(!holds);
    effects_movement_reset();
    put(cycle_at, CYCLE_SPEED, 16), k.actor_at = AT(cycle_at), now_ns += GROUND_NS + 1;
    effects_movement_other(&k); assert(!on_ground(&cycle_ground));  // (a reboot forgets the cycle)
}

int main(void) {
    send(STEP(MATERIAL_STONE, .05f, CONTACT_FOOT_L));
    assert(plays == 1 && effect[0] == DS_EFFECT_STEP_STONE && side[0] < 0);
    float walk = intensity[0];
    send(STEP(MATERIAL_STONE, .19f, CONTACT_FOOT_R));
    assert(side[0] > 0 && intensity[0] > walk * 1.8f && intensity[0] < .8f);
    assert(side[0] < .5f);  // (both sides: it only leans to the foot's)
    float run = intensity[0];
    send(STEP(MATERIAL_STONE, 9, CONTACT_FOOT_R)); assert(intensity[0] > run && intensity[0] < 1);
    send(STEP(MATERIAL_HEAVY_SNOW, .1f, CONTACT_FOOT_L)); assert(effect[0] == DS_EFFECT_STEP_SAND);
    for (unsigned m = 0; m < 64; m++) { send(STEP(m, .1f, CONTACT_FOOT_L)); assert(plays == 1); }  // (every material)

    land(4); float hop = intensity[0];
    assert(plays == 2 && effect[0] == DS_EFFECT_LAND && effect[1] == DS_EFFECT_STEP_WOOD && !side[0]);
    float last = hop;
    for (float p = 5; p < 100; p *= 1.3f) { land(p); assert(intensity[0] >= last && intensity[0] < last + .15f); last = intensity[0]; }
    land(100); assert(intensity[0] == 1);
    land(1e9f); assert(intensity[0] == 1);
    land(NAN); assert(intensity[0] == .3f);
    // One foot on wood and the other on grass, at once: one landing, on the first one's ground.
    land(4); assert(plays == 2 && effect[1] == DS_EFFECT_STEP_WOOD);
    HapticContact other = LAND(4);
    other.material_b = MATERIAL_GRASS;
    send(other); assert(plays == 0);
    now_ns += 1000000000; send(other); assert(plays == 2 && effect[1] == DS_EFFECT_STEP_GRASS);

    send((HapticContact){.type = CONTACT_PLAYER_CLIMB, .limb = CONTACT_HAND_L, .climb = 2});
    assert(plays == 1 && effect[0] == DS_EFFECT_CLIMB && side[0] < 0 && busy == 1);
    send((HapticContact){.type = CONTACT_PLAYER_LADDER_STEP, .limb = CONTACT_FOOT_R, .material_b = MATERIAL_WOOD});
    assert(plays == 1 && effect[0] == DS_EFFECT_STEP_WOOD && side[0] > 0);
    send((HapticContact){.type = CONTACT_NORMAL_HIT, .material_b = MATERIAL_STONE}); assert(!plays);  // (not ours)
    send((HapticContact){.type = CONTACT_NPC_STEP}); assert(!plays);

    // The hooves: only the ridden horse's, and only while its update runs.
    static uint64_t horse[2], ride[2], stray[2];
    ride[1] = (uint64_t)(uintptr_t)horse;
    HapticContact hoof = {.type = CONTACT_HORSE_STEP, .limb = 0x12, .material_b = MATERIAL_STONE, .speed = .1f, .actor_at = ride[1]};
    plays = 0; effects_movement_other(&hoof); assert(!plays);  // (nobody rides)
    effects_movement_ride((uint64_t)(uintptr_t)ride);
    effects_movement_other(&hoof); assert(plays == 1 && effect[0] == DS_EFFECT_HOOF_HARD);
    float trot = intensity[0];
    hoof.speed = .4f, hoof.material_b = MATERIAL_GRASS;
    plays = 0; effects_movement_other(&hoof); assert(effect[0] == DS_EFFECT_HOOF_SOFT && intensity[0] > trot);
    hoof.actor_at = (uint64_t)(uintptr_t)stray;
    plays = 0; effects_movement_other(&hoof); assert(!plays);  // (another horse)
    hoof.actor_at = ride[1], hoof.type = CONTACT_NPC_STEP;
    effects_movement_other(&hoof); assert(!plays);
    hoof.type = CONTACT_HORSE_STEP, now_ns += RIDE_NS + 1;
    effects_movement_other(&hoof); assert(!plays);  // (he got off)
    effects_movement_ride(0);

    // The paraglider: one opening per glide, and the wind every frame, stronger and higher with the speed.
    static _Alignas(8) unsigned char link[ACTOR_VELOCITY + 12];
    uint64_t glide[2] = {0, (uint64_t)(uintptr_t)link};
    float slow[3] = {.1f, 0, 0}, fast[3] = {.3f, -.3f, 0}, nan[3] = {NAN, 0, 0};
    memcpy(link + ACTOR_VELOCITY, slow, 12);
    for (int i = 0; i < 30; i++) { now_ns += 16666667; rt_glide_tick((uint64_t)(uintptr_t)glide); }
    assert(plays == 1 && effect[0] == DS_EFFECT_GLIDE_OPEN && holds == 30 && held[0] == DS_EFFECT_GLIDE_WIND);
    float i0 = hold_i, p0 = hold_p;
    memcpy(link + ACTOR_VELOCITY, fast, 12);
    rt_glide_tick((uint64_t)(uintptr_t)glide); assert(plays == 1 && hold_i > i0 && hold_p > p0);
    now_ns += GLIDE_NS + 1;
    rt_glide_tick((uint64_t)(uintptr_t)glide); assert(plays == 2);
    memcpy(link + ACTOR_VELOCITY, nan, 12); holds = 0;
    rt_glide_tick((uint64_t)(uintptr_t)glide); rt_glide_tick(0); assert(!holds);
    swimming();
    surfing();
    cycling();
    puts("effects_movement: steps, landing, climbing, hooves, paraglider, swimming, surfing and Master Cycle checks passed");
    return 0;
}
