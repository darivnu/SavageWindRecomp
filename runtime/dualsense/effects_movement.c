// The haptic effects of Link's movement (effects_movement.h). What each one feels like: ds_effects_table.h.
#include "effects_movement.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>

#include "../hle.h"
#include "ds_effects.h"
#include "effects_moves.h"
#include "effects_triggers.h"

#define FOOT_SIDE .3f  // a foot is felt on both sides, and only leans to its own: on one alone it is a tap on a point
#define HOOF_SIDE .2f

static float side_of(unsigned limb) {
    switch (limb) {
    case CONTACT_FOOT_L: case CONTACT_HAND_L: return -FOOT_SIDE;
    case CONTACT_FOOT_R: case CONTACT_HAND_R: return FOOT_SIDE;
    }
    return 0;
}

static DsEffect step_effect(unsigned material) {
    switch (material) {
    case MATERIAL_STONE: case MATERIAL_ICE: case MATERIAL_GLASS: case MATERIAL_BONE: return DS_EFFECT_STEP_STONE;
    case MATERIAL_WOOD: return DS_EFFECT_STEP_WOOD;
    case MATERIAL_METAL: case MATERIAL_WIRE_NET: return DS_EFFECT_STEP_METAL;
    case MATERIAL_GRASS: return DS_EFFECT_STEP_GRASS;
    case MATERIAL_SAND: case MATERIAL_HEAVY_SAND: case MATERIAL_SNOW: case MATERIAL_HEAVY_SNOW: return DS_EFFECT_STEP_SAND;
    case MATERIAL_WATER: case MATERIAL_BOG: return DS_EFFECT_STEP_WATER;
    }
    return DS_EFFECT_STEP_SOIL;
}

static float clamp01(float v) { return v > 0 ? fminf(v, 1) : 0; }  // (NaN: 0)

// Walking slowly (.05) .32 and briskly (.12) .49, running (.19) .66, sprinting (from .27 on) .85. All of it: a landing.
static float step_intensity(float speed) { return fminf(clamp01(.2f + 2.4f * speed), .85f); }

// The game's own steps for a landing's sound are at 10 and 100: a hop .3, .55 at 10, all of it from 100 on.
static float land_intensity(float power) {
    if (!(power > 0)) return .3f;
    return power < 10 ? .3f + .025f * power : clamp01(.55f + .45f * log10f(power / 10));
}

// ---- What Link rides on the ground: his shield (surfing) and the Master Cycle Zero. Each sends a contact every 0.2 s
// while it touches the ground (material_a), and its own update tells the speed.
#define GROUND_NS 300000000ull  // no contact for this long: in the air
#define AIR_NS 400000000ull     // and after this long in it, the next contact is a landing

typedef struct { _Atomic uint64_t ns; _Atomic unsigned material; } Ground;
static Ground surf_ground, cycle_ground;

// Notes the contact; the time since the one before.
static uint64_t touch(Ground *g, unsigned material) {
    uint64_t now = plat_now_ns();
    atomic_store(&g->material, material);
    return now - atomic_exchange(&g->ns, now);
}
static bool on_ground(Ground *g) { return plat_now_ns() - atomic_load(&g->ns) < GROUND_NS; }

// The time in the air counts only while his surfing goes on: a menu stops both the contacts and the updates.
static _Atomic uint64_t surf_tick_ns, surf_from_ns;  // its last update, and the first one since it started or resumed

static void surf_contact(const HapticContact *k) {
    uint64_t now = plat_now_ns();
    bool air = touch(&surf_ground, k->material_a) > AIR_NS && now - atomic_load(&surf_from_ns) > AIR_NS;
    if (air && now - atomic_load(&surf_tick_ns) < GROUND_NS)
        ds_effect_play(DS_EFFECT_LAND, land_intensity(k->land_power), 0);
}

static DsEffect slide_effect(unsigned material) {
    switch (step_effect(material)) {
    case DS_EFFECT_STEP_SAND: case DS_EFFECT_STEP_WATER: return DS_EFFECT_SLIDE_SOFT;
    case DS_EFFECT_STEP_GRASS: case DS_EFFECT_STEP_SOIL: return DS_EFFECT_SLIDE_GRASS;
    default: return DS_EFFECT_SLIDE_HARD;
    }
}

#define LANDING_NS 100000000ull  // the two feet of one landing

void effects_movement_contact(const HapticContact *k) {
    switch (k->type) {
    case CONTACT_PLAYER_STEP:
        ds_effect_play(step_effect(k->material_b), step_intensity(k->speed), side_of(k->limb));
        break;
    case CONTACT_PLAYER_LAND: {  // (one contact per foot, close together: the first says what he lands on)
        static _Atomic uint64_t last_ns;
        uint64_t now = plat_now_ns(), last = atomic_exchange(&last_ns, now);
        if (last && now - last < LANDING_NS) break;
        ds_effect_play(DS_EFFECT_LAND, land_intensity(k->land_power), 0);
        ds_effect_play(step_effect(k->material_b), 1, 0);
        break;
    }
    case CONTACT_PLAYER_CLIMB:
        effects_triggers_hands_busy();
        ds_effect_play(DS_EFFECT_CLIMB, k->climb == 1 ? .6f : k->climb == 3 ? 1 : .8f, side_of(k->limb));
        break;
    case CONTACT_PLAYER_LADDER_STEP:
        ds_effect_play(step_effect(k->material_b), .6f, side_of(k->limb));
        break;
    case CONTACT_DEFAULT:
        if (k->material_b == MATERIAL_SURFING) surf_contact(k);
        break;
    }
}

// ---- The ridden horse. Its update tells which horse it is; the hooves come as contacts, as every other horse's do.
#define RIDE_NS 500000000ull  // no update for this long: Link got off
static _Atomic uint64_t ridden, ridden_ns;

static bool guest(uint64_t a, uint64_t size) { return a >= GUEST_LO && a < GUEST_HI && size <= GUEST_HI - a; }

void effects_movement_ride(uint64_t action) {
    if (!guest(action, 16)) return;
    atomic_store(&ridden, LD64(action + 8));
    atomic_store(&ridden_ns, plat_now_ns());
}

static DsEffect hoof_effect(unsigned material) {
    switch (step_effect(material)) {
    case DS_EFFECT_STEP_STONE: case DS_EFFECT_STEP_METAL: return DS_EFFECT_HOOF_HARD;
    case DS_EFFECT_STEP_WOOD: return DS_EFFECT_HOOF_WOOD;
    case DS_EFFECT_STEP_WATER: return DS_EFFECT_STEP_WATER;
    default: return DS_EFFECT_HOOF_SOFT;
    }
}

static _Atomic uint64_t cycle;  // the one Link rides: compared only
#define CYCLE_TYRE 28            // the material of its wheels
RT_ON_RESET(effects_movement_reset) { atomic_store(&ridden, 0), atomic_store(&cycle, 0); }

void effects_movement_other(const HapticContact *k) {
    if (k->type == CONTACT_DEFAULT && k->material_b == CYCLE_TYRE && k->actor_at && k->actor_at == atomic_load(&cycle)) {
        touch(&cycle_ground, k->material_a);
        return;
    }
    if (k->type != CONTACT_HORSE_STEP && k->type != CONTACT_HORSE_WILD_STEP) return;
    if (!k->actor_at || k->actor_at != atomic_load(&ridden) || plat_now_ns() - atomic_load(&ridden_ns) > RIDE_NS) return;
    ds_effect_play(hoof_effect(k->material_b), clamp01(.35f + 1.6f * k->speed), k->limb & 1 ? HOOF_SIDE : -HOOF_SIDE);
}

// ---- The paraglider.
#define GLIDE_NS 250000000ull  // no update for this long: it was put away, and the next one opens it
enum { ACTOR_VELOCITY = 0x400 };  // three floats, metres per frame at 30 fps

static float ldf(uint64_t a) {
    float f;
    memcpy(&f, (const void *)(uintptr_t)a, sizeof f);
    return f;
}

// How fast the actor goes, or -1.
static float actor_speed(uint64_t actor) {
    if (!guest(actor, ACTOR_VELOCITY + 12)) return -1;
    float x = ldf(actor + ACTOR_VELOCITY), y = ldf(actor + ACTOR_VELOCITY + 4), z = ldf(actor + ACTOR_VELOCITY + 8);
    float speed = sqrtf(x * x + y * y + z * z);
    return isfinite(speed) ? speed : -1;
}

void rt_glide_tick(uint64_t action) {
    static _Atomic uint64_t last_ns;
    if (!guest(action, 16)) return;
    uint64_t now = plat_now_ns(), before = atomic_exchange(&last_ns, now);
    float speed = actor_speed(LD64(action + 8));
    if (speed < 0) return;
    if (now - before > GLIDE_NS) ds_effect_play(DS_EFFECT_GLIDE_OPEN, 1, 0);
    float wind = clamp01(speed / .5f);
    ds_effect_hold(DS_EFFECT_GLIDE_WIND, .35f + .65f * wind, 0, .8f + .7f * wind);
}

// ---- Swimming. The stroke is an animation of 40 frames that starts with the action and plays at 36 frames a second times
// how far the stick is pushed (measured); the arms pull from frame 24 on.
#define SWIM_NS 250000000ull  // no update for this long: a new swim, from the first frame
#define STROKE_FRAMES 40
#define STROKE_PULL 24
#define STROKE_RATE 36
enum { LINK_CONTROLLER = 0x17d0, CONTROLLER_STICK = 0x128 };  // (the left stick's x and y)

void rt_swim_tick(uint64_t action) {
    static uint64_t last_ns;  // (Link's update: one thread at a time)
    static float frame;
    if (!guest(action, 16)) return;
    uint64_t link = LD64(action + 8), now = plat_now_ns(), gap = now - last_ns;
    last_ns = now;
    if (gap > SWIM_NS) frame = 0;
    if (gap > SWIM_NS || !guest(link, LINK_CONTROLLER + 8)) return;
    uint64_t pad = LD64(link + LINK_CONTROLLER);
    if (!guest(pad, CONTROLLER_STICK + 8)) return;
    float x = ldf(pad + CONTROLLER_STICK), y = ldf(pad + CONTROLLER_STICK + 4), push = clamp01(sqrtf(x * x + y * y));
    float before = frame;
    frame += push * STROKE_RATE * (float)gap / 1e9f;
    if (before < STROKE_PULL && frame >= STROKE_PULL) ds_effect_play(DS_EFFECT_SWIM_STROKE, .4f + .6f * push, 0);
    if (frame >= STROKE_FRAMES) frame -= STROKE_FRAMES;
}

static bool swims(LinkAction a) {
    switch (a) {
    case LINK_ACTION_PlayerSwimDamage: case LINK_ACTION_PlayerSwimDash: case LINK_ACTION_PlayerSwimJump:
    case LINK_ACTION_PlayerSwimLand: case LINK_ACTION_PlayerSwimMove: case LINK_ACTION_PlayerSwimSpinAttack:
    case LINK_ACTION_PlayerSwimWait: return true;
    default: return false;
    }
}

void effects_movement_action(LinkAction a) {
    static _Atomic int last = LINK_ACTION_COUNT;
    LinkAction before = (LinkAction)atomic_exchange(&last, a);
    if (a == LINK_ACTION_PlayerSwimDash) ds_effect_play(DS_EFFECT_SWIM_DASH, 1, 0);
    else if (swims(a) && (before == LINK_ACTION_PlayerFall || before == LINK_ACTION_PlayerDiveMove ||
                          before == LINK_ACTION_PlayerWaterDivingJump || before == LINK_ACTION_PlayerSwimJump))
        ds_effect_play(DS_EFFECT_WATER_SPLASH, 1, 0);
}

// ---- Shield surfing: the ground under the shield, stronger and higher with the speed (.25 on a gentle slope, .9 steep).
void rt_surf_tick(uint64_t action) {
    if (!guest(action, 16)) return;
    uint64_t now = plat_now_ns();
    if (now - atomic_exchange(&surf_tick_ns, now) > GROUND_NS) atomic_store(&surf_from_ns, now);
    if (!on_ground(&surf_ground)) return;
    float speed = actor_speed(LD64(action + 8));
    if (speed < .02f) return;
    float v = clamp01(speed / .8f);
    ds_effect_hold(slide_effect(atomic_load(&surf_ground.material)), .3f + .7f * v, 0, .8f + .5f * v);
}

// ---- The Master Cycle Zero (1.9.0's fields): its engine, the ground under the wheels and its landings.
enum {
    CYCLE_WHEELS = 0xdd0,    // two objects, front and rear
    WHEEL_ON_GROUND = 0x13d,  // (a byte)
    CYCLE_THROTTLE = 0xe3c,  // 0 or 1
    CYCLE_SPEED = 0xe58,     // metres per second: 16 flat out
};
#define CYCLE_TOP 16

void rt_cycle_tick(uint64_t action) {
    static uint64_t last_ns, ground_ns;  // (its update: one thread at a time)
    if (!guest(action, 16)) return;
    uint64_t at = LD64(action + 8), now = plat_now_ns();
    if (!guest(at, CYCLE_SPEED + 4)) return;
    atomic_store(&cycle, at);
    effects_moves_ride();
    effects_triggers_hands_busy();  // (ZR is its throttle)
    if (now - last_ns > RIDE_NS) ground_ns = now;  // (he just got on)
    last_ns = now;

    float speed = fabsf(ldf(at + CYCLE_SPEED)), throttle = clamp01(ldf(at + CYCLE_THROTTLE));
    if (!isfinite(speed)) return;
    float v = clamp01(speed / CYCLE_TOP);
    ds_effect_hold(DS_EFFECT_CYCLE_ENGINE, .3f + .25f * v + .45f * throttle, 0, .8f + .9f * v + .2f * throttle);

    bool ground = false;
    for (int i = 0; i < 2; i++) {
        uint64_t wheel = LD64(at + CYCLE_WHEELS + 8 * i);
        if (guest(wheel, WHEEL_ON_GROUND + 1) && LD8(wheel + WHEEL_ON_GROUND)) ground = true;
    }
    if (!ground) return;
    float air = (float)(now - ground_ns) / 1e9f;
    ground_ns = now;
    if (air > .3f) ds_effect_play(DS_EFFECT_LAND, clamp01(.3f + .5f * air), 0);
    if (speed > 1 && on_ground(&cycle_ground))
        ds_effect_hold(slide_effect(atomic_load(&cycle_ground.material)), .2f + .4f * v, 0, .8f + .4f * v);
}
