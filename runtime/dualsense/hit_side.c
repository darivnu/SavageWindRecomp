// Where a blow or an explosion comes from (hit_side.h). It only reads the game's memory, and through control_mem_peek:
// an address that is not mapped is a "no", never a crash.
#include "hit_side.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "../control_cells.h"
#include "../control_mem.h"
#include "../game_sites.h"
#include "../hle.h"

// (1.9.0)
enum {
    ACTOR_NAME = 0x10,       // a C string
    ACTOR_MATRIX = 0x398,    // 3x4, row by row; the last column: where it is
    PLAYER_POSITION = 0x88,  // PlayerInfo: Link's x, y, z
    LINK_THROWN = 0x708,     // -> an actor link, for the blows of kind 4 and 11
    LINK_DAMAGE = 0x840,     // his damage object
    LINK_HITS = 0x850,       // what his body touched
};
enum { DAMAGE_OWNER = 0x18, DAMAGE_KIND = 0x5c, DAMAGE_HIT = 0x6c, DAMAGE_HIT_2 = 0x88, DAMAGE_FLAGS = 0x216 };
enum { HITS_ATTACKS = 0x48, ATTACKS_COUNT = 0x800, ATTACK_SIZE = 0x100, ATTACK_ACTOR = 0xd8 };
enum { HITS_BODIES = 0x18, BODIES_COUNT = 0x3c0, BODY_ACTOR = 0x50 };
enum { MAX_ATTACKS = 8 };
// An actor link: the unit that runs the actor, and the actor's id. The unit is used again for other actors, each with
// its own id: the link is good while both ids match.
enum { REF_UNIT = 0, REF_ID = 8, UNIT_ID = 0x40, UNIT_ACTOR = 0x48 };

static bool peek(uint64_t at, void *out, size_t n) {
    return at >= GUEST_LO && at < GUEST_HI && n <= GUEST_HI - at && control_mem_peek(at, out, n);
}
static bool peek_object(uint64_t at, uint64_t *out) {
    return peek(at, out, sizeof *out) && *out >= GUEST_LO && *out < GUEST_HI && *out % 8 == 0;
}

static bool all_finite(const float *v, int n) {
    for (int i = 0; i < n; i++)
        if (!isfinite(v[i])) return false;
    return true;
}

// Only from what is a rotation and a translation: anything else is not an actor's matrix.
bool hit_actor_position(uint64_t actor, float p[3]) {
    float m[12];
    if (!peek(actor + ACTOR_MATRIX, m, sizeof m) || !all_finite(m, 12)) return false;
    for (int r = 0; r < 3; r++) {
        float n = m[4 * r] * m[4 * r] + m[4 * r + 1] * m[4 * r + 1] + m[4 * r + 2] * m[4 * r + 2];
        if (fabsf(n - 1) > .05f) return false;
        p[r] = m[4 * r + 3];
    }
    return true;
}

bool hit_link_position(float p[3]) {
    uint64_t info;
    if (!g_site.player_info || !control_mem_peek(g_site.player_info, &info, sizeof info) || !info) return false;
    return control_mem_peek(info + PLAYER_POSITION, p, 3 * sizeof *p) && all_finite(p, 3) && (p[0] != 0 || p[1] != 0 || p[2] != 0);
}

float hit_side_of(const float p[3]) {
    float link[3];
    double eye[3], at[3];
    if (!hit_link_position(link) || !control_cell_get(&control_cell_camera_eye, eye) ||
        !control_cell_get(&control_cell_camera_target, at)) return 0;
    double fx = at[0] - eye[0], fz = at[2] - eye[2], dx = p[0] - link[0], dz = p[2] - link[2];
    double f = hypot(fx, fz), d = hypot(dx, dz);
    // (looking straight down there is no left or right; an actor inside Link has no direction)
    if (!(f > .05) || !(d > .2)) return 0;
    return (float)((dz * fx - dx * fz) / (f * d)) * HIT_SIDE_MAX;  // the camera's right is (-fz, fx)
}

static bool ref_actor(uint64_t ref, uint64_t *actor) {
    uint64_t unit;
    int32_t id, now;
    return peek_object(ref + REF_UNIT, &unit) && peek(ref + REF_ID, &id, sizeof id) && id != -1 &&
           peek(unit + UNIT_ID, &now, sizeof now) && now == id && peek_object(unit + UNIT_ACTOR, actor);
}

// The same way as the game's own (0x7000b8cf0c): where the link to the attacker is depends on the kind of blow.
bool hit_attacker(uint64_t link, uint64_t *actor) {
    uint64_t damage, owner, hits, list, ref;
    uint32_t kind;
    int32_t i;
    int16_t count;
    uint16_t flags;
    if (!peek_object(link + LINK_DAMAGE, &damage) || !peek_object(damage + DAMAGE_OWNER, &owner) || owner != link ||
        !peek(damage + DAMAGE_KIND, &kind, sizeof kind)) return false;
    switch (kind) {
    case 6:
        if (!peek(damage + DAMAGE_FLAGS, &flags, sizeof flags) || !(flags & 0x100)) return false;
        // fallthrough
    case 2: case 10:
        if (!peek(damage + (kind == 6 ? DAMAGE_HIT_2 : DAMAGE_HIT), &i, sizeof i) || !peek_object(link + LINK_HITS, &hits) ||
            !peek_object(hits + HITS_ATTACKS, &list) || !peek(list + ATTACKS_COUNT, &count, sizeof count)) return false;
        if (i < 0 || i >= count || i >= MAX_ATTACKS) return false;
        ref = list + (uint64_t)i * ATTACK_SIZE + ATTACK_ACTOR;
        break;
    case 3:
        if (!peek_object(link + LINK_HITS, &hits) || !peek_object(hits + HITS_BODIES, &list) ||
            !peek(list + BODIES_COUNT, &count, sizeof count) || count < 1) return false;
        ref = list + BODY_ACTOR;
        break;
    case 4: case 11:
        if (!peek_object(link + LINK_THROWN, &ref)) return false;
        break;
    default: return false;
    }
    return ref_actor(ref, actor) && *actor != link;
}

static void log_blow(uint64_t link, uint64_t actor, bool known, const float p[3], float side) {
    uint64_t damage = 0, name = 0;
    uint32_t kind = 0;
    char text[48] = "-";
    if (peek_object(link + LINK_DAMAGE, &damage)) peek(damage + DAMAGE_KIND, &kind, sizeof kind);
    if (actor && peek(actor + ACTOR_NAME, &name, sizeof name) && peek(name, text, sizeof text)) text[sizeof text - 1] = 0;
    if (known) LOG("[haptics] blow of kind %u from %s at %.1f %.1f %.1f: side %.2f\n", kind, text, p[0], p[1], p[2], side);
    else LOG("[haptics] blow of kind %u from %s: side unknown\n", kind, text);
}

float hit_attacker_side(uint64_t link, float unknown) {
    uint64_t actor = 0;
    float p[3] = {0};
    bool known = hit_attacker(link, &actor) && hit_actor_position(actor, p);
    float side = known ? hit_side_of(p) : unknown;
    if (ENV("SAVAGEWIND_HAPTICS_EVENTS")) log_blow(link, actor, known, p, side);
    return side;
}
