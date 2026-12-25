// Link's actions as they start (link_actions.h). SAVAGEWIND_LINK_ACTIONS=1 logs each one.
#include "link_actions.h"

#include "../hle.h"
#include "ds_weapon.h"

static const struct { uint32_t crc; const char *name; } k_actions[LINK_ACTION_COUNT] = {
#define X(name, crc) {crc, #name},
#include "link_actions_table.h"
#undef X
};

const char *link_action_name(LinkAction a) { return (unsigned)a < LINK_ACTION_COUNT ? k_actions[a].name : "?"; }

static LinkAction find(uint32_t crc) {
    int i = 0;
    while (i < LINK_ACTION_COUNT && k_actions[i].crc != crc) i++;
    return (LinkAction)i;
}

// Which effect follows which action. Runs before the action's own code: read guest memory only, never write or call it.
static void play_effects(LinkAction a, uint64_t action) {
    (void)action;  // (each zone adds its own)
    ds_weapon_action(a);
}

void rt_link_action(uint32_t crc, uint64_t action) {
    LinkAction a = find(crc);
    if (a == LINK_ACTION_COUNT) return;  // (game code from another build of the generator)
    if (ENV("SAVAGEWIND_LINK_ACTIONS")) LOG("[link_action] %.3f %s\n", (double)plat_now_ns() / 1e9, link_action_name(a));
    play_effects(a, action);
}
