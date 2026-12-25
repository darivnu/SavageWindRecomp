// Adaptive triggers: the DualSense's L2 and R2 push back or shake while a game event asks for it
// (docs/dualsense/gatillos.md). Over USB and Bluetooth, with the haptics or the motors; adaptive_triggers = 0 turns them
// off. Every report sent carries the triggers alone: the light bar, the player LEDs and the haptics mode stay as they are.
//
//     ds_trigger_hold(DS_TRIGGER_R2, ds_trigger_resist(6, 3));   // call it every game frame while it lasts
//     ds_trigger_hold(DS_TRIGGER_R2, DS_TRIGGER_OFF);            // loose now, without waiting for it to run out
//
// ds_trigger_hold may be called from any guest thread: it never blocks or does I/O. A trigger nobody asks for any more
// goes loose by itself, so nothing can leave one stiff. SAVAGEWIND_HAPTICS_EVENTS=1 logs every change sent.
//
// The trigger's travel is ten zones, 0 (loose) to 9 (fully pressed). The game reads L2 / R2 as pressed from half way
// (runtime/hle/input.c): a resistance from DS_TRIGGER_PAST_PRESS on can never push the finger back over that point and
// let go of the button; one from an earlier zone moves there by itself once the trigger is pressed. Strengths are
// 1..8; DS_TRIGGER_MAX_STRENGTH is the most a steady effect gets, so that the trigger always reaches its end. A slope may
// end at 8: it gets there little by little.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct SDL_Gamepad SDL_Gamepad;

typedef enum { DS_TRIGGER_L2, DS_TRIGGER_R2, DS_TRIGGER_COUNT } DsTrigger;
#define DS_TRIGGER_PAST_PRESS 6
#define DS_TRIGGER_MAX_STRENGTH 6
#define DS_TRIGGER_HOLD_MS 150

typedef uint32_t DsTriggerEffect;  // packed, so that it is passed on atomically: made by the functions below
#define DS_TRIGGER_OFF ((DsTriggerEffect)0)
DsTriggerEffect ds_trigger_resist(int zone, int strength);           // pushes back from zone on
DsTriggerEffect ds_trigger_vibrate(int zone, int strength, int hz);  // shakes from zone on
DsTriggerEffect ds_trigger_slope(int zone, int from, int to);        // a spring: pushes back with from at zone, to at the end

void ds_trigger_hold(DsTrigger t, DsTriggerEffect e);
// Whether what is held reaches a trigger now: a DualSense that takes the reports, the setting on, and the game with the
// controller. Anything that costs time to work out an effect asks first. From any thread.
bool ds_triggers_in_use(void);

// ---- For runtime/hle/vibration.c, on the SDL event thread (ds_triggers_shutdown: any).
// live: the game has the controller. motors: SDL's rumble is on; while live, changes wait, as a report without
// it would stop it.
void ds_triggers_update(SDL_Gamepad *pad, bool live, bool motors);
void ds_triggers_pad_closed(SDL_Gamepad *pad);
void ds_triggers_shutdown(void);  // the game ends: both loose, and time for the report to go out

// The 11 bytes of e in the controller's output report.
void ds_trigger_encode(DsTriggerEffect e, uint8_t out[11]);
