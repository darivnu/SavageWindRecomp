// The haptic effects of the Champions' abilities (effects_champions.c): Revali's Gale, Urbosa's Fury and Mipha's Grace.
#pragma once
#include "link_actions.h"

void effects_champions_action(LinkAction a);  // (link_actions.c: every action of Link's that starts)
void rt_urbosa_fury(void);   // a charged spin lets the lightning go (tools/patches.py _urbosa_fury)
void rt_mipha_grace(void);   // Mipha brings Link back (tools/patches.py _mipha_grace)
