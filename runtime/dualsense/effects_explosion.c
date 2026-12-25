// The haptic effects of explosions (effects_explosion.h). What they feel like: ds_effects_table.h.
#include "effects_explosion.h"

#include <math.h>

#include "../hle.h"
#include "ds_effects.h"
#include "hit_side.h"

enum { ACTOR = 8 };  // (1.9.0) of the action: what blows up
#define NEAR_M 4.0f  // all of it from here in
#define FAR_M 50.0f  // nothing from here on
#define FAINT .15f    // the least of it in between: the actuators barely move for less

static float force_at(float metres) {
    float x = (FAR_M - metres) / (FAR_M - NEAR_M);
    return x <= 0 ? 0 : x >= 1 ? 1 : FAINT + (1 - FAINT) * x * x;
}

void rt_explosion(uint64_t action) {
    float a[3], l[3];
    if (action < GUEST_LO || action >= GUEST_HI - 16) return;
    bool known = hit_actor_position(LD64(action + ACTOR), a) && hit_link_position(l);
    float d = known ? sqrtf((a[0] - l[0]) * (a[0] - l[0]) + (a[1] - l[1]) * (a[1] - l[1]) + (a[2] - l[2]) * (a[2] - l[2])) : 0;
    float side = known ? hit_side_of(a) : 0;
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) {
        if (known) LOG("[haptics] explosion at %.1f %.1f %.1f, %.1f m from Link, side %.2f\n", a[0], a[1], a[2], d, side);
        else LOG("[haptics] explosion somewhere unknown: no effect\n");
    }
    if (known && force_at(d) > 0) ds_effect_play(DS_EFFECT_EXPLOSION, force_at(d), side);
}
