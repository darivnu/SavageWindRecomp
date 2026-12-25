// Link's steps, climbing and hooves on the DualSense without the game: made-up contacts go through the game's own code
// (effects_movement.c, ds_effects.c, ds_haptics_out.c), at the pace the game sends them. make feel-steps
//
//   build/feel_steps [-s settings.ini] [-t texts.txt]   the left stick walks and runs; D-pad left / right: the variant,
//                                                      up / down: the ground, R1: steps, climbing or horse;
//                                                      hold Circle: sprint; Options: quit
//   build/feel_steps measure [out.csv]                  hands off: what the controller's accelerometer feels of each one.
//                                                      Compare runs only with the controller left lying as it was:
//                                                      moved, the soft ones measured ten times less
//
// The variants are the game's effects (2), softer and longer ones (1) and firmer ones (3). texts.txt: the lines of text[]
// below in another language, in the same order. The screen goes to stdout, and the game code's log to stderr.
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../runtime/hle.h"
#undef GUEST_LO
#undef GUEST_HI
#define GUEST_LO 0x1000ull  // (this program's memory stands for the game's)
#define GUEST_HI UINT64_MAX
#define DS_EFFECTS_TUNE
#include "../../runtime/dualsense/ds_effects.c"
#include "../../runtime/dualsense/effects_movement.c"
#include "../../runtime/dualsense/ds_haptics_out.h"
#include "../../runtime/settings.h"

Settings g_settings = {.rumble_strength = 100, .vibration_mode = VIBRATION_MODE_HAPTICS, .haptics_strength = 100,
                       .haptics_map = {HAPTICS_MAP_LEFT_DEFAULT, HAPTICS_MAP_RIGHT_DEFAULT}, .haptics_low_gain = 1,
                       .haptics_high_gain = 1, .haptics_low_freq_scale = 1, .haptics_steps = 100,
                       .haptics_side_gain = {1, 1}};
uint64_t rt_log_bytes;
void rt_log_capped(void) {}
bool framepace_paused(void) { return false; }
uint64_t plat_now_ns(void) { return SDL_GetTicksNS() + 10000000000ull; }
void effects_moves_ride(void) {}
void effects_triggers_hands_busy(void) {}

enum { VARIANTS = 3, GROUNDS = 7, STEPS = 0, CLIMBING, HORSE, MODES };
enum { T_VARIANT, T_MODE = T_VARIANT + VARIANTS, T_GROUND = T_MODE + MODES, T_NO_PAD = T_GROUND + GROUNDS, T_NO_HAPTICS, T_GONE, TEXTS };
static char text[TEXTS][160] = {
    "1 softer", "2 the game's", "3 firmer", "steps", "climbing", "horse",
    "soil", "grass", "sand and snow", "stone", "wood", "metal", "water",
    "No DualSense found: connect it by USB and close the game.", "The DualSense's haptics did not open: ",
    "The controller was disconnected.",
};
static const unsigned ground_material[GROUNDS] = {MATERIAL_SOIL, MATERIAL_GRASS, MATERIAL_SAND, MATERIAL_STONE,
                                                  MATERIAL_WOOD, MATERIAL_METAL, MATERIAL_WATER};

static void read_texts(const char *path) {
    FILE *f = fopen(path, "r");
    for (int i = 0; f && i < TEXTS && fgets(text[i], sizeof text[i], f); i++) text[i][strcspn(text[i], "\r\n")] = 0;
    if (f) fclose(f);
}

static void read_settings(const char *path) {  // the player's own strengths, so that it feels as in the game
    FILE *f = fopen(path, "r");
    char line[512];
    while (f && fgets(line, sizeof line, f)) {
        int v;
        if (sscanf(line, " rumble_strength = %d", &v) == 1) g_settings.rumble_strength = v;
        if (sscanf(line, " haptics_strength = %d", &v) == 1) g_settings.haptics_strength = v;
        if (sscanf(line, " haptics_steps = %d", &v) == 1) g_settings.haptics_steps = v;
        sscanf(line, " haptics_side_gain = %f,%f", &g_settings.haptics_side_gain[0], &g_settings.haptics_side_gain[1]);
    }
    if (f) fclose(f);
}

static void set_variant(int v) {
    static Effect game[DS_EFFECT_COUNT];
    static const float amp[VARIANTS] = {.65f, 1, 1.8f}, length[VARIANTS] = {1.15f, 1, .8f};
    if (!game[0].name) memcpy(game, table, sizeof game);
    for (int e = DS_EFFECT_STEP_SOIL; e <= DS_EFFECT_HOOF_WOOD; e++) {
        table[e].amp = game[e].amp * amp[v];
        table[e].attack = game[e].attack * length[v];
        table[e].decay = game[e].decay * length[v];
    }
}

// Seconds from one step to the next, as logged in play: 435 ms walking slowly, 350 briskly, 266 running, 230 sprinting.
static float pace(float speed) {
    static const float v[] = {.05f, .119f, .18f, .25f}, s[] = {.435f, .35f, .266f, .23f};
    if (speed <= v[0]) return s[0];
    for (int i = 1; i < 4; i++)
        if (speed <= v[i]) return s[i - 1] + (s[i] - s[i - 1]) * (speed - v[i - 1]) / (v[i] - v[i - 1]);
    return s[3];
}

static uint64_t horse[2], riding[2];
static int beat;  // which foot, hand or hoof is next

// Sends the next contact, and returns the seconds until the one after it.
static float contact(int mode, int ground, float speed) {
    HapticContact k = {.material_b = ground_material[ground], .speed = speed, .is_link = true};
    int n = beat++;
    if (mode == HORSE) {
        k.type = CONTACT_HORSE_STEP, k.limb = 0xc + (n & 1), k.actor_at = riding[1] = (uint64_t)(uintptr_t)horse;
        effects_movement_ride((uint64_t)(uintptr_t)riding);
        effects_movement_other(&k);
        return .3f - .19f * fminf(speed / .4f, 1);  // (a walk's hooves to a gallop's: a guess, not logged)
    }
    if (mode == CLIMBING) {  // a hand, the other side's foot 100 ms later, and then the other two
        static const unsigned limb[4] = {CONTACT_HAND_R, CONTACT_FOOT_L, CONTACT_HAND_L, CONTACT_FOOT_R};
        k.type = CONTACT_PLAYER_CLIMB, k.limb = limb[n & 3], k.climb = 2;
        effects_movement_contact(&k);
        return n & 1 ? .4f : .1f;
    }
    k.type = CONTACT_PLAYER_STEP, k.limb = n & 1 ? CONTACT_FOOT_R : CONTACT_FOOT_L;
    effects_movement_contact(&k);
    return pace(speed);
}

static SDL_Gamepad *open_pad(void) {
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    SDL_Gamepad *pad = NULL;
    for (int i = 0; ids && i < n && !pad; i++)
        if (SDL_GetGamepadTypeForID(ids[i]) == SDL_GAMEPAD_TYPE_PS5) pad = SDL_OpenGamepad(ids[i]);
    SDL_free(ids);
    return pad;
}

// Keeps the output open and at the settings' strength, as vibration_update does; false: no haptics.
static bool refresh(SDL_Gamepad *pad) {
    bool on = ds_haptics_out_update(pad);
    ds_effects_set_live(on);
    ds_effects_set_gain((float)(g_settings.rumble_strength * g_settings.haptics_strength) / 10000.0f,
                        (float)g_settings.haptics_steps / 100.0f);
    return on;
}

static int play(SDL_Gamepad *pad) {
    int variant = 1, mode = STEPS, ground = 0;
    double next = 0;
    bool shown = false;
    for (;;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) return 0;
            if (e.type == SDL_EVENT_GAMEPAD_REMOVED && e.gdevice.which == SDL_GetGamepadID(pad)) {
                printf("\n%s\n", text[T_GONE]);
                return 1;
            }
            if (e.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN) continue;
            switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_START: putchar('\n'); return 0;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: variant = (variant + VARIANTS - 1) % VARIANTS; break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: variant = (variant + 1) % VARIANTS; break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: ground = (ground + 1) % GROUNDS; break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: ground = (ground + GROUNDS - 1) % GROUNDS; break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: mode = (mode + 1) % MODES; break;
            default: continue;
            }
            shown = false;
        }
        if (!shown) {
            set_variant(variant);
            printf("\r\033[K  %s  |  %s  |  %s", text[T_VARIANT + variant], text[T_MODE + mode],
                    mode == CLIMBING ? "-" : text[T_GROUND + ground]);
            shown = true;
        }
        if (!refresh(pad)) {
            printf("\n%s%s\n", text[T_NO_HAPTICS], ds_haptics_out_status());
            return 1;
        }
        float x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
        float y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f, push = fminf(sqrtf(x * x + y * y), 1);
        double now = (double)SDL_GetTicksNS() / 1e9;
        if (push > .25f && now >= next) {
            float v = (push - .25f) / .75f;
            bool sprint = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST);
            next = now + contact(mode, ground, mode == HORSE ? .05f + (sprint ? .4f : .3f * v) : sprint ? .27f : .05f + .13f * v);
        }
        SDL_Delay(2);
    }
}

// ---- measure
typedef struct { double t; float v[3]; } Sample;
static Sample samples[20000];
static int nsamples;
#define FOLD_S .23f     // one step, up to the next one of a sprint ...
#define LATENCY_S .06f  // ... from a little before it reaches the actuators (some 90 ms after the contact, measured)
#define RMS_S .012      // the envelope's window: a few samples
enum { REPEAT = 8, BINS = 58 };

static void listen_until(double t) {
    while ((double)SDL_GetTicksNS() / 1e9 < t) {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_GAMEPAD_SENSOR_UPDATE && e.gsensor.sensor == SDL_SENSOR_ACCEL && nsamples < 20000) {
                samples[nsamples].t = (double)e.gsensor.timestamp / 1e9;
                memcpy(samples[nsamples++].v, e.gsensor.data, sizeof samples[0].v);
            }
        SDL_Delay(1);
    }
}

// RMS of the samples around t, without their mean.
static float level_at(const float mean[3], double t) {
    double sum = 0;
    int n = 0;
    for (int i = 0; i < nsamples; i++) {
        if (fabs(samples[i].t - t) > RMS_S) continue;
        for (int k = 0; k < 3; k++) sum += (samples[i].v[k] - mean[k]) * (samples[i].v[k] - mean[k]);
        n++;
    }
    return n ? (float)sqrt(sum / n) : 0;
}

static int measure(SDL_Gamepad *pad, const char *csv) {
    static const struct { const char *name; int mode, ground; float speed; } plan[] = {
        {"walk soil", STEPS, 0, .119f}, {"walk grass", STEPS, 1, .119f}, {"walk sand", STEPS, 2, .119f},
        {"walk stone", STEPS, 3, .119f}, {"walk wood", STEPS, 4, .119f}, {"walk metal", STEPS, 5, .119f},
        {"walk water", STEPS, 6, .119f}, {"sprint grass", STEPS, 1, .27f}, {"sprint stone", STEPS, 3, .27f},
        {"climb", CLIMBING, 0, 0}, {"horse soil", HORSE, 0, .1f}, {"horse stone", HORSE, 3, .1f},
    };
    if (!SDL_SetGamepadSensorEnabled(pad, SDL_SENSOR_ACCEL, true)) return 1;
    FILE *f = csv ? fopen(csv, "w") : NULL;
    if (f) fprintf(f, "name,ms,rms\n");
    printf("%-14s %9s %8s %9s %9s   (m/s^2 RMS, median of %d; rest is what is left before the next one)\n", "", "peak", "rise ms",
            "length ms", "rest", REPEAT);
    for (int i = 0; i < 30; i++) { refresh(pad); listen_until((double)SDL_GetTicksNS() / 1e9 + .01); }
    for (int p = 0; p < (int)SDL_arraysize(plan); p++) {
        double at[REPEAT];
        nsamples = 0;
        double t = (double)SDL_GetTicksNS() / 1e9 + .1;
        for (int i = 0; i < REPEAT; i++) {
            listen_until(t);
            if (!refresh(pad)) return 1;
            at[i] = (double)SDL_GetTicksNS() / 1e9;
            float wait = contact(plan[p].mode, plan[p].ground, plan[p].speed);
            t = at[i] + wait;
        }
        listen_until(t + .3);
        float mean[3] = {0};
        for (int i = 0; i < nsamples; i++) for (int k = 0; k < 3; k++) mean[k] += samples[i].v[k] / (float)nsamples;
        float fold[BINS];
        for (int b = 0; b < BINS; b++) {  // the median step
            float v[REPEAT];
            for (int i = 0; i < REPEAT; i++) {
                float x = level_at(mean, at[i] + LATENCY_S + FOLD_S * b / BINS);
                int j = i;
                while (j > 0 && v[j - 1] > x) v[j] = v[j - 1], j--;
                v[j] = x;
            }
            fold[b] = (v[REPEAT / 2 - 1] + v[REPEAT / 2]) / 2;
            if (f) fprintf(f, "%s,%.0f,%.4f\n", plan[p].name, FOLD_S * 1000 * b / BINS, fold[b]);
        }
        int top = 0, a, b;
        for (int i = 1; i < BINS; i++) if (fold[i] > fold[top]) top = i;
        for (a = top; a > 0 && fold[a - 1] > fold[top] * .3f; a--) {}
        for (b = top; b < BINS - 1 && fold[b + 1] > fold[top] * .3f; b++) {}
        float bin = FOLD_S * 1000 / BINS;
        printf("%-14s %9.3f %8.0f %9.0f %9.3f\n", plan[p].name, fold[top], (float)(top - a) * bin, (float)(b - a) * bin,
                fold[BINS - 1]);
        listen_until((double)SDL_GetTicksNS() / 1e9 + .3);
    }
    if (f) fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    bool measuring = argc > 1 && !strcmp(argv[1], "measure");
    for (int i = 1; !measuring && i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "-s")) read_settings(argv[i + 1]);
        if (!strcmp(argv[i], "-t")) read_texts(argv[i + 1]);
    }
    setvbuf(stdout, NULL, _IONBF, 0);  // (a line that is rewritten)
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) return printf("SDL: %s\n", SDL_GetError()), 1;
    SDL_Delay(500);  // (the controllers show up)
    SDL_UpdateGamepads();
    SDL_Gamepad *pad = open_pad();
    if (!pad) return printf("%s\n", text[T_NO_PAD]), 1;
    int rc = measuring ? measure(pad, argc > 2 ? argv[2] : NULL) : play(pad);
    ds_effects_set_live(false);
    SDL_Delay(50);
    ds_haptics_out_pad_closed(pad);
    SDL_CloseGamepad(pad);
    SDL_Quit();
    return rc;
}
