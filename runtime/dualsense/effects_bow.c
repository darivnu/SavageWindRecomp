// The haptic effects of Link's bow (effects_bow.h). What each one feels like: ds_effects_table.h.
#include "effects_bow.h"

#include <math.h>
#include <string.h>

#include "ds_effects.h"
#include "ds_triggers.h"

#define STRING_SIDE .6f  // the right hand draws the string, the left one holds the bow

// R2, which draws it, pushes back harder as the string tightens, and hums once it is fully drawn. Only past the point
// where the game reads R2 as pressed: a finger that gives way does not let the arrow go.
static void trigger(float drawn) {
    ds_trigger_hold(DS_TRIGGER_R2, drawn < 1 ? ds_trigger_resist(DS_TRIGGER_PAST_PRESS, 1 + (int)(drawn * 5))
                                             : ds_trigger_vibrate(DS_TRIGGER_PAST_PRESS, 3, 40));
}

// The string creaks louder and higher as it is drawn. Fully drawn, he may aim for long: a fine tremor is left.
void rt_bow_draw(uint32_t drawn_bits) {
    float drawn;
    memcpy(&drawn, &drawn_bits, sizeof drawn);
    if (!(drawn > 0)) return;  // (not drawing, or not a number)
    drawn = fminf(drawn, 1);
    ds_effect_hold(DS_EFFECT_BOW_DRAW, drawn < 1 ? .4f + .6f * drawn : .45f, STRING_SIDE, .8f + .9f * drawn);
    trigger(drawn);
}

void rt_bow_shoot(void) {
    ds_effect_play(DS_EFFECT_BOW_SHOOT, 1, STRING_SIDE);
    ds_trigger_hold(DS_TRIGGER_R2, DS_TRIGGER_OFF);  // (the string is loose at once)
}
