// rt_link_action (runtime/dualsense/link_actions.c): names, unknown actions and the log. make test-link-actions
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../runtime/hle.h"

static char last[256];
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
#include "../runtime/dualsense/link_actions.c"
uint64_t plat_now_ns(void) { return 1500000000ull; }

static LinkAction told = LINK_ACTION_COUNT;
void ds_weapon_action(LinkAction a) { told = a; }

int main(void) {
#ifdef _WIN32
    _putenv_s("SAVAGEWIND_LINK_ACTIONS", "1");
#else
    setenv("SAVAGEWIND_LINK_ACTIONS", "1", 1);
#endif
    for (int i = 0; i < LINK_ACTION_COUNT; i++) {
        for (int j = 0; j < i; j++) assert(k_actions[i].crc != k_actions[j].crc);
        assert(find(k_actions[i].crc) == (LinkAction)i);
    }
    assert(!strcmp(link_action_name(LINK_ACTION_PlayerJump), "PlayerJump"));
    assert(!strcmp(link_action_name(LINK_ACTION_COUNT), "?") && !strcmp(link_action_name((LinkAction)-1), "?"));
    // (the action's address is not read: 0 here would crash)
    rt_link_action(k_actions[LINK_ACTION_PlayerLargeDamage].crc, 0);
    assert(logs == 1 && !strcmp(last, "[link_action] 1.500 PlayerLargeDamage\n"));
    assert(told == LINK_ACTION_PlayerLargeDamage);
    rt_link_action(0x12345678, 0);
    assert(logs == 1);
    puts("link_actions: names, unknown actions and log checks passed");
    return 0;
}
