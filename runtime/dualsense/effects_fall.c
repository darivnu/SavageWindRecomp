// The haptic effects of free fall and teleporting (effects_fall.h). What each one feels like: ds_effects_table.h.
#include "effects_fall.h"

#include <math.h>
#include <stdatomic.h>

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

#define WARP_GAP_NS 250000000ull  // no update for this long: another teleport
#define WARP_RISE_NS 2500000000ull

// A hum that rises while he comes apart.
void rt_warp_tick(uint64_t action) {
    static _Atomic uint64_t first_ns, last_ns;
    (void)action;
    uint64_t now = plat_now_ns();
    if (now - atomic_exchange(&last_ns, now) > WARP_GAP_NS) atomic_store(&first_ns, now);
    float x = fminf((float)(now - atomic_load(&first_ns)) / (float)WARP_RISE_NS, 1);
    ds_effect_hold(DS_EFFECT_WARP, .25f + .75f * x, 0, .7f + x);
}
