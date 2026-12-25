// The haptic effects of finding things (runtime/dualsense/effects_items.c). make test-effects-items
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "../runtime/hle.h"
uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}
#include "../runtime/dualsense/effects_items.c"

static int plays;
static DsEffect last;
void ds_effect_play(DsEffect e, float intensity, float side) { assert(intensity == 1 && side == 0); plays++, last = e; }
static float x = 101;
static bool link_known = true;
bool hit_actor_position(uint64_t actor, float p[3]) { p[0] = x, p[1] = 20, p[2] = -30; return actor == 0x2000; }
bool hit_link_position(float p[3]) { p[0] = 100, p[1] = 20, p[2] = -30; return link_known; }

int main(void) {
    rt_chest_open(0x2000); assert(plays == 1 && last == DS_EFFECT_CHEST_OPEN);
    effects_items_got(); assert(plays == 2 && last == DS_EFFECT_PICKUP);
    x = 120; rt_chest_open(0x2000); x = 101;  // (another one, far away)
    rt_chest_open(0);
    link_known = false; rt_chest_open(0x2000);
    assert(plays == 2);
    puts("effects_items: chest, far chest, no Link and pickup checks passed");
    return 0;
}
