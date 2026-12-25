// The effects of Link's moves and Stasis (runtime/dualsense/effects_moves.c). make test-effects-moves
#include <assert.h>
#include <stdio.h>

#include "../runtime/hle.h"
#undef LOG
#define LOG(...) ((void)0)
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (the test's own memory stands for the game's)
#define GUEST_HI UINT64_MAX
#include "../runtime/dualsense/effects_moves.c"

static DsEffect effect;
static float intensity, at_side;
static int plays;
void ds_effect_play(DsEffect e, float i, float s) {
    assert(e < DS_EFFECT_COUNT && i > 0 && i <= 1 && s >= -1 && s <= 0);
    effect = e, intensity = i, at_side = s, plays++;
}
static float tree_x;
static bool link_known = true;
bool hit_link_position(float p[3]) { p[0] = p[1] = p[2] = 0; return link_known; }
float hit_side_of(const float p[3]) { (void)p; return -.5f; }
static int act(LinkAction a) { plays = 0; effects_moves_action(a); return plays; }
static int contact(unsigned type) { plays = 0; effects_moves_contact(&(HapticContact){.type = type, .at = {tree_x, 0, 0}}); return plays; }
static int ride(int frames) { plays = 0; while (frames--) effects_moves_ride(); return plays; }

static int clicks;  // (of L2)
void effects_triggers_parry(void) { clicks++; }

int main(void) {
    assert(act(LINK_ACTION_PlayerFrontRoll) == 1 && effect == DS_EFFECT_ROLL);
    assert(act(LINK_ACTION_PlayerBackJump) == 1 && effect == DS_EFFECT_HOP);
    assert(act(LINK_ACTION_PlayerSideStep) == 1 && effect == DS_EFFECT_HOP);
    assert(act(LINK_ACTION_PlayerSlide) == 1 && effect == DS_EFFECT_SLIDE);
    assert(act(LINK_ACTION_PlayerCutAfterJust) == 1 && effect == DS_EFFECT_FLURRY);
    assert(!act(LINK_ACTION_PlayerJump) && !act(LINK_ACTION_PlayerSwimMove) && !act(LINK_ACTION_PlayerGuardJust));

    // Mounting: once per ride, only after he has been on his feet.
    assert(!ride(100));  // (a save loaded on horseback)
    assert(!act(LINK_ACTION_PlayerWait) && ride(100) == 1 && effect == DS_EFFECT_MOUNT && intensity == 1);
    assert(!ride(100));
    assert(!act(LINK_ACTION_PlayerCutNormal) && !ride(5));  // (a swing from the saddle)
    assert(act(LINK_ACTION_PlayerHorseGetOff) == 1 && effect == DS_EFFECT_MOUNT && intensity < 1);
    assert(!act(LINK_ACTION_PlayerMove) && ride(5) == 1);
    act(LINK_ACTION_PlayerMove), effects_moves_reset();
    assert(!ride(5));

    assert(contact(CONTACT_BITA_LOCK_START) == 1 && effect == DS_EFFECT_STASIS_LOCK);
    assert(contact(CONTACT_BITA_LOCK_HIT) == 1 && effect == DS_EFFECT_STASIS_HIT);
    assert(contact(CONTACT_BITA_LOCK_END) == 1 && effect == DS_EFFECT_STASIS_END);

    // A parry, on the shield's side; Daruk's Protection on both; an address that is not the game's is not read.
    static uint32_t link[0xc44 / 4 + 1];
    uint64_t at = (uint64_t)(uintptr_t)link;
    plays = 0, link[0xc40 / 4] = ~(1u << 15);
    rt_parry_hit(at); assert(clicks == 1 && plays == 1 && effect == DS_EFFECT_PARRY && at_side < 0);
    link[0xc40 / 4] = 1u << 15;
    rt_parry_hit(at); assert(clicks == 1 && plays == 2 && effect == DS_EFFECT_DARUK && at_side == 0);
    rt_parry_hit(0); assert(plays == 3 && effect == DS_EFFECT_PARRY);

    plays = 0, rt_climb_slip();
    assert(plays == 1 && effect == DS_EFFECT_SLIDE);

    // A tree: by how far it is, and nothing from an unknown place.
    tree_x = 2; assert(contact(CONTACT_TREE_SPLIT) == 1 && effect == DS_EFFECT_TREE_SPLIT && intensity == 1 && at_side < 0);
    tree_x = 15; assert(contact(CONTACT_TREE_SPLIT) == 1 && intensity > .4f && intensity < .5f);
    tree_x = 24; assert(!contact(CONTACT_TREE_SPLIT));
    tree_x = 400; assert(!contact(CONTACT_TREE_SPLIT));
    tree_x = NAN; assert(!contact(CONTACT_TREE_SPLIT));
    tree_x = 2, link_known = false; assert(!contact(CONTACT_TREE_SPLIT));

    int others = 0;
    for (unsigned t = 0; t < CONTACT_TYPE_COUNT + 5; t++) others += contact(t);
    assert(others == 3);
    puts("effects_moves: moves, mounting, trees and Stasis checks passed");
    return 0;
}
