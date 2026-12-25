// Haptic effects of our own, on top of the game's vibration: a game event plays one on the DualSense's actuators
// (docs/dualsense/efectos.md). Only while the DualSense haptics are playing; never on the motors (Classic).
//
//     ds_effect_play(DS_EFFECT_HIT_SWORD, 1.0f, 0.3f);   // a one-shot: a hit, a step
//     ds_effect_hold(DS_EFFECT_SPIN_CHARGE, .5f, 1, 1 + t);  // a lasting one: call it every game frame while it lasts
//
// Both may be called from any thread, guest threads included: they never block, allocate or do I/O (the optional log
// aside), and they do nothing while the effects are off (haptics_effects = 0, Classic, no focus, paused).
// SAVAGEWIND_HAPTICS_EVENTS=1 logs every call, also the ones that do not play and why.
// Effects are data: ds_effects_table.h.
#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
#define X(name, ...) DS_EFFECT_##name,
#include "ds_effects_table.h"
#undef X
    DS_EFFECT_COUNT
} DsEffect;

// intensity: 0..1 (more is clamped) of the effect's own amplitude. side: -1 left actuator only, 0 both, 1 right only;
// in between, the far side fades. Unknown or non-finite values: nothing plays.
void ds_effect_play(DsEffect effect, float intensity, float side);
// The same effect again before DS_EFFECT_HOLD_S only updates its intensity, side and pitch, without a new attack. It
// fades out by itself (the table's decay) once the calls stop: nothing to switch off. pitch multiplies the table's
// frequency (0.5..2, 1 as it is): an engine or the wind rising with the speed.
void ds_effect_hold(DsEffect effect, float intensity, float side, float pitch);
#define DS_EFFECT_HOLD_S 0.1

// ---- For the haptics output only (ds_haptics_out.c, vibration.c), not for the game's hooks.
void ds_effects_set_live(bool live);  // false: new effects are dropped and the ones playing fade out in a few ms
void ds_effects_set_gain(float gain, float steps);  // Rumble x Haptics strength, and haptics_steps: 1 at 100 %
void ds_effects_reset(void);           // nothing left to play: only while the audio stream is stopped
// Audio thread: adds frames samples of every playing effect to each side.
void ds_effects_mix(float *left, float *right, int frames, float sample_rate);

#ifdef __cplusplus
}
#endif
