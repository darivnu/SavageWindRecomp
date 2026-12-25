// The haptic effects of Link's bow (effects_bow.h). What each one feels like: ds_effects_table.h.
#include "effects_bow.h"

#include <math.h>
#include <string.h>

#include "ds_effects.h"
#include "effects_triggers.h"

#define STRING_SIDE .6f  // the right hand draws the string, the left one holds the bow

// The string creaks louder and higher as it is drawn. Fully drawn, he may aim for long: a fine tremor is left.
void rt_bow_draw(uint32_t drawn_bits) {
    float drawn;
    memcpy(&drawn, &drawn_bits, sizeof drawn);
    if (!(drawn > 0)) return;  // (not drawing, or not a number)
    drawn = fminf(drawn, 1);
    ds_effect_hold(DS_EFFECT_BOW_DRAW, drawn < 1 ? .4f + .6f * drawn : .45f, STRING_SIDE, .8f + .9f * drawn);
    effects_triggers_bow(drawn);
}

void rt_bow_shoot(void) {
    ds_effect_play(DS_EFFECT_BOW_SHOOT, 1, STRING_SIDE);
    effects_triggers_bow(0);  // (the string is loose at once)
}
