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

static int plays;
static float level, leans;
void ds_effect_play(DsEffect e, float intensity, float side) {
    assert(e == DS_EFFECT_EXPLOSION && intensity > 0 && intensity <= 1);
    plays++, level = intensity, leans = side;
}

static uint64_t action[2] = {0, 0x2000};
static float where[3], link[3] = {100, 20, -30};
static bool actor_known = true, link_known = true;
bool hit_actor_position(uint64_t actor, float p[3]) { memcpy(p, where, sizeof where); return actor == 0x2000 && actor_known; }
bool hit_link_position(float p[3]) { memcpy(p, link, sizeof link); return link_known; }
float hit_side_of(const float p[3]) { return p[0] > link[0] ? .5f : p[0] < link[0] ? -.5f : 0; }

static void blow_up(float x, float y, float z) {
    where[0] = x, where[1] = y, where[2] = z;
    rt_explosion((uint64_t)(uintptr_t)action);
}

int main(void) {
    // The nearer, the stronger; all of it up close and nothing far away. It leans to its side.
    blow_up(100, 20, -30); assert(plays == 1 && level == 1 && leans == 0);
    blow_up(103, 20, -30); assert(plays == 2 && level == 1 && leans == .5f);
    blow_up(100, 20, -10); assert(plays == 3 && level < 1);
    float at_20 = level;
    blow_up(100, 60, -30); assert(plays == 4 && level < at_20);
    blow_up(51, 20, -30); assert(plays == 5 && level >= .15f && level < .2f && leans == -.5f);  // (far, but still felt)
    blow_up(160, 20, -30); assert(plays == 5);

    // No place for it, no actor, no Link: nothing, and no crash.
    actor_known = false; blow_up(100, 20, -30); actor_known = true;
    link_known = false; blow_up(100, 20, -30); link_known = true;
    action[1] = 0; blow_up(100, 20, -30);
    rt_explosion(0);
    assert(plays == 5);
    puts("effects_explosion: distance, side, and no actor or Link checks passed");
    return 0;
}
