// The haptic effects of finding things (effects_items.c): a chest that opens, and an item that goes into the pouch.
#pragma once
#include <stdint.h>

void rt_chest_open(uint64_t chest);  // a closed chest starts to open: its actor (tools/patches.py _chest_open)
void effects_items_got(void);        // an item goes into the pouch, however he came by it (runtime/items.c)
