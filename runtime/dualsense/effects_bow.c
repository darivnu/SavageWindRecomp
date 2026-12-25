// The haptic effects of Link's bow (effects_bow.h). What each one feels like: ds_effects_table.h.
#include "effects_bow.h"

#include <math.h>
#include <string.h>

#include "ds_effects.h"
#include "effects_triggers.h"

#define STRING_SIDE .6f  // the right hand draws the string, the left one holds the bow

// The string itself is R2's: here only the wood, which creaks a few times as it bends. Drawn, and while he aims: silence.
void rt_bow_draw(uint32_t drawn_bits) {
    static const float creaks[] = {.3f, .6f, .85f};
    static float last;  // (Link's update: one thread at a time)
    float drawn;
    memcpy(&drawn, &drawn_bits, sizeof drawn);
    drawn = drawn > 0 ? fminf(drawn, 1) : 0;  // (NaN: 0)
    for (int i = 0; i < 3; i++)
        if (last < creaks[i] && drawn >= creaks[i]) {
            ds_effect_play(DS_EFFECT_BOW_CREAK, .6f + .2f * (float)i, STRING_SIDE);
            break;
        }
    last = drawn;
    effects_triggers_bow();
}

void rt_bow_shoot(void) {
    ds_effect_play(DS_EFFECT_BOW_SHOOT, 1, STRING_SIDE);
    effects_triggers_bow_shot();
}
