// DualSense haptics output (docs/dualsense/motor.md): when the controller in use is a DualSense connected by USB, its
// 4-channel audio endpoint gets its own SDL audio stream (48 kHz, float, 4 channels), filled from hd_haptics_render on
// SDL's audio thread. Otherwise (Bluetooth, another controller, no endpoint, an error, or Vibration mode: Classic)
// runtime/hle/vibration.c keeps SDL_RumbleGamepad. The stream is not the game's audio: SAVAGEWIND_NO_AUDIO, the volume
// and Mute in background do not touch it.
//
// Threads: ds_haptics_out_update / ds_haptics_out_pad_closed on the SDL event thread (vibration_update /
// vibration_pad_closed); ds_haptics_out_feed / ds_haptics_out_silence / ds_haptics_out_set_gain from any thread;
// ds_haptics_out_status from any thread (the menus).
#pragma once
#include <stdbool.h>

#include "../vibration.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SDL_Gamepad SDL_Gamepad;

// Why the haptics are (or are not) in use: the menu's "Now:" and the [haptics] log lines.
typedef enum {
    DS_HAPTICS_OFF_SETTING,      // Vibration mode: Classic
    DS_HAPTICS_OFF_NO_PAD,       // no controller in use
    DS_HAPTICS_OFF_NOT_DUALSENSE,
    DS_HAPTICS_OFF_BLUETOOTH,    // a DualSense over Bluetooth has no audio endpoint
    DS_HAPTICS_OFF_NO_ENDPOINT,  // a USB DualSense, but no 4-channel DualSense audio device (yet)
    DS_HAPTICS_OFF_OPEN_FAILED,
    DS_HAPTICS_ON,
} DsHapticsState;

// Before any device: what to do with this controller (the parts that need no audio device).
typedef struct {
    bool present, dualsense, wireless;
} DsHapticsPad;
DsHapticsState ds_haptics_pad_state(int vibration_mode, DsHapticsPad pad);
// A playback device that is a DualSense's haptics endpoint: its name has "DualSense" or "Wireless Controller" (any
// case; Windows calls it "Speakers (DualSense Wireless Controller)") and it has exactly 4 channels.
bool ds_haptics_device_matches(const char *name, int channels);
const char *ds_haptics_state_text(DsHapticsState s);
bool ds_haptics_is_dualsense(SDL_Gamepad *pad);  // (or a DualSense Edge)

// Opens, keeps or closes the haptics stream for pad (NULL: none) and the current settings; cheap enough to call on
// every event (device lists are read at most every second or two). true: the haptics play this pad's vibration, so
// the caller must not also drive its motors.
bool ds_haptics_out_update(SDL_Gamepad *pad);
void ds_haptics_out_pad_closed(SDL_Gamepad *pad);
// New value for a side (0 left Joy-Con, 1 right), stamped with SDL_GetTicks: the audio thread silences a side not
// refreshed for DS_HAPTICS_LEASE_S, as SDL_RumbleGamepad's duration does for the motors.
void ds_haptics_out_feed(int side, const VibrationValue *value);
void ds_haptics_out_silence(void);
void ds_haptics_out_set_gain(float gain);  // 0.5 = the game's own (hd_haptics' default)
bool ds_haptics_out_active(void);
DsHapticsState ds_haptics_out_state(void);
const char *ds_haptics_out_status(void);  // "DualSense haptics (<device>)" or "classic rumble (<reason>)"

#define DS_HAPTICS_LEASE_S 0.1
#define DS_HAPTICS_RATE 48000
#define DS_HAPTICS_CHANNELS 4
#define DS_HAPTICS_BUFFER_FRAMES 256  // 5.3 ms per device period at 48 kHz

#ifdef __cplusplus
}
#endif
