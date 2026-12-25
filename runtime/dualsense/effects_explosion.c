// The haptic effects of explosions (effects_explosion.h). What they feel like: ds_effects_table.h.
#include "effects_explosion.h"

#include <math.h>
#include <string.h>

#include "../game_sites.h"
#include "../hle.h"
#include "ds_effects.h"

enum { ACTOR = 8, ACTOR_MATRIX = 0x398 };  // (1.9.0) the actor's 3x4 matrix, row by row; the last column: where it is
enum { PLAYER_POSITION = 0x88 };           // PlayerInfo: Link's x, y, z
#define NEAR_M 4.0f  // all of it from here in
#define FAR_M 50.0f  // nothing from here on
#define FAINT .15f    // the least of it in between: the actuators barely move for less

static bool floats(uint64_t at, float *out, int n) {
    if (at < GUEST_LO || at >= GUEST_HI - 4 * (uint64_t)n) return false;
    for (int i = 0; i < n; i++) {
        uint32_t u = LD32(at + 4 * (uint64_t)i);
        memcpy(&out[i], &u, sizeof u);
        if (!isfinite(out[i])) return false;
    }
    return true;
}

// A place in the world, only from what is a rotation and a translation: anything else is not an actor's matrix.
static bool actor_position(uint64_t actor, float p[3]) {
    float m[12];
    if (actor < GUEST_LO || actor >= GUEST_HI || !floats(actor + ACTOR_MATRIX, m, 12)) return false;
    for (int r = 0; r < 3; r++) {
        float n = m[4 * r] * m[4 * r] + m[4 * r + 1] * m[4 * r + 1] + m[4 * r + 2] * m[4 * r + 2];
        if (fabsf(n - 1) > .05f) return false;
        p[r] = m[4 * r + 3];
    }
    return true;
}

static bool link_position(float p[3]) {
    if (!g_site.player_info) return false;
    uint64_t info = LD64(g_site.player_info);
    return info && floats(info + PLAYER_POSITION, p, 3) && (p[0] != 0 || p[1] != 0 || p[2] != 0);
}

static float force_at(float metres) {
    float x = (FAR_M - metres) / (FAR_M - NEAR_M);
    return x <= 0 ? 0 : x >= 1 ? 1 : FAINT + (1 - FAINT) * x * x;
}

void rt_explosion(uint64_t action) {
    float a[3], l[3];
    if (action < GUEST_LO || action >= GUEST_HI - 16) return;
    bool known = actor_position(LD64(action + ACTOR), a) && link_position(l);
    float d = known ? sqrtf((a[0] - l[0]) * (a[0] - l[0]) + (a[1] - l[1]) * (a[1] - l[1]) + (a[2] - l[2]) * (a[2] - l[2])) : 0;
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) {
        if (known) LOG("[haptics] explosion at %.1f %.1f %.1f, %.1f m from Link\n", a[0], a[1], a[2], d);
        else LOG("[haptics] explosion somewhere unknown: no effect\n");
    }
    if (known && force_at(d) > 0) ds_effect_play(DS_EFFECT_EXPLOSION, force_at(d), 0);
}
