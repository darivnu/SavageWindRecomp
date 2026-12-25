// The effects of Link's moves, Stasis and trees (runtime/dualsense/effects_moves.c). make test-effects-moves
#include <assert.h>
#include <stdio.h>

#include "../runtime/dualsense/effects_moves.c"

static DsEffect effect;
static float intensity;
static int plays;
void ds_effect_play(DsEffect e, float i, float s) {
    assert(e < DS_EFFECT_COUNT && i > 0 && i <= 1 && s == 0);
    effect = e, intensity = i, plays++;
}
static int act(LinkAction a) { plays = 0; effects_moves_action(a); return plays; }
static int contact(unsigned type) { plays = 0; effects_moves_contact(&(HapticContact){.type = type}); return plays; }
static int ride(int frames) { plays = 0; while (frames--) effects_moves_ride(); return plays; }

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
    assert(contact(CONTACT_TREE_SPLIT) == 1 && effect == DS_EFFECT_TREE_SPLIT);
    int others = 0;
    for (unsigned t = 0; t < CONTACT_TYPE_COUNT + 5; t++) others += contact(t);
    assert(others == 4);
    puts("effects_moves: moves, mounting, Stasis and trees checks passed");
    return 0;
}
