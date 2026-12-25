// The game's contact events, read for the haptic effects (haptic_contacts.h).
#include "haptic_contacts.h"

#include <math.h>
#include <string.h>

#include "../hle.h"
#include "ds_weapon.h"
#include "effects_movement.h"
#include "effects_moves.h"

// The event's fields (1.9.0).
enum {
    EV_MATRIX = 0,         // 3x4 floats, row by row; the last column: where it happens
    EV_VELOCITY = 0x48,    // three floats
    EV_LAND_POWER = 0x54,
    EV_MATERIAL_A = 0x68, EV_MATERIAL_B = 0x80,  // the low 6 bits
    EV_TYPE = 0x90, EV_LIMB = 0x94, EV_KIND = 0x98,
    EV_ACTOR_A = 0xa8, EV_ACTOR_B = 0xb0,  // other actors: Link in A when he climbs, null in the hits he takes
    EV_ACTOR = 0xb8,       // an actor, or null
    EV_CLIMB = 0xc0, EV_FLAGS = 0xc4,  // (a byte)
    EV_SIZE = 0xc8,
};
enum { ACTOR_NAME = 0x10 };  // the actor's name, a C string
static const char k_link[] = "GameROMPlayer";

static bool guest(uint64_t a, uint64_t size) { return a >= GUEST_LO && a < GUEST_HI && size <= GUEST_HI - a; }

static float ldf(uint64_t a) {
    uint32_t u = LD32(a);
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

static void actor_name(uint64_t actor, char *out, size_t size) {
    out[0] = 0;
    if (!guest(actor, ACTOR_NAME + 8)) return;
    uint64_t s = LD64(actor + ACTOR_NAME);
    if (!guest(s, size)) return;
    for (size_t i = 0; i < size; i++) {
        unsigned ch = LD8(s + i);
        out[i] = (char)ch;
        if (!ch) return;
        if (ch < 32 || ch > 126) break;
    }
    out[0] = 0;  // (not a name, or too long to be one)
}

static bool read_contact(uint64_t e, HapticContact *k) {
    if (!guest(e, EV_SIZE)) return false;
    unsigned flags = LD8(e + EV_FLAGS);
    // The game drops this hit right after the hook, with no sound or particles.
    if ((flags & 0x20) && LD32(e + EV_TYPE) == CONTACT_NORMAL_HIT && LD32(e + EV_KIND) == 5) return false;
    float x = ldf(e + EV_VELOCITY), y = ldf(e + EV_VELOCITY + 4), z = ldf(e + EV_VELOCITY + 8);
    *k = (HapticContact){
        .type = LD32(e + EV_TYPE), .limb = LD32(e + EV_LIMB), .kind = LD32(e + EV_KIND),
        .material_a = LD32(e + EV_MATERIAL_A) & 63, .material_b = LD32(e + EV_MATERIAL_B) & 63,
        .speed = sqrtf(x * x + y * y + z * z), .land_power = ldf(e + EV_LAND_POWER), .climb = LD32(e + EV_CLIMB),
        .flags = flags, .at = {ldf(e + EV_MATRIX + 0xc), ldf(e + EV_MATRIX + 0x1c), ldf(e + EV_MATRIX + 0x2c)},
        .actor_at = LD64(e + EV_ACTOR),
    };
    actor_name(k->actor_at, k->actor, sizeof k->actor);
    k->is_link = !strcmp(k->actor, k_link);
    return true;
}

// Which effect follows which contact. They run before the game's own handling: read guest memory only, never write or
// call it. One block per zone.

// Contacts about Link: his steps, landings and climbing, and the hits he takes (not the ones he lands).
static void link_contact(const HapticContact *k) {
    effects_movement_contact(k);
}

// Contacts about everyone and everything else: their steps, and the hits they take, from Link or not.
static void other_contact(const HapticContact *k) {
    ds_weapon_contact(k->type, k->material_b);  // (Link's hits, told apart there)
    effects_movement_other(k);
}

void rt_haptic_contact(uint64_t event) {
    HapticContact k;
    if (!read_contact(event, &k)) return;
    if (ENV("SAVAGEWIND_LOG_CONTACTS")) {
        char a[48], b[48];
        actor_name(LD64(event + EV_ACTOR_A), a, sizeof a);
        actor_name(LD64(event + EV_ACTOR_B), b, sizeof b);
        LOG("[contact] %.3f type %u limb %#x kind %u flags %#x material %u / %u speed %.3f land %.2f climb %u actor %s"
            " at %#llx (a %s, b %s)\n",
            (double)plat_now_ns() / 1e9, k.type, k.limb, k.kind, k.flags, k.material_a, k.material_b, k.speed,
            k.land_power, k.climb, k.actor[0] ? k.actor : "-", (unsigned long long)k.actor_at, a[0] ? a : "-",
            b[0] ? b : "-");
    }
    effects_moves_contact(&k);
    if (k.is_link) link_contact(&k);
    else other_contact(&k);
}
