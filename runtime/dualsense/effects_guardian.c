// The haptic effects of a Guardian's beam (effects_guardian.h): while it aims at Link, pulses that come quicker and
// harder as the sight closes on him and the shot draws near, on the side it aims from, and a kick when it fires. The
// blast is felt as damage or as an explosion (link_actions.c, effects_explosion.c). What they feel like:
// ds_effects_table.h.
#include "effects_guardian.h"

#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#include <string.h>

#include "../hle.h"
#include "ds_effects.h"
#include "hit_side.h"

enum { SIGHT_ACTOR = 0, SIGHT_SPREAD = 0x84 };  // (1.9.0) who aims; how far the sight still wanders, 0 once it is locked
#define AT_LINK_M 3.0f    // a point this near him is him
#define SLOW_S .45        // between pulses, when it starts to aim ...
#define QUICK_S .13       // ... and when it is about to fire
#define AIM_S 4.5         // it fires some 5 s after it starts to aim, long after its sight is locked (1 to 2 s)
#define FORGET_S .5       // not seen for this long: it aims anew

static struct {
    uint64_t sight;
    float widest;       // the spread it began with
    double since, seen, next;  // seconds: since it aims, last seen, when the next pulse is due
    bool at_link;
} sights[4];
// (the game may run two Guardians on two threads; who finds it taken skips a frame, and never waits)
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;

RT_ON_RESET(effects_guardian_reset) {
    pthread_mutex_lock(&mu);
    memset(sights, 0, sizeof sights);
    pthread_mutex_unlock(&mu);
}

static bool floats(uint64_t at, float *out, int n) {
    if (at < GUEST_LO || at >= GUEST_HI - 4 * (uint64_t)n) return false;
    for (int i = 0; i < n; i++) {
        uint32_t u = LD32(at + 4 * (uint64_t)i);
        memcpy(&out[i], &u, sizeof u);
        if (!isfinite(out[i])) return false;
    }
    return true;
}

static bool aims_at_link(uint64_t target) {
    float t[3], l[3];
    if (!floats(target, t, 3) || !hit_link_position(l)) return false;
    float x = t[0] - l[0], y = t[1] - l[1], z = t[2] - l[2];
    return x * x + y * y + z * z < AT_LINK_M * AT_LINK_M;
}

static float side_of_sight(uint64_t sight) {
    float p[3];
    return hit_actor_position(LD64(sight + SIGHT_ACTOR), p) ? hit_side_of(p) : 0;
}

// The slot of a sight, or the one unused for the longest.
static int slot_of(uint64_t sight) {
    int oldest = 0;
    for (int i = 0; i < 4; i++) {
        if (sights[i].sight == sight) return i;
        if (sights[i].seen < sights[oldest].seen) oldest = i;
    }
    return oldest;
}

void rt_beam_sight(uint64_t sight, uint64_t target) {
    float spread;
    if (!floats(sight + SIGHT_SPREAD, &spread, 1) || pthread_mutex_trylock(&mu)) return;
    double now = (double)plat_now_ns() / 1e9;
    int i = slot_of(sight);
    if (sights[i].sight != sight || now - sights[i].seen > FORGET_S) {
        sights[i].sight = sight, sights[i].widest = 0, sights[i].since = sights[i].next = now;
        if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) LOG("[haptics] %.3f a beam starts to aim, spread %.2f\n", now, spread);
    }
    sights[i].seen = now;
    sights[i].widest = fmaxf(sights[i].widest, spread);
    sights[i].at_link = aims_at_link(target);
    bool due = sights[i].at_link && now >= sights[i].next;
    float locked = sights[i].widest > 0 ? 1 - fmaxf(spread, 0) / sights[i].widest : 1;  // 0 at first, 1 once locked
    float tension = .4f * locked + .6f * fminf((float)((now - sights[i].since) / AIM_S), 1);
    if (due) sights[i].next = now + SLOW_S + (QUICK_S - SLOW_S) * tension;
    pthread_mutex_unlock(&mu);
    if (due) ds_effect_play(DS_EFFECT_BEAM_AIM, .4f + .6f * tension, side_of_sight(sight));
}

void rt_beam_fire(uint64_t sight) {
    if (sight < GUEST_LO || sight >= GUEST_HI - SIGHT_SPREAD || pthread_mutex_trylock(&mu)) return;
    int i = slot_of(sight);
    double now = (double)plat_now_ns() / 1e9;
    bool known = sights[i].sight == sight && now - sights[i].seen < FORGET_S, at_link = known && sights[i].at_link;
    if (known) memset(&sights[i], 0, sizeof sights[i]);
    pthread_mutex_unlock(&mu);
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) LOG("[haptics] %.3f a beam fires%s\n", now, at_link ? " at Link" : "");
    if (at_link) ds_effect_play(DS_EFFECT_BEAM_FIRE, 1, side_of_sight(sight));
}
