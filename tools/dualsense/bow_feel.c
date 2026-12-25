// Link's bow in the hand, without the game: R2 is the string, with the game's own code (runtime/dualsense/effects_bow.c,
// effects_triggers.c, ds_triggers.c and the haptics output). Only the bow is made up: it takes DRAW_S to be fully drawn
// while R2 is pressed, and shoots when it is let go of, as in the game.
//
//     bow_feel [soft] [medium] [hard] [no controller]    // the names it shows, in the player's language
//
// Square, triangle and circle choose how hard the string is; the Options button ends it. BOW_FEEL_SECONDS=<n> ends it by
// itself, and SAVAGEWIND_HAPTICS_EVENTS=1 logs what is sent, for a run with nobody at the controller. make bow-feel
#include <SDL3/SDL.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "../../runtime/control_mem.h"
#include "../../runtime/dualsense/ds_haptics_out.h"
#include "../../runtime/dualsense/ds_triggers.h"
#include "../../runtime/dualsense/ds_weapon.h"
#include "../../runtime/dualsense/effects_bow.h"
#include "../../runtime/dualsense/effects_triggers.h"
#include "../../runtime/hle.h"
#include "../../runtime/items.h"
#include "../../runtime/settings.h"
#include "../../runtime/vibration.h"

enum { PRESSED = 16000 };  // of 32767: where the game reads R2 as pressed (runtime/hle/input.c)
#define DRAW_S .8f

// The player's settings that matter here: settings.c's defaults, with the tuning the game starts with.
Settings g_settings = {.rumble = true, .rumble_strength = 100, .vibration_mode = VIBRATION_MODE_HAPTICS,
                       .haptics_strength = 100, .haptics_map = {2, 3}, .haptics_low_gain = 16, .haptics_high_gain = 1,
                       .haptics_low_freq_scale = 1, .haptics_effects = true, .haptics_steps = 100, .adaptive_triggers = true,
                       .haptics_side_gain = {1, 1}};

// What the game would answer: it is running, and Link has a bow of the middle kind and arrows.
bool framepace_paused(void) { return false; }
bool framepace_in_event(void) { return false; }
bool menu_input_captured(void) { return false; }
bool control_mem_peek(uint64_t addr, void *buf, size_t n) { (void)addr, (void)buf, (void)n; return false; }
const GameItem *items_by_actor(const char *actor) {
    static const GameItem bow = {.attack = 20};
    (void)actor;
    return &bow;
}
DsItem ds_equipped_item(DsItemType type) {
    return type == DS_ITEM_BOW ? (DsItem){"Weapon_Bow_006", 3000} : type == DS_ITEM_ARROW ? (DsItem){"NormalArrow", 30} : (DsItem){0};
}
uint64_t plat_now_ns(void) { return SDL_GetTicksNS(); }
uint64_t rt_log_bytes;  // (rt.h's LOG)
void rt_log_capped(void) {}

static volatile sig_atomic_t stop;
static void on_signal(int s) { (void)s, stop = 1; }

static void bow(float drawn) {
    uint32_t bits;
    memcpy(&bits, &drawn, sizeof bits);
    rt_bow_draw(bits);
}

static SDL_Gamepad *find_pad(void) {
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    SDL_Gamepad *found = NULL;
    for (int i = 0; i < n && !found; i++) {
        SDL_Gamepad *p = SDL_OpenGamepad(ids[i]);
        if (p && ds_haptics_is_dualsense(p)) found = p;
        else if (p) SDL_CloseGamepad(p);
    }
    SDL_free(ids);
    return found;
}

int main(int argc, char **argv) {
    const char *names[] = {"soft", "medium", "hard"}, *missing = "no DualSense: connect it by USB";
    static const SDL_GamepadButton keys[] = {SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_EAST};
    for (int i = 0; i < 3; i++)
        if (argc > i + 1) names[i] = argv[i + 1];
    if (argc > 4) missing = argv[4];
    const char *limit = getenv("BOW_FEEL_SECONDS");
    uint64_t end = limit ? (uint64_t)(atof(limit) * 1000) : 0;

    signal(SIGINT, on_signal), signal(SIGTERM, on_signal);
#ifdef SIGHUP  // (its window is closed; not on Windows)
    signal(SIGHUP, on_signal);
#endif
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Gamepad *pad = NULL;
    BowFeel feel = BOW_MEDIUM, shown = BOW_COUNT;
    float drawn = 0;
    bool told = false;
    uint64_t last = SDL_GetTicks();
    while (!stop && (!end || SDL_GetTicks() < end)) {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_QUIT) stop = 1;
        if (pad && !SDL_GamepadConnected(pad)) {
            vibration_pad_closed(pad);
            SDL_CloseGamepad(pad);
            pad = NULL, told = false;
        }
        if (!pad && !(pad = find_pad())) {
            if (!told) printf("  %s\n", missing), fflush(stdout), told = true;
            SDL_Delay(500);
            continue;
        }
        for (int i = 0; i < 3; i++)
            if (SDL_GetGamepadButton(pad, keys[i])) feel = (BowFeel)i;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START)) break;
        if (feel != shown) printf("  > %s\n", names[feel]), fflush(stdout), shown = feel;

        uint64_t now = SDL_GetTicks();
        float dt = (float)(now - last) / 1000;
        last = now;
        bool pressed = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > PRESSED;
        if (pressed) drawn = SDL_min(drawn + dt / DRAW_S, 1);
        else if (drawn > 0) drawn = 0, rt_bow_shoot();
        effects_triggers_bow_feel(feel);
        bow(drawn);
        vibration_update(pad, true);
        SDL_Delay(8);
    }
    ds_triggers_shutdown();  // (both loose)
    if (pad) vibration_pad_closed(pad), SDL_CloseGamepad(pad);
    SDL_Quit();
    return 0;
}
