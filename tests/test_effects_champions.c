// The haptic effects of the Champions' abilities (runtime/dualsense/effects_champions.c). make test-effects-champions
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "../runtime/hle.h"
uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}
#include "../runtime/dualsense/effects_champions.c"

static int plays;
static DsEffect last;
void ds_effect_play(DsEffect e, float intensity, float side) { assert(intensity == 1 && side == 0); plays++, last = e; }

int main(void) {
    for (int a = 0; a < LINK_ACTION_COUNT; a++) effects_champions_action((LinkAction)a);
    assert(plays == 2);  // (the gale's two, and none of the others)
    effects_champions_action(LINK_ACTION_PlayerSuperJumpCharge); assert(last == DS_EFFECT_GALE_CHARGE);
    effects_champions_action(LINK_ACTION_PlayerSuperJump); assert(last == DS_EFFECT_GALE_JUMP);
    rt_urbosa_fury(); assert(last == DS_EFFECT_FURY);
    rt_mipha_grace(); assert(last == DS_EFFECT_GRACE && plays == 6);
    puts("effects_champions: gale, fury and grace checks passed");
    return 0;
}
