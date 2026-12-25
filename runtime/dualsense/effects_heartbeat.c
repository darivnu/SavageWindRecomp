// The heartbeat of low life and low stamina (effects_heartbeat.h). What it feels like: ds_effects_table.h.
//
// It is there to be noticed, not to nag: two soft thumps far apart, and after a while they get weaker and rarer until
// something changes. It stops by itself in menus and cutscenes, and as soon as Link recovers.
#include "effects_heartbeat.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../hle.h"
#include "ds_effects.h"

extern bool framepace_paused(void), framepace_in_event(void);  // runtime/hle/framepace.c

enum { STAMINA = 0xa4 };         // (1.9.0) of PlayerInfo: a float, 1000 for each wheel
#define LOW_LIFE 4               // quarter hearts: the last heart
#define LOW_STAMINA 200.0f       // a fifth of the first wheel ...
#define STAMINA_BACK 350.0f      // ... until it is well over it again: running at the limit must not switch it on and off
#define THUMP_GAP_S .16          // between the two thumps of a beat
#define CALM_AFTER_S 12.0        // from here on it calms down
#define LOST_S .5                // no frames for this long (a menu, a loading screen): it starts over

typedef enum { NONE, LIFE, STAMINA_OUT } Cause;
static struct {
    Cause cause;
    int life;
    double seen, since, next;  // seconds: the last frame, when the cause began, when the next thump is due
    bool second;               // the next thump is the second one of the beat
} beat;

RT_ON_RESET(effects_heartbeat_reset) { memset(&beat, 0, sizeof beat); }

static float stamina_of(uint64_t info) {
    if (info < GUEST_LO || info >= GUEST_HI - STAMINA - 4) return INFINITY;
    uint32_t u = LD32(info + STAMINA);
    float f;
    memcpy(&f, &u, sizeof f);
    return f >= 0 ? f : INFINITY;  // (NaN too)
}

static Cause cause_of(int life, int full_life, float stamina) {
    if (stamina < (beat.cause == STAMINA_OUT ? STAMINA_BACK : LOW_STAMINA)) return STAMINA_OUT;  // (the one that is brief)
    return life > 0 && life <= LOW_LIFE && life < full_life ? LIFE : NONE;
}

void effects_heartbeat_frame(int life, int full_life, unsigned long long player_info) {
    double now = (double)plat_now_ns() / 1e9;
    bool lost = now - beat.seen > LOST_S;
    beat.seen = now;
    Cause cause = framepace_paused() || framepace_in_event() ? NONE : cause_of(life, full_life, stamina_of(player_info));
    if (lost || cause != beat.cause || (cause == LIFE && life != beat.life)) {
        beat.cause = cause, beat.life = life, beat.second = false;
        beat.since = now, beat.next = now + .4;  // (clear of the blow that brought it here)
    }
    if (cause == NONE || now < beat.next) return;
    float calm = now - beat.since > CALM_AFTER_S ? .6f : 1;
    float force = (cause == LIFE ? 1 : .7f) * calm;
    ds_effect_play(DS_EFFECT_HEARTBEAT, beat.second ? force * .7f : force, 0);
    double period = cause == STAMINA_OUT ? .9 : life <= 1 ? 1.3 : life == 2 ? 1.5 : 1.8;  // the lower, the quicker
    beat.next = now + (beat.second ? period / calm - THUMP_GAP_S : THUMP_GAP_S);
    beat.second = !beat.second;
}
