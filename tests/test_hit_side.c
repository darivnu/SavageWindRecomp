// The side a blow or an explosion comes from (runtime/dualsense/hit_side.c) on made-up objects. make test-hit-side
#undef NDEBUG
#include <assert.h>
#include <math.h>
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
#include "../runtime/dualsense/hit_side.c"

GameSites g_site;

// Everything the game would have lives in here: a read outside of it fails, as one of unmapped memory does.
static _Alignas(16) unsigned char mem[0x8000];
static uint64_t at(uint32_t off) { return (uint64_t)(uintptr_t)mem + off; }
bool control_mem_peek(uint64_t a, void *buf, size_t n) {
    if (a < at(0) || a > at(sizeof mem) || n > at(sizeof mem) - a) return false;
    memcpy(buf, (const void *)(uintptr_t)a, n);
    return true;
}

const ControlCell control_cell_camera_eye, control_cell_camera_target;
static double eye[3], target[3];
static bool camera = true;
bool control_cell_get(const ControlCell *c, double *v) {
    memcpy(v, c == &control_cell_camera_eye ? eye : target, sizeof eye);
    return camera;
}

enum { INFO_AT = 0x100, LINK = 0x400, DAMAGE = 0x1000, HITS = 0x1400, ATTACKS = 0x1800, BODIES = 0x2400, UNIT = 0x2800,
       ENEMY = 0x2c00, THROWN = 0x3400, INFO = 0x3800 };
static void put64(uint32_t off, uint64_t v) { memcpy(mem + off, &v, 8); }
static void put32(uint32_t off, int32_t v) { memcpy(mem + off, &v, 4); }
static void put16(uint32_t off, int16_t v) { memcpy(mem + off, &v, 2); }
static void putf(uint32_t off, float v) { memcpy(mem + off, &v, 4); }
static void ref(uint32_t off, int32_t id) { put64(off, at(UNIT)); put32(off + REF_ID, id); }

static void place(uint32_t actor, float x, float y, float z) {
    const float m[12] = {0, 0, 1, x, 0, 1, 0, y, -1, 0, 0, z};  // (turned a quarter round)
    memcpy(mem + actor + ACTOR_MATRIX, m, sizeof m);
}
static void look(double yaw) {  // from behind Link, a little above
    target[0] = 100, target[1] = 21, target[2] = -30;
    eye[0] = 100 - 5 * sin(yaw), eye[1] = 23, eye[2] = -30 - 5 * cos(yaw);
}
static float side(float x, float y, float z) { return hit_side_of((const float[3]){x, y, z}); }
static bool near(float a, float b) { return fabsf(a - b) < .01f; }

static bool found(void) { uint64_t a = 0; return hit_attacker(at(LINK), &a) && a == at(ENEMY); }

int main(void) {
    g_site.player_info = at(INFO_AT);
    put64(INFO_AT, at(INFO));
    putf(INFO + PLAYER_POSITION, 100), putf(INFO + PLAYER_POSITION + 4, 20), putf(INFO + PLAYER_POSITION + 8, -30);

    // Looking along +z, +x is on the left (y up, right-handed); turned round, everything changes side.
    look(0);
    assert(near(side(110, 20, -30), -HIT_SIDE_MAX) && near(side(90, 20, -30), HIT_SIDE_MAX));
    assert(near(side(100, 20, -20), 0) && near(side(100, 20, -40), 0));
    assert(near(side(107, 20, -23), -HIT_SIDE_MAX * .7071f) && near(side(107, 60, -23), -HIT_SIDE_MAX * .7071f));
    look(M_PI);
    assert(near(side(110, 20, -30), HIT_SIDE_MAX) && near(side(90, 20, -30), -HIT_SIDE_MAX));
    look(M_PI / 2);  // (along +x)
    assert(near(side(100, 20, -20), HIT_SIDE_MAX) && near(side(100, 20, -40), -HIT_SIDE_MAX));
    // On top of Link, looking straight down, no camera, no Link: no side.
    assert(side(100, 25, -30) == 0);
    memcpy(eye, target, sizeof eye), eye[1] += 5;
    assert(side(110, 20, -30) == 0);
    look(0), camera = false;
    assert(side(110, 20, -30) == 0);
    camera = true, g_site.player_info = 0;
    assert(side(110, 20, -30) == 0);
    g_site.player_info = at(INFO_AT);

    // An enemy's blow: Link's damage object, the attack it came from and who made it.
    put64(LINK + LINK_DAMAGE, at(DAMAGE)), put64(LINK + LINK_HITS, at(HITS));
    put64(DAMAGE + DAMAGE_OWNER, at(LINK)), put32(DAMAGE + DAMAGE_KIND, 2), put32(DAMAGE + DAMAGE_HIT, 1);
    put64(HITS + HITS_ATTACKS, at(ATTACKS)), put16(ATTACKS + ATTACKS_COUNT, 2);
    ref(ATTACKS + ATTACK_SIZE + ATTACK_ACTOR, 77);
    put32(UNIT + UNIT_ID, 77), put64(UNIT + UNIT_ACTOR, at(ENEMY));
    place(ENEMY, 110, 20, -30);
    assert(found() && near(hit_attacker_side(at(LINK), .3f), -HIT_SIDE_MAX));
    place(ENEMY, 90, 20, -30);
    assert(near(hit_attacker_side(at(LINK), .3f), HIT_SIDE_MAX));

    // The other places a kind of blow keeps it.
    put32(DAMAGE + DAMAGE_KIND, 10); assert(found());
    put32(DAMAGE + DAMAGE_KIND, 6), put32(DAMAGE + DAMAGE_HIT_2, 1); assert(!found());
    put16(DAMAGE + DAMAGE_FLAGS, 0x100); assert(found());
    put32(DAMAGE + DAMAGE_KIND, 3); assert(!found());
    put64(HITS + HITS_BODIES, at(BODIES)), put16(BODIES + BODIES_COUNT, 1), ref(BODIES + BODY_ACTOR, 77); assert(found());
    put32(DAMAGE + DAMAGE_KIND, 4); assert(!found());
    put64(LINK + LINK_THROWN, at(THROWN)), ref(THROWN, 77); assert(found());
    put32(DAMAGE + DAMAGE_KIND, 7); assert(!found());
    put32(DAMAGE + DAMAGE_KIND, 2); assert(found());

    // What can't be trusted gives the side for unknown: a hit out of the list, an actor that is gone (its unit runs
    // another now), Link himself, a matrix that isn't one, broken pointers.
    put32(DAMAGE + DAMAGE_HIT, 2); assert(!found());
    put32(DAMAGE + DAMAGE_HIT, -1); assert(!found());
    put32(DAMAGE + DAMAGE_HIT, 9), put16(ATTACKS + ATTACKS_COUNT, 100); assert(!found());
    put32(DAMAGE + DAMAGE_HIT, 1);
    put32(UNIT + UNIT_ID, 78); assert(!found() && hit_attacker_side(at(LINK), .3f) == .3f);
    put32(UNIT + UNIT_ID, 77);
    put64(UNIT + UNIT_ACTOR, at(LINK)); assert(!found());
    put64(UNIT + UNIT_ACTOR, 0); assert(!found());
    put64(UNIT + UNIT_ACTOR, at(ENEMY));
    putf(ENEMY + ACTOR_MATRIX + 8, 7); assert(found() && hit_attacker_side(at(LINK), .3f) == .3f);
    place(ENEMY, NAN, 20, -30); assert(hit_attacker_side(at(LINK), .3f) == .3f);
    put64(DAMAGE + DAMAGE_OWNER, at(ENEMY)); assert(!found());
    put64(DAMAGE + DAMAGE_OWNER, at(LINK)), put64(LINK + LINK_DAMAGE, 0x123456789ab8ull); assert(!found());
    assert(hit_attacker_side(0, .3f) == .3f && hit_attacker_side(at(sizeof mem), .3f) == .3f);
    puts("hit_side: camera, kinds of blow and bad objects checks passed");
    return 0;
}
