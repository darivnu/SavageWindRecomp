// rt_haptic_contact (runtime/dualsense/haptic_contacts.c) on made-up events: the fields, whose they are, bad pointers and
// the log. make test-haptic-contacts
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/hle.h"

static char last[512];
static int logs;
static void test_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(last, sizeof last, fmt, ap);
    va_end(ap);
    logs++;
}
#undef LOG
#define LOG(...) test_log(__VA_ARGS__)
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (the test's own memory stands for the game's)
#define GUEST_HI UINT64_MAX
#include "../runtime/dualsense/haptic_contacts.c"
uint64_t plat_now_ns(void) { return 1500000000ull; }
static int moves, all;
void effects_moves_contact(const HapticContact *k) { assert(k); all++; }
static unsigned hits, struck;
void ds_weapon_contact(unsigned type, unsigned material) { hits += type == CONTACT_NORMAL_HIT; struck = material; }
void effects_movement_other(const HapticContact *k) { assert(!k->is_link); }
void effects_movement_contact(const HapticContact *k) { assert(k->is_link); moves++; }

static _Alignas(8) unsigned char event[EV_SIZE], before[EV_SIZE], actor[ACTOR_NAME + 8];
static uint64_t at(const void *p) { return (uint64_t)(uintptr_t)p; }
static void put(unsigned off, const void *v, size_t n) { memcpy(event + off, v, n); }
static void put32(unsigned off, uint32_t v) { put(off, &v, 4); }
static void name(const char *s) {
    uint64_t p = at(s), a = at(actor);
    memcpy(actor + ACTOR_NAME, &p, 8);
    put(EV_ACTOR, &a, 8);
}

int main(void) {
#ifdef _WIN32
    _putenv_s("SAVAGEWIND_LOG_CONTACTS", "1");
#else
    setenv("SAVAGEWIND_LOG_CONTACTS", "1", 1);
#endif
    static char link[64] = "GameROMPlayer", npc[64] = "Npc_TamourHatago004", other[64] = "GameROMPlayer2", bad[64];
    float v[3] = {.12f, 0, .16f}, power = 4;
    put32(EV_TYPE, CONTACT_PLAYER_STEP);
    put32(EV_LIMB, CONTACT_FOOT_R);
    put32(EV_MATERIAL_A, 0xffffff80u | MATERIAL_CHAR_CONTROL);  // (only the low 6 bits count)
    put32(EV_MATERIAL_B, 0x40 | MATERIAL_WOOD);
    put(EV_VELOCITY, v, sizeof v);
    float place[3] = {10, 20, 30};
    for (unsigned i = 0; i < 3; i++) put(EV_MATRIX + 0xc + 0x10 * i, &place[i], 4);
    put(EV_LAND_POWER, &power, 4);
    event[EV_FLAGS] = 6;

    HapticContact k;
    name(link);
    memcpy(before, event, sizeof event);
    assert(read_contact(at(event), &k) && k.is_link && k.type == 15 && k.limb == CONTACT_FOOT_R);
    assert(k.material_a == MATERIAL_CHAR_CONTROL && k.material_b == MATERIAL_WOOD);
    assert(fabsf(k.speed - .2f) < 1e-5f && k.land_power == 4);
    assert(k.at[0] == 10 && k.at[1] == 20 && k.at[2] == 30);
    rt_haptic_contact(at(event));
    char want[256];
    snprintf(want, sizeof want, "[contact] 1.500 type 15 limb 0xf kind 0 flags 0x6 material 18 / 7 speed 0.200 land 4.00 climb 0"
             " actor GameROMPlayer at %#llx (a -, b -)\n", (unsigned long long)k.actor_at);
    assert(logs == 1 && !strcmp(last, want));
    assert(!memcmp(before, event, sizeof event));  // (the game's event is only read)
    assert(moves == 1);

    name(npc);
    assert(read_contact(at(event), &k) && !k.is_link && !strcmp(k.actor, npc));
    rt_haptic_contact(at(event));
    assert(logs == 2 && moves == 1);  // (another one's contact plays none of Link's effects)
    name(other);  // (the whole name, not its start)
    assert(read_contact(at(event), &k) && !k.is_link);
    memset(bad, 'x', sizeof bad);  // (no end within a name's length)
    name(bad);
    assert(read_contact(at(event), &k) && !k.is_link && !k.actor[0]);
    strcpy(bad, "ab\x01");
    assert(read_contact(at(event), &k) && !k.actor[0]);
    uint64_t none = 0, low = 8;
    put(EV_ACTOR, &none, 8);
    assert(read_contact(at(event), &k) && !k.is_link && !k.actor[0]);
    put(EV_ACTOR, &low, 8);
    assert(read_contact(at(event), &k) && !k.is_link);
    put32(EV_TYPE, CONTACT_NORMAL_HIT);  // (the hit the game itself drops: all three conditions)
    put32(EV_KIND, 5);
    assert(read_contact(at(event), &k) && k.flags == 6);
    event[EV_FLAGS] = 0x26;
    assert(!read_contact(at(event), &k));
    put32(EV_KIND, 4);
    assert(read_contact(at(event), &k));
    put32(EV_KIND, 5), put32(EV_TYPE, CONTACT_IMPACT_HIT);
    assert(read_contact(at(event), &k));
    assert(!read_contact(0, &k) && !read_contact(UINT64_MAX - 8, &k));
    rt_haptic_contact(0);
    assert(logs == 2 && all == 2);
    puts("haptic_contacts: fields, actor, bad pointers and log checks passed");
    return 0;
}
