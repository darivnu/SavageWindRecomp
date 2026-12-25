// The effects of Link's movement (runtime/dualsense/effects_movement.c): which one follows each contact, how strong and
// on which side. make test-effects-movement
#include <assert.h>
#include <stdio.h>

#include "../runtime/dualsense/effects_movement.c"

static DsEffect effect[4];
static float intensity[4], side[4];
static int plays;
void ds_effect_play(DsEffect e, float i, float s) {
    assert(plays < 4 && e < DS_EFFECT_COUNT && i > 0 && i <= 1 && s >= -1 && s <= 1);
    effect[plays] = e, intensity[plays] = i, side[plays++] = s;
}
static void send(HapticContact k) { plays = 0; effects_movement_contact(&k); }
#define STEP(m, v, l) ((HapticContact){.type = CONTACT_PLAYER_STEP, .limb = l, .material_b = m, .speed = v})
#define LAND(p) ((HapticContact){.type = CONTACT_PLAYER_LAND, .limb = 0x18, .material_b = MATERIAL_WOOD, .land_power = p})

int main(void) {
    send(STEP(MATERIAL_STONE, .05f, CONTACT_FOOT_L));
    assert(plays == 1 && effect[0] == DS_EFFECT_STEP_STONE && side[0] < 0);
    float walk = intensity[0];
    send(STEP(MATERIAL_STONE, .19f, CONTACT_FOOT_R));
    assert(side[0] > 0 && intensity[0] > walk * 2 && intensity[0] < 1);
    send(STEP(MATERIAL_STONE, 9, CONTACT_FOOT_R)); assert(intensity[0] == 1);
    send(STEP(MATERIAL_HEAVY_SNOW, .1f, CONTACT_FOOT_L)); assert(effect[0] == DS_EFFECT_STEP_SAND);
    for (unsigned m = 0; m < 64; m++) { send(STEP(m, .1f, CONTACT_FOOT_L)); assert(plays == 1); }  // (every material)

    send(LAND(4)); float hop = intensity[0];
    assert(plays == 2 && effect[0] == DS_EFFECT_LAND && effect[1] == DS_EFFECT_STEP_WOOD && !side[0]);
    float last = hop;
    for (float p = 5; p < 100; p *= 1.3f) { send(LAND(p)); assert(intensity[0] >= last && intensity[0] < last + .15f); last = intensity[0]; }
    send(LAND(100)); assert(intensity[0] == 1);
    send(LAND(1e9f)); assert(intensity[0] == 1);
    send(LAND(NAN)); assert(intensity[0] == .3f);

    send((HapticContact){.type = CONTACT_PLAYER_CLIMB, .limb = CONTACT_HAND_L, .climb = 2});
    assert(plays == 1 && effect[0] == DS_EFFECT_CLIMB && side[0] < 0);
    send((HapticContact){.type = CONTACT_PLAYER_LADDER_STEP, .limb = CONTACT_FOOT_R, .material_b = MATERIAL_WOOD});
    assert(plays == 1 && effect[0] == DS_EFFECT_STEP_WOOD && side[0] > 0);
    send((HapticContact){.type = CONTACT_NORMAL_HIT, .material_b = MATERIAL_STONE}); assert(!plays);  // (not ours)
    send((HapticContact){.type = CONTACT_NPC_STEP}); assert(!plays);
    puts("effects_movement: steps, materials, landing and climbing checks passed");
    return 0;
}
