// The haptic effects of Link's bow (runtime/dualsense/effects_bow.c), with no game. make test-effects-bow
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "../runtime/dualsense/effects_bow.c"

static int creaks, shots;
static float level;
void ds_effect_play(DsEffect e, float intensity, float side) {
    assert(intensity > 0 && intensity <= 1 && side > 0);
    if (e == DS_EFFECT_BOW_SHOOT) { shots++; return; }
    assert(e == DS_EFFECT_BOW_CREAK && intensity > level);  // (each one a little louder)
    creaks++, level = intensity;
}
void ds_effect_hold(DsEffect e, float intensity, float side, float pitch) {
    (void)e, (void)intensity, (void)side, (void)pitch;
    assert(!"nothing hums while he draws");
}

static int ready, loosed;
void effects_triggers_bow(void) { ready++; }
void effects_triggers_bow_shot(void) { loosed++; }

static void draw(float v) {
    uint32_t u;
    memcpy(&u, &v, sizeof u);
    rt_bow_draw(u);
}

int main(void) {
    // Not drawn yet: no sound, but the string is there.
    draw(0), draw(-1), draw(NAN);
    assert(!creaks && ready == 3);
    for (int i = 1; i <= 100; i++) draw((float)i / 100);
    assert(creaks == 3 && ready == 103);
    for (int i = 0; i < 600; i++) draw(1);  // (he aims for long)
    draw(1.5f);
    assert(creaks == 3 && !shots && !loosed);
    rt_bow_shoot();
    assert(shots == 1 && loosed == 1);
    // The next arrow creaks again; a bow drawn in one frame, once.
    level = 0, draw(0), draw(1);
    assert(creaks == 4);
    puts("effects_bow: ready, draw, silence when drawn, shot and bad value checks passed");
    return 0;
}
