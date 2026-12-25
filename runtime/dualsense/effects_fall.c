// The haptic wind of free fall (effects_fall.h). What it feels like: ds_effects_table.h.
#include "effects_fall.h"

#include <math.h>

#include "../hle.h"
#include "ds_effects.h"

enum { ACTOR_VELOCITY_Y = 0x404 };  // metres per frame at 30 fps (effects_movement.c ACTOR_VELOCITY)
#define WIND_FROM .4f               // no wind below 12 m/s, some 4 m down: a hop or a ledge is silent
#define WIND_FULL 1.3f

// The wind grows with the speed. The paraglider is another action: once it opens this one no longer runs, and its own
// wind takes over (effects_movement.c rt_glide_tick).
void rt_fall_tick(uint64_t action) {
    if (action < GUEST_LO || action >= GUEST_HI - 16) return;
    uint64_t link = LD64(action + 8);
    if (link < GUEST_LO || link >= GUEST_HI - ACTOR_VELOCITY_Y - 4) return;
    union { uint32_t u; float f; } vy = {.u = LD32(link + ACTOR_VELOCITY_Y)};
    float down = -vy.f;
    if (!isfinite(down) || down < WIND_FROM) return;
    float x = fminf((down - WIND_FROM) / (WIND_FULL - WIND_FROM), 1);
    ds_effect_hold(DS_EFFECT_FALL_WIND, .15f + .85f * x, 0, .7f + .9f * x);
}
