// The haptic effects of Link's bow (runtime/dualsense/effects_bow.c), with no game. make test-effects-bow
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "../runtime/dualsense/effects_bow.c"

static int plays, holds;
static float level, pitch_now;
void ds_effect_play(DsEffect e, float intensity, float side) {
    assert(e == DS_EFFECT_BOW_SHOOT && intensity == 1 && side > 0);
    plays++;
}
void ds_effect_hold(DsEffect e, float intensity, float side, float pitch) {
    assert(e == DS_EFFECT_BOW_DRAW && intensity > 0 && intensity <= 1 && side > 0 && pitch >= .5f && pitch <= 2);
    holds++, level = intensity, pitch_now = pitch;
}

// R2 only: harder and harder, always from past the press point, then a hum, and loose with the shot.
static DsTriggerEffect r2;
static int r2_calls;
DsTriggerEffect ds_trigger_resist(int zone, int strength) {
    assert(zone == DS_TRIGGER_PAST_PRESS && strength >= 1 && strength <= DS_TRIGGER_MAX_STRENGTH);
    return (DsTriggerEffect)strength;
}
DsTriggerEffect ds_trigger_vibrate(int zone, int strength, int hz) {
    assert(zone == DS_TRIGGER_PAST_PRESS && strength >= 1 && strength <= DS_TRIGGER_MAX_STRENGTH && hz > 0);
    return 1000;
}
void ds_trigger_hold(DsTrigger t, DsTriggerEffect e) {
    assert(t == DS_TRIGGER_R2);
    r2 = e, r2_calls++;
}

static void draw(float v) {
    uint32_t u;
    memcpy(&u, &v, sizeof u);
    rt_bow_draw(u);
}

int main(void) {
    draw(0), draw(-1), draw(NAN);
    assert(holds == 0 && r2_calls == 0);
    // Louder and higher all the way, then a softer tremor at the same pitch or above.
    float last_level = 0, last_pitch = 0;
    DsTriggerEffect last_r2 = 0;
    for (int i = 1; i < 20; i++) {
        draw((float)i / 20);
        assert(holds == i && level > last_level && pitch_now > last_pitch);
        last_level = level, last_pitch = pitch_now;
        assert(r2 >= last_r2 && r2 >= 1);
        last_r2 = r2;
    }
    assert(last_r2 == 5);
    draw(1);
    assert(r2 == 1000);
    assert(level < last_level && pitch_now > last_pitch);
    float full = level;
    draw(1.5f);
    assert(level == full && holds == 21 && plays == 0);
    rt_bow_shoot();
    assert(plays == 1 && holds == 21 && r2 == DS_TRIGGER_OFF);
    puts("effects_bow: draw, full draw, shot and bad value checks passed");
    return 0;
}
