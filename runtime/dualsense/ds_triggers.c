// Adaptive triggers (ds_triggers.h).
#include "ds_triggers.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

#include "../hle.h"
#include "../settings.h"
#include "ds_haptics_out.h"

extern bool framepace_paused(void);     // runtime/hle/framepace.c: reads the game's memory, so on its threads only
extern bool menu_input_captured(void);  // runtime/ui/menu.mm

enum { RESIST = 1, VIBRATE = 2, SLOPE = 3 };  // (a slope: its last strength from bit 12 on, and from bit 16 the zone it is cut at)
enum { SEND_GAP_MS = 30 };  // (SDL writes at most one report every 10 ms, the rumble's included)

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static DsTriggerEffect pack(int mode, int zone, int strength, int hz) {
    if (strength <= 0) return DS_TRIGGER_OFF;
    return (DsTriggerEffect)(mode | clamp(zone, 0, 9) << 4 | clamp(strength, 1, DS_TRIGGER_MAX_STRENGTH) << 8 | hz << 16);
}
DsTriggerEffect ds_trigger_resist(int zone, int strength) { return pack(RESIST, zone, strength, 0); }
DsTriggerEffect ds_trigger_vibrate(int zone, int strength, int hz) { return pack(VIBRATE, zone, strength, clamp(hz, 1, 255)); }

DsTriggerEffect ds_trigger_slope(int zone, int from, int to) {
    return (DsTriggerEffect)(SLOPE | clamp(zone, 0, 8) << 4 | clamp(from, 1, 8) << 8 | clamp(to, 1, 8) << 12);
}

// The firmware's zone modes: 0x05 off, 0x21 resistance, 0x26 vibration. A bit per zone, then three per zone of force.
void ds_trigger_encode(DsTriggerEffect e, uint8_t out[11]) {
    int mode = e & 15, first = e >> 4 & 15, strength = e >> 8 & 15;
    int rise = mode == SLOPE ? (int)(e >> 12 & 15) - strength : 0, cut = mode == SLOPE ? (int)(e >> 16) : 0;
    uint32_t zones = 0, forces = 0;
    memset(out, 0, 11);
    out[0] = mode == RESIST || mode == SLOPE ? 0x21 : mode == VIBRATE ? 0x26 : 0x05;
    if (out[0] == 0x05) return;
    for (int z = cut > first ? cut : first; z < 10; z++) {
        int here = strength + (rise ? (int)lroundf((float)(rise * (z - first)) / (float)(9 - first)) : 0);
        zones |= 1u << z, forces |= (uint32_t)(here - 1) << (3 * z);
    }
    for (int i = 0; i < 2; i++) out[1 + i] = (uint8_t)(zones >> (8 * i));
    for (int i = 0; i < 4; i++) out[3 + i] = (uint8_t)(forces >> (8 * i));
    if (mode == VIBRATE) out[9] = (uint8_t)(e >> 16);
}

static _Atomic uint64_t held[DS_TRIGGER_COUNT];  // the effect, and above it when it runs out (SDL_GetTicks, low 32 bits)

void ds_trigger_hold(DsTrigger t, DsTriggerEffect e) {
    if ((unsigned)t >= DS_TRIGGER_COUNT) return;
    if (e && framepace_paused()) e = DS_TRIGGER_OFF;
    atomic_store(&held[t], (uint64_t)(uint32_t)(SDL_GetTicks() + DS_TRIGGER_HOLD_MS) << 32 | e);
}

static DsTriggerEffect wanted(int t, uint64_t now) {
    uint64_t h = atomic_load(&held[t]);
    return (int32_t)((uint32_t)(h >> 32) - (uint32_t)now) > 0 ? (DsTriggerEffect)h : DS_TRIGGER_OFF;
}

// An effect from a zone before the press point is for a finger at rest. Once the trigger is pressed it moves past that
// point, so that it can never let go of a held button. A slope stays whole until the finger is in the zones that are
// left, so that no gap is felt on the way in, and keeps their strengths.
static DsTriggerEffect past_press(SDL_Gamepad *pad, int t, DsTriggerEffect e) {
    static bool past[DS_TRIGGER_COUNT];
    SDL_GamepadAxis axis = t == DS_TRIGGER_L2 ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    int at = SDL_GetGamepadAxis(pad, axis);
    bool slope = (e & 15) == SLOPE;
    past[t] = at >= (slope && !past[t] ? 21000 : 13000);  // (of 32767; zone 6 starts at 19660)
    if (!e || !past[t] || (int)(e >> 4 & 15) >= DS_TRIGGER_PAST_PRESS) return e;
    return slope ? e | DS_TRIGGER_PAST_PRESS << 16 : (e & ~0xf0u) | DS_TRIGGER_PAST_PRESS << 4;
}

// ---- The event thread's, but for the end: exit may come from one of the game's threads.
static pthread_mutex_t pad_lock = PTHREAD_MUTEX_INITIALIZER;  // (over everything below)
static SDL_Gamepad *cur, *failed;
static DsTriggerEffect sent[DS_TRIGGER_COUNT];
static uint64_t sent_ms;
static bool known;  // (a game that crashed may have left them stiff: the first report goes out even with nothing to do)
static bool ended;
static bool dualsense;  // cur is one
static atomic_bool in_use;  // (any thread reads it)

bool ds_triggers_in_use(void) { return atomic_load_explicit(&in_use, memory_order_relaxed); }

static void note(int t, DsTriggerEffect e) {
    if (!ENV("SAVAGEWIND_HAPTICS_EVENTS")) return;
    const char *name = t == DS_TRIGGER_L2 ? "L2" : "R2";
    int mode = e & 15, zone = e >> 4 & 15, strength = e >> 8 & 15;
    if (mode == RESIST) LOG("[triggers] %s resistance %d from zone %d\n", name, strength, zone);
    else if (mode == SLOPE) LOG("[triggers] %s slope %d to %d from zone %d%s\n", name, strength, (int)(e >> 12 & 15), zone, e >> 16 ? ", pressed" : "");
    else if (mode == VIBRATE) LOG("[triggers] %s vibration %d at %d Hz from zone %d\n", name, strength, (int)(e >> 16), zone);
    else LOG("[triggers] %s loose\n", name);
}

// The body of the DualSense's output report, as SDL_SendGamepadEffect takes it (SDL's DS5EffectsState_t). Only what the
// first byte names is applied: 0x04 the right trigger, 0x08 the left one.
static bool send(SDL_Gamepad *pad, const DsTriggerEffect want[DS_TRIGGER_COUNT]) {
    uint8_t report[47] = {0x04 | 0x08};
    ds_trigger_encode(want[DS_TRIGGER_R2], report + 10);
    ds_trigger_encode(want[DS_TRIGGER_L2], report + 21);
    if (!SDL_SendGamepadEffect(pad, report, sizeof report)) {
        LOG("[triggers] adaptive triggers unavailable: %s\n", SDL_GetError());
        failed = pad;
        return false;
    }
    known = true;
    for (int t = 0; t < DS_TRIGGER_COUNT; t++) {
        if (want[t] != sent[t]) note(t, want[t]);
        sent[t] = want[t];
    }
    return true;
}

static bool update(SDL_Gamepad *pad, bool live, bool motors) {  // are they in use?
    if (pad != cur) {  // (the last one was let go of first: pad_use)
        cur = pad;
        memset(sent, 0, sizeof sent);
        sent_ms = 0;
        known = false;
        dualsense = pad && ds_haptics_is_dualsense(pad);
    }
    if (!pad || !dualsense || pad == failed || ended) return false;
    motors = motors && live;  // (not live: they are being stopped too, and this pad may not be seen again)
    live = live && g_settings.adaptive_triggers && !menu_input_captured();
    uint64_t now = SDL_GetTicks();
    DsTriggerEffect want[DS_TRIGGER_COUNT];
    bool changed = live && !known, loosen = false;
    for (int t = 0; t < DS_TRIGGER_COUNT; t++) {
        want[t] = live ? past_press(pad, t, wanted(t, now)) : DS_TRIGGER_OFF;
        changed |= want[t] != sent[t];
        loosen |= sent[t] && !want[t];
    }
    if (!changed || motors || (!loosen && now - sent_ms < SEND_GAP_MS)) return live;
    sent_ms = now;
    return send(pad, want) && live;
}

void ds_triggers_update(SDL_Gamepad *pad, bool live, bool motors) {
    pthread_mutex_lock(&pad_lock);
    atomic_store(&in_use, update(pad, live, motors));
    pthread_mutex_unlock(&pad_lock);
}

void ds_triggers_pad_closed(SDL_Gamepad *pad) {
    pthread_mutex_lock(&pad_lock);
    if (pad && pad == failed) failed = NULL;
    if (pad && pad == cur) {
        cur = NULL;
        atomic_store(&in_use, false);
    }
    pthread_mutex_unlock(&pad_lock);
}

void ds_triggers_shutdown(void) {
    static const DsTriggerEffect loose[DS_TRIGGER_COUNT];
    pthread_mutex_lock(&pad_lock);
    bool sending = cur && !ended && (sent[DS_TRIGGER_L2] || sent[DS_TRIGGER_R2]) && send(cur, loose);
    atomic_store(&in_use, false);
    ended = true;  // (before the wait: the event thread may still be running)
    pthread_mutex_unlock(&pad_lock);
    if (sending) SDL_Delay(40);  // (SDL's own thread writes it, and drops what is left when the process ends)
}
