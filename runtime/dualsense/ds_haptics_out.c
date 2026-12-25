// DualSense haptics output: the haptics endpoint of a USB DualSense as its own SDL audio stream (ds_haptics_out.h).
#include "ds_haptics_out.h"

#include <SDL3/SDL.h>
#include <ctype.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../hle.h"
#include "../settings.h"
#include "ds_effects.h"
#include "hd_haptics.h"

enum { SONY_VENDOR = 0x054c, DUALSENSE_PRODUCT = 0x0ce6, DUALSENSE_EDGE_PRODUCT = 0x0df2 };
enum { RESCAN_MS = 2000, CHECK_MS = 1000 };

static HdHaptics haptics;
static atomic_bool ready;  // haptics initialized: feeds before that are dropped
static atomic_bool active;
static _Atomic int map_left = HAPTICS_MAP_LEFT_DEFAULT, map_right = HAPTICS_MAP_RIGHT_DEFAULT;
static _Atomic int state = DS_HAPTICS_OFF_NO_PAD;
static char device_name[128];  // written on the event thread before state becomes DS_HAPTICS_ON

// Event thread only.
static SDL_Gamepad *cur_pad;
static SDL_AudioStream *stream;
static SDL_AudioDeviceID open_device;  // the physical device opened
static uint64_t next_scan_ms, next_check_ms;
static int logged_state = -1;
static SDL_Gamepad *logged_pad;

static bool has_word(const char *name, const char *word) {
    for (const char *p = name; *p; p++) {
        size_t i = 0;
        while (word[i] && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)word[i])) i++;
        if (!word[i]) return true;
    }
    return false;
}

bool ds_haptics_device_matches(const char *name, int channels) {
    return name && channels == DS_HAPTICS_CHANNELS && (has_word(name, "dualsense") || has_word(name, "wireless controller"));
}

DsHapticsState ds_haptics_pad_state(int vibration_mode, DsHapticsPad pad) {
    if (vibration_mode != VIBRATION_MODE_HAPTICS) return DS_HAPTICS_OFF_SETTING;
    if (!pad.present) return DS_HAPTICS_OFF_NO_PAD;
    if (!pad.dualsense) return DS_HAPTICS_OFF_NOT_DUALSENSE;
    if (pad.wireless) return DS_HAPTICS_OFF_BLUETOOTH;
    return DS_HAPTICS_OFF_NO_ENDPOINT;  // (until a device is found and opened)
}

const char *ds_haptics_state_text(DsHapticsState s) {
    switch (s) {
    case DS_HAPTICS_OFF_SETTING: return "Vibration mode is Classic";
    case DS_HAPTICS_OFF_NO_PAD: return "no controller";
    case DS_HAPTICS_OFF_NOT_DUALSENSE: return "the controller is not a DualSense";
    case DS_HAPTICS_OFF_BLUETOOTH: return "the DualSense is on Bluetooth, which has no haptics audio";
    case DS_HAPTICS_OFF_NO_ENDPOINT: return "no 4-channel DualSense audio device";
    case DS_HAPTICS_OFF_OPEN_FAILED: return "the DualSense audio device did not open";
    case DS_HAPTICS_ON: return "DualSense haptics";
    }
    return "?";
}

DsHapticsState ds_haptics_out_state(void) { return (DsHapticsState)atomic_load(&state); }

const char *ds_haptics_out_status(void) {
    static _Thread_local char buf[192];
    DsHapticsState s = ds_haptics_out_state();
    if (s == DS_HAPTICS_ON) snprintf(buf, sizeof buf, "DualSense haptics (%s)", device_name);
    else snprintf(buf, sizeof buf, "classic rumble (%s)", ds_haptics_state_text(s));
    return buf;
}

bool ds_haptics_out_active(void) { return atomic_load(&active); }

_Static_assert(HAPTICS_CURVE_MAX == HD_HAPTICS_CURVE_MAX, "settings.h's curve size");

// The ini's tuning keys as the core's parameters (sanitized there: a bad curve becomes flat, a bad gain or frequency scale 1).
static void ds_haptics_params(HdHapticsParams *p) {
    hd_haptics_default_params(p);
    p->sample_rate = DS_HAPTICS_RATE;
    p->low_gain = g_settings.haptics_low_gain;
    p->high_gain = g_settings.haptics_high_gain;
    p->low_freq_scale = g_settings.haptics_low_freq_scale;
    p->side_gain[0] = g_settings.haptics_side_gain[0];
    p->side_gain[1] = g_settings.haptics_side_gain[1];
    p->curve_points = g_settings.haptics_curve_points;
    for (int i = 0; i < HAPTICS_CURVE_MAX; i++) {
        p->curve_hz[i] = g_settings.haptics_curve_hz[i];
        p->curve_gain[i] = g_settings.haptics_curve_gain[i];
    }
}

static void init_once(void) {
    if (atomic_load(&ready)) return;
    hd_haptics_init(&haptics, NULL);  // (48 kHz: DS_HAPTICS_RATE)
    hd_haptics_set_mix(&haptics, ds_effects_mix);
    atomic_store(&ready, true);
}

void ds_haptics_out_feed(int side, const VibrationValue *value) {
    if (!atomic_load(&ready) || !value) return;
    hd_haptics_set(&haptics, side, value, (double)SDL_GetTicks() / 1000.0);
}

void ds_haptics_out_silence(void) {
    static const VibrationValue rest = {0, HD_HAPTICS_LOW_REST_HZ, 0, HD_HAPTICS_HIGH_REST_HZ};
    for (int s = 0; s < 2; s++) ds_haptics_out_feed(s, &rest);
}

void ds_haptics_out_set_gain(float gain) {
    if (atomic_load(&ready)) hd_haptics_set_gain(&haptics, gain);
}

// SAVAGEWIND_HAPTICS_TEST=1: after the stream opens, a 60 Hz pulse at full scale on each actuator, left then right,
// written over the game's output and past every gain: whether the output works at all, without playing.
enum { TEST_WAIT = DS_HAPTICS_RATE / 2, TEST_PULSE = DS_HAPTICS_RATE * 3 / 10, TEST_PERIOD = DS_HAPTICS_RATE / 2,
       TEST_END = TEST_WAIT + 2 * TEST_PERIOD };
static int test_pos = TEST_END;  // frames since the stream opened: set before it runs, then the audio thread's

static void test_pulse(float *out, int frames, HdHapticsMap map) {
    int ch[2] = {map.left, map.right};
    for (int i = 0; i < frames && test_pos < TEST_END; i++, test_pos++) {
        int t = test_pos - TEST_WAIT, side = t / TEST_PERIOD, at = t % TEST_PERIOD;
        if (t < 0 || at >= TEST_PULSE || ch[side] < 0 || ch[side] >= DS_HAPTICS_CHANNELS) continue;
        double x = (double)at / DS_HAPTICS_RATE, fade = sin(3.141592653589793 * at / TEST_PULSE);  // (no clicks)
        out[i * DS_HAPTICS_CHANNELS + ch[side]] = (float)(fade * sin(6.283185307179586 * 60 * x));
    }
}

// SDL's audio thread: render what the device asks for, in small blocks. Never waits on the game: a side the event
// loop stopped refreshing fades out here (the expiry gives up while a writer holds the state; 5 ms later it retries).
static void SDLCALL fill(void *userdata, SDL_AudioStream *st, int additional, int total) {
    (void)userdata; (void)total;
    static float block[DS_HAPTICS_BUFFER_FRAMES * DS_HAPTICS_CHANNELS];
    hd_haptics_try_expire(&haptics, (double)SDL_GetTicks() / 1000.0, DS_HAPTICS_LEASE_S);
    HdHapticsMap map = {atomic_load(&map_left), atomic_load(&map_right)};
    int frames = additional / (int)(DS_HAPTICS_CHANNELS * sizeof(float));
    while (frames > 0) {
        int n = frames < DS_HAPTICS_BUFFER_FRAMES ? frames : DS_HAPTICS_BUFFER_FRAMES;
        hd_haptics_render(&haptics, block, n, DS_HAPTICS_CHANNELS, map);
        test_pulse(block, n, map);
        SDL_PutAudioStreamData(st, block, n * DS_HAPTICS_CHANNELS * (int)sizeof(float));
        frames -= n;
    }
}

static void close_stream(const char *why) {
    if (!stream) return;
    atomic_store(&active, false);
    ds_effects_set_live(false);
    SDL_DestroyAudioStream(stream);  // (waits for a running callback)
    SDL_QuitSubSystem(SDL_INIT_AUDIO);  // (try_open's reference)
    stream = NULL;
    open_device = 0;
    ds_haptics_out_silence();  // (a reopened stream starts from rest)
    LOG("[haptics] closed '%s' (%s)\n", device_name, why);
}

static bool device_listed(SDL_AudioDeviceID id) {
    int n = 0;
    SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&n);
    bool found = false;
    for (int i = 0; ids && i < n && !found; i++) found = ids[i] == id;
    SDL_free(ids);
    return found;
}

static SDL_AudioDeviceID find_endpoint(char *name, size_t size) {
    int n = 0;
    SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&n), pick = 0;
    for (int i = 0; ids && i < n && !pick; i++) {
        SDL_AudioSpec spec;
        int frames;
        const char *dn = SDL_GetAudioDeviceName(ids[i]);
        if (!dn || !SDL_GetAudioDeviceFormat(ids[i], &spec, &frames)) continue;
        if (ds_haptics_device_matches(dn, spec.channels)) {
            pick = ids[i];
            snprintf(name, size, "%s", dn);
        }
    }
    SDL_free(ids);
    return pick;
}

// SAVAGEWIND_NO_AUDIO turns the game's sound off, not the haptics: the audio subsystem is started here as needed.
static DsHapticsState try_open(void) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        LOG("[haptics] SDL audio init failed: %s\n", SDL_GetError());
        return DS_HAPTICS_OFF_OPEN_FAILED;
    }
    char name[sizeof device_name];
    SDL_AudioDeviceID id = find_endpoint(name, sizeof name);
    if (!id) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return DS_HAPTICS_OFF_NO_ENDPOINT;
    }
    init_once();
    HdHapticsParams params;  // (the stream is not running: the parameters may change here)
    ds_haptics_params(&params);
    hd_haptics_configure(&haptics, &params);
    ds_effects_reset();
    // A short device period for low latency; only for this device, the hint is put back at once.
    const char *old = SDL_GetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES);
    char saved[32] = "";
    if (old) snprintf(saved, sizeof saved, "%s", old);
    char frames[16];
    snprintf(frames, sizeof frames, "%d", DS_HAPTICS_BUFFER_FRAMES);
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, frames);
    SDL_AudioSpec spec = {SDL_AUDIO_F32, DS_HAPTICS_CHANNELS, DS_HAPTICS_RATE};
    SDL_AudioStream *st = SDL_OpenAudioDeviceStream(id, &spec, fill, NULL);
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, old ? saved : NULL);
    if (!st) {
        LOG("[haptics] could not open '%s': %s\n", name, SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return DS_HAPTICS_OFF_OPEN_FAILED;
    }
    snprintf(device_name, sizeof device_name, "%s", name);
    stream = st;
    open_device = id;
    ds_haptics_out_silence();
    const char *test = getenv("SAVAGEWIND_HAPTICS_TEST");
    test_pos = test && atoi(test) ? 0 : TEST_END;
    if (!test_pos) LOG("[haptics] test: a 60 Hz pulse on the left actuator, then on the right\n");
    SDL_ResumeAudioStreamDevice(st);
    SDL_AudioSpec dev;
    int dev_frames = 0;
    SDL_GetAudioDeviceFormat(id, &dev, &dev_frames);
    LOG("[haptics] opened '%s': %d Hz, %d channels, %d-frame device buffer, actuators on channels %d and %d\n", name,
        DS_HAPTICS_RATE, DS_HAPTICS_CHANNELS, dev_frames, g_settings.haptics_map[0] + 1, g_settings.haptics_map[1] + 1);
    LOG("[haptics] tuning: band gains %g / %g, low frequency x%g, side gains %g / %g, curve %d points\n",
        haptics.p.low_gain, haptics.p.high_gain, haptics.p.low_freq_scale, haptics.p.side_gain[0], haptics.p.side_gain[1],
        haptics.p.curve_points);
    return DS_HAPTICS_ON;
}

static void note_state(DsHapticsState s, SDL_Gamepad *pad) {
    atomic_store(&state, s);
    if ((int)s == logged_state && pad == logged_pad) return;
    logged_state = (int)s;
    logged_pad = pad;
    if (s == DS_HAPTICS_ON) LOG("[haptics] mode: DualSense haptics on '%s'\n", device_name);
    else LOG("[haptics] mode: classic rumble (%s)\n", ds_haptics_state_text(s));
}

bool ds_haptics_is_dualsense(SDL_Gamepad *pad) {
    uint16_t vendor = SDL_GetGamepadVendor(pad), product = SDL_GetGamepadProduct(pad);
    return SDL_GetGamepadType(pad) == SDL_GAMEPAD_TYPE_PS5 ||
           (vendor == SONY_VENDOR && (product == DUALSENSE_PRODUCT || product == DUALSENSE_EDGE_PRODUCT));
}

static DsHapticsPad describe(SDL_Gamepad *pad) {
    DsHapticsPad d = {pad != NULL, false, false};
    if (!pad) return d;
    d.dualsense = ds_haptics_is_dualsense(pad);
    d.wireless = SDL_GetGamepadConnectionState(pad) == SDL_JOYSTICK_CONNECTION_WIRELESS;
    return d;
}

bool ds_haptics_out_update(SDL_Gamepad *pad) {
    atomic_store(&map_left, g_settings.haptics_map[0]);
    atomic_store(&map_right, g_settings.haptics_map[1]);
    if (atomic_load(&ready)) hd_haptics_set_low_freq_scale(&haptics, g_settings.haptics_low_freq_scale);
    uint64_t now = SDL_GetTicks();
    if (pad != cur_pad) {
        close_stream("controller changed");
        cur_pad = pad;
        next_scan_ms = 0;
    }
    DsHapticsState s = ds_haptics_pad_state(g_settings.vibration_mode, describe(pad));
    if (s != DS_HAPTICS_OFF_NO_ENDPOINT) {  // (not a USB DualSense, or Classic)
        close_stream(ds_haptics_state_text(s));
        next_scan_ms = 0;  // (back to haptics: look for the device at once)
        note_state(s, pad);
        return false;
    }
    if (stream && now >= next_check_ms) {  // (unplugged, or the endpoint went away: look for it again)
        next_check_ms = now + CHECK_MS;
        if (!device_listed(open_device)) {
            close_stream("device removed");
            note_state(DS_HAPTICS_OFF_NO_ENDPOINT, pad);
            next_scan_ms = now + 250;
        }
    }
    if (!stream) {
        if (now < next_scan_ms) return false;  // (the state of the last try stands)
        s = try_open();
        next_scan_ms = now + RESCAN_MS;
        next_check_ms = now + CHECK_MS;
        note_state(s, pad);
        if (s != DS_HAPTICS_ON) return false;
    }
    atomic_store(&active, true);
    note_state(DS_HAPTICS_ON, pad);
    return true;
}

void ds_haptics_out_pad_closed(SDL_Gamepad *pad) {
    if (!pad || pad != cur_pad) return;
    close_stream("controller disconnected");
    cur_pad = NULL;
    note_state(DS_HAPTICS_OFF_NO_PAD, NULL);
}
