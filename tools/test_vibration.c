// Synthetic HID -> SDL checks, with no game files or physical controller. make test-vibration
#include <assert.h>
#include <stdio.h>
#include <time.h>
#include "../runtime/hle/vibration.c"
#include "../runtime/services/hid_set.c"
#include "../runtime/dualsense/ds_haptics_out.c"
#include "../runtime/dualsense/ds_triggers.c"

Settings g_settings = {.rumble = true, .rumble_strength = 100, .vibration_mode = VIBRATION_MODE_HAPTICS,
                       .haptics_strength = 100, .haptics_map = {2, 3}, .haptics_low_gain = 1, .haptics_high_gain = 1,
                       .haptics_low_freq_scale = 1, .haptics_effects = true, .haptics_steps = 100, .adaptive_triggers = true,
                       .haptics_side_gain = {1, 1}};  // (settings.c's defaults, but for a low gain of 1: plain levels to check)

static uint64_t now;
static unsigned calls;
static uint16_t motor_low, motor_high;
static uint32_t duration;
// A DualSense plays no audio haptics while a rumble is on, and plays them again after 0, 0 (measured on one).
static bool audio_blocked;
static unsigned rumble_in_haptics;  // nonzero rumbles started while the haptics play: never
static int rumble_delay_ms;
static atomic_bool rumble_gate, rumble_held;  // gate: the next HID write waits in SDL_RumbleGamepad, and says so
static bool sent_waiting;                     // the rumble that waited behind it went out (.5: 32768)
static void sleep_ms(int ms) {
    struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}
static double mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
}
Uint64 SDL_GetTicks(void) { return now; }
bool SDL_RumbleGamepad(SDL_Gamepad *pad, Uint16 low, Uint16 high, Uint32 ms) {
    assert(pad);
    if ((low || high) && ds_haptics_out_active()) rumble_in_haptics++;
    if (rumble_delay_ms > 0) sleep_ms(rumble_delay_ms);
    while (atomic_load(&rumble_gate)) {
        atomic_store(&rumble_held, true);
        sleep_ms(1);
    }
    if (low == 32768) sent_waiting = true;
    motor_low = low; motor_high = high; duration = ms; calls++;
    audio_blocked = low || high;
    return true;
}
static void update_sync(SDL_Gamepad *pad, bool focused) {
    vibration_update(pad, focused);
    vibration_flush();
}
const char *SDL_GetError(void) { return "test"; }

// A fake SDL for the DualSense haptics output (runtime/dualsense/ds_haptics_out.c): controllers and audio devices.
static SDL_Gamepad *const ds_pad = (SDL_Gamepad *)(uintptr_t)2;  // a DualSense; pad 1 is some other controller
static bool ds_wireless;
Uint16 SDL_GetGamepadVendor(SDL_Gamepad *p) { return p == ds_pad ? 0x054c : 0x045e; }
Uint16 SDL_GetGamepadProduct(SDL_Gamepad *p) { return p == ds_pad ? 0x0ce6 : 0x0b13; }
SDL_GamepadType SDL_GetGamepadType(SDL_Gamepad *p) { return p == ds_pad ? SDL_GAMEPAD_TYPE_PS5 : SDL_GAMEPAD_TYPE_XBOXONE; }
SDL_JoystickConnectionState SDL_GetGamepadConnectionState(SDL_Gamepad *p) {
    (void)p;
    return ds_wireless ? SDL_JOYSTICK_CONNECTION_WIRELESS : SDL_JOYSTICK_CONNECTION_WIRED;
}
typedef struct { SDL_AudioDeviceID id; const char *name; int channels; } FakeDevice;
static FakeDevice devices[4];
static int ndevices, audio_refs;
static bool open_fails;
static SDL_AudioStream *const fake_stream = (SDL_AudioStream *)(uintptr_t)0x5d;
static SDL_AudioStreamCallback stream_cb;
static SDL_AudioSpec stream_spec;
static SDL_AudioDeviceID stream_dev;
static int streams_open;
static float pcm[48000 * 4];
static int pcm_floats;
bool SDL_InitSubSystem(SDL_InitFlags f) { assert(f == SDL_INIT_AUDIO); audio_refs++; return true; }
void SDL_QuitSubSystem(SDL_InitFlags f) { assert(f == SDL_INIT_AUDIO); audio_refs--; assert(audio_refs >= 0); }
SDL_AudioDeviceID *SDL_GetAudioPlaybackDevices(int *count) {
    assert(audio_refs > 0);
    SDL_AudioDeviceID *ids = malloc(sizeof *ids * (ndevices + 1));
    for (int i = 0; i < ndevices; i++) ids[i] = devices[i].id;
    ids[ndevices] = 0;
    *count = ndevices;
    return ids;
}
void SDL_free(void *p) { free(p); }
static FakeDevice *fake_device(SDL_AudioDeviceID id) {
    for (int i = 0; i < ndevices; i++)
        if (devices[i].id == id) return &devices[i];
    return NULL;
}
const char *SDL_GetAudioDeviceName(SDL_AudioDeviceID id) { FakeDevice *d = fake_device(id); return d ? d->name : NULL; }
bool SDL_GetAudioDeviceFormat(SDL_AudioDeviceID id, SDL_AudioSpec *spec, int *frames) {
    FakeDevice *d = fake_device(id);
    if (!d) return false;
    *spec = (SDL_AudioSpec){SDL_AUDIO_F32, d->channels, 48000};
    *frames = 256;
    return true;
}
static char hint[32];
const char *SDL_GetHint(const char *name) { (void)name; return hint[0] ? hint : NULL; }
bool SDL_SetHint(const char *name, const char *value) {
    assert(!strcmp(name, SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES));
    snprintf(hint, sizeof hint, "%s", value ? value : "");
    return true;
}
SDL_AudioStream *SDL_OpenAudioDeviceStream(SDL_AudioDeviceID id, const SDL_AudioSpec *spec, SDL_AudioStreamCallback cb, void *ud) {
    (void)ud;
    assert(!strcmp(hint, "256"));  // (a short device period, only while this device opens)
    if (open_fails) return NULL;
    assert(streams_open == 0);
    streams_open++;
    stream_dev = id; stream_spec = *spec; stream_cb = cb;
    return fake_stream;
}
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream *st) { assert(st == fake_stream); return true; }
void SDL_DestroyAudioStream(SDL_AudioStream *st) { assert(st == fake_stream && streams_open == 1); streams_open--; stream_cb = NULL; }
bool SDL_PutAudioStreamData(SDL_AudioStream *st, const void *buf, int len) {
    assert(st == fake_stream && pcm_floats * 4 + len <= (int)sizeof pcm);
    memcpy(pcm + pcm_floats, buf, (size_t)len);
    pcm_floats += len / 4;
    return true;
}
// The device asks for frames: render them, then the peak of each channel over the last half (past the ramps).
static void pull(int frames, float peak[4]) {
    assert(stream_cb);
    pcm_floats = 0;
    stream_cb(NULL, fake_stream, frames * 16, frames * 16);
    assert(pcm_floats == frames * 4);
    for (int c = 0; c < 4; c++) {
        peak[c] = 0;
        for (int i = frames / 2; i < frames; i++) peak[c] = fmaxf(peak[c], fabsf(pcm[i * 4 + c]));
    }
}
static float pull_peak(void) {  // the loudest sample of the last pull, start included
    float p = 0;
    for (int i = 0; i < pcm_floats; i++) p = fmaxf(p, fabsf(pcm[i]));
    return p;
}
static void set_haptics_test(bool on) {
#ifdef _WIN32  // (setenv is POSIX)
    _putenv_s("SAVAGEWIND_HAPTICS_TEST", on ? "1" : "");
#else
    if (on) setenv("SAVAGEWIND_HAPTICS_TEST", "1", 1);
    else unsetenv("SAVAGEWIND_HAPTICS_TEST");
#endif
}
static bool near(float a, float b) { return fabsf(a - b) < .01f; }

// Unrelated HID / settings dependencies. Keep the returned vibration object callable.
static Service returned_service;
Service *service_new(const char *name, ServiceHandler handler, void *state) {
    returned_service = (Service){.name = name, .handler = handler, .state = state};
    return &returned_service;
}
void ipc_return_object(IpcResp *resp, Service *s) { resp->objects[resp->nobjects++] = s; }
KSharedMem *kernel_create_shared_memory(uint64_t size, void (*on_map)(KSharedMem *), uint32_t *handle) {
    (void)size; (void)on_map; (void)handle; abort();
}
KEvent *kernel_create_event_pair(uint32_t *w, uint32_t *r) { (void)w; (void)r; abort(); }
const char *language_text_code(void) { return "en-US"; }
// The triggers' reports: only the two triggers, never the motors, the lights or the haptics mode.
static uint8_t report[47];
static unsigned reports;
static bool effect_fails, menu_open;
static Sint16 l2_axis, r2_axis;
Sint16 SDL_GetGamepadAxis(SDL_Gamepad *p, SDL_GamepadAxis a) { (void)p; return a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? l2_axis : r2_axis; }
bool SDL_SendGamepadEffect(SDL_Gamepad *p, const void *data, int size) {
    assert(p == ds_pad && size == sizeof report);
    if (effect_fails) return false;
    memcpy(report, data, sizeof report);
    assert(report[0] == 0x0c);
    for (int i = 1; i < size; i++) assert((i >= 10 && i < 32) || !report[i]);
    assert((!motor_low && !motor_high) || (report[10] == 5 && report[21] == 5));  // (it would stop them)
    reports++;
    return true;
}
static bool hold_at_exit;
void SDL_Delay(Uint32 ms) {
    now += ms;
    if (!hold_at_exit) return;  // (the event thread, still running while the game ends)
    ds_trigger_hold(DS_TRIGGER_R2, ds_trigger_resist(6, 3));
    ds_triggers_update(ds_pad, true, false);
}
bool menu_input_captured(void) { return menu_open; }
bool framepace_paused(void) { return false; }  // (ds_effects.c: the game is not in a menu)
uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}
uint64_t plat_now_ns(void) { return 0; }

static IpcResp command(uint32_t cmd, const void *data, uint32_t size) {
    IpcReq req = {.cmd = cmd, .data = data, .data_size = size};
    IpcResp resp = {0};
    hid(NULL, &req, &resp);
    return resp;
}

int main(void) {
    const uint32_t left = 0x00000003, right = 0x00010003;
    SDL_Gamepad *pad = (SDL_Gamepad *)(uintptr_t)1;
    vibration_reset();
    IpcResp resp = command(205, NULL, 0);
    assert(resp.data_size == 1 && resp.data[0] == 1);
    resp = command(203, NULL, 0);
    assert(resp.nobjects == 1 && resp.objects[0]->handler == active_vibration_devices);
    IpcReq activate = {0}; IpcResp activated = {0};
    resp.objects[0]->handler(resp.objects[0], &activate, &activated);
    assert(activated.result == 0);
    resp = command(200, &right, sizeof right);
    assert(resp.data_size == 8 && resp.data[0] == 1 && resp.data[4] == 2);

    // Single-device command: the value starts at byte 4, not at the aligned user id at byte 24.
    uint8_t packet[32] = {0};
    VibrationValue value = {.25f, 160, .5f, 320};
    memcpy(packet, &left, 4); memcpy(packet + 4, &value, sizeof value);
    command(201, packet, sizeof packet);
    update_sync(pad, true);
    assert(motor_low == 16384 && motor_high == 32768 && duration == 100);
    unsigned before = calls;
    now = 49; update_sync(pad, true); assert(calls == before);
    now = 50; update_sync(pad, true); assert(calls == before + 1);
    resp = command(202, packet, 16);
    assert(resp.data_size == sizeof value && memcmp(resp.data, &value, sizeof value) == 0);
    command(201, packet, 4);  // truncated: leave the current effect alone
    assert(vibration_get(left).low_amplitude == .25f);

    uint32_t handles[] = {left, right};
    VibrationValue batch[] = {{.75f, 100, .1f, 200}, {.2f, 180, .9f, 400}};
    IpcReq req = {.cmd = 206, .nx = 2, .x = {
        {(uintptr_t)handles, sizeof handles}, {(uintptr_t)batch, sizeof batch}}};
    resp = (IpcResp){0}; hid(NULL, &req, &resp);
    update_sync(pad, true);
    assert(motor_low == 49151 && motor_high == 58982);
    // Bound iteration by the shorter buffer; an incomplete trailing value must not be read.
    batch[0].low_amplitude = .6f; req.x[1].size = sizeof(VibrationValue) + 1;
    hid(NULL, &req, &resp);
    assert(vibration_get(left).low_amplitude == .6f && vibration_get(right).high_amplitude == .9f);

    // The player's toggle stops active motors without changing the game's HID permission.
    g_settings.rumble = false;
    update_sync(pad, true);
    assert(motor_low == 0 && motor_high == 0 && vibration_permitted());
    command(201, packet, sizeof packet);
    assert(vibration_get(left).low_amplitude == 0);
    vibration_reset();
    assert(!g_settings.rumble);  // returning to the title screen preserves the preference
    g_settings.rumble = true;
    update_sync(pad, true);
    assert(motor_low == 0 && motor_high == 0);  // no stale effect after re-enabling
    command(201, packet, sizeof packet);
    update_sync(pad, true);
    assert(motor_low == 16384 && motor_high == 32768);

    // Rumble strength scales the motor output proportionally.
    g_settings.rumble_strength = 50;
    update_sync(pad, true);
    assert(motor_low == 8192 && motor_high == 16384);
    g_settings.rumble_strength = 100;
    update_sync(pad, true);
    assert(motor_low == 16384 && motor_high == 32768);

    uint8_t allow = 0; command(204, &allow, 1);
    update_sync(pad, true); assert(motor_low == 0 && motor_high == 0);
    command(201, packet, sizeof packet);
    assert(vibration_get(left).low_amplitude == 0);
    allow = 1; command(204, &allow, 1);
    update_sync(pad, true); assert(motor_low == 0);  // do not resume an old effect

    value = (VibrationValue){NAN, 160, INFINITY, 320};
    vibration_send(left, &value); update_sync(pad, true);
    assert(motor_low == 0 && motor_high == 0);
    value = (VibrationValue){-1, 160, 2, 320};
    vibration_send(left, &value); update_sync(pad, true);
    assert(motor_low == 0 && motor_high == 65535);
    value = (VibrationValue){1, 160, 1, 320};
    vibration_send(0x00000103, &value);  // player 2: must not drive player 1
    assert(vibration_get(left).low_amplitude == 0);
    vibration_send(0, &value); assert(vibration_get(left).low_amplitude == 0);
    update_sync(pad, false); assert(motor_high == 0);
    update_sync(pad, true); assert(motor_high == 0);
    vibration_send(0x00002003, &value);  // handheld aliases the same physical controller
    update_sync(pad, true); assert(motor_low == 65535);
    update_sync(NULL, false);
    update_sync(pad, true); assert(vibration_get(left).low_amplitude == 0);
    vibration_send(left, &value); command(210, NULL, 0);
    update_sync(pad, true); assert(motor_low == 0);
    vibration_send(left, &value); vibration_reset();
    update_sync(pad, true); assert(motor_low == 0 && vibration_permitted());

    // Slow blocking SDL_RumbleGamepad (e.g. Bluetooth DualSense on Windows) must not block vibration_update,
    // and rapid updates while in flight must coalesce to the latest request.
    rumble_delay_ms = 40;
    unsigned before_slow = calls;
    double t0 = mono_ms();
    for (int step = 1; step <= 10; step++) {
        value = (VibrationValue){step * 0.1f, 160, 0, 320};
        vibration_send(left, &value);
        vibration_update(pad, true);
    }
    double elapsed = mono_ms() - t0;
    assert(elapsed < 20.0);
    vibration_flush();
    assert(motor_low == 65535 && calls - before_slow < 10);
    vibration_pad_closed(pad);
    rumble_delay_ms = 0;

    // ---- DualSense haptics (runtime/dualsense/ds_haptics_out.c), with a fake SDL: no hardware.
    assert(ds_haptics_device_matches("Speakers (DualSense Wireless Controller)", 4));
    assert(ds_haptics_device_matches("Altavoces (3- DUALSENSE wireless controller)", 4));
    assert(ds_haptics_device_matches("Wireless Controller", 4));
    assert(!ds_haptics_device_matches("Speakers (DualSense Wireless Controller)", 2));
    assert(!ds_haptics_device_matches("MacBook Pro Speakers", 4));
    assert(!ds_haptics_device_matches(NULL, 4));
    DsHapticsPad usb_ds = {true, true, false}, bt_ds = {true, true, true}, xbox = {true, false, false}, none = {0};
    assert(ds_haptics_pad_state(VIBRATION_MODE_HAPTICS, usb_ds) == DS_HAPTICS_OFF_NO_ENDPOINT);  // (then: find it)
    assert(ds_haptics_pad_state(VIBRATION_MODE_HAPTICS, bt_ds) == DS_HAPTICS_OFF_BLUETOOTH);
    assert(ds_haptics_pad_state(VIBRATION_MODE_HAPTICS, xbox) == DS_HAPTICS_OFF_NOT_DUALSENSE);
    assert(ds_haptics_pad_state(VIBRATION_MODE_HAPTICS, none) == DS_HAPTICS_OFF_NO_PAD);
    assert(ds_haptics_pad_state(VIBRATION_MODE_CLASSIC, usb_ds) == DS_HAPTICS_OFF_SETTING);

    // Another controller: the motors, and no audio device is even looked at.
    vibration_reset();
    now = 10000;
    update_sync(pad, true);
    assert(!ds_haptics_out_active() && audio_refs == 0 && strstr(ds_haptics_out_status(), "not a DualSense"));

    // A USB DualSense whose audio endpoint is not there (yet): the motors.
    devices[ndevices++] = (FakeDevice){10, "MacBook Pro Speakers", 2};
    value = (VibrationValue){.5f, 160, 0, 320};
    vibration_send(left, &value);
    update_sync(ds_pad, true);
    assert(!ds_haptics_out_active() && streams_open == 0 && audio_refs == 0);
    assert(motor_low == 32768 && strstr(ds_haptics_out_status(), "no 4-channel"));
    // ... it appears (hot-plug): picked up at the next scan, and the motors stop (no double vibration).
    devices[ndevices++] = (FakeDevice){11, "DualSense Wireless Controller", 4};
    now += 500; update_sync(ds_pad, true);
    assert(!ds_haptics_out_active());  // (not before the rescan delay)
    now += 2000; update_sync(ds_pad, true);
    assert(ds_haptics_out_active() && streams_open == 1 && stream_dev == 11 && audio_refs == 1);
    assert(stream_spec.format == SDL_AUDIO_F32 && stream_spec.channels == 4 && stream_spec.freq == 48000);
    assert(hint[0] == 0);  // (the hint is put back)
    assert(motor_low == 0 && motor_high == 0);
    assert(strstr(ds_haptics_out_status(), "DualSense haptics (DualSense Wireless Controller)"));

    // Routing: the left Joy-Con on channel 3, the right on channel 4 (0-based 2, 3); 1 and 2 stay silent.
    float pk[4];
    pull(4800, pk);
    assert(pk[0] == 0 && pk[1] == 0 && near(pk[2], .25f) && pk[3] == 0);  // (.5 amplitude x gain .5)
    VibrationValue right_only = {0, 160, .8f, 320};
    vibration_send(right, &right_only);
    value = (VibrationValue){0, 160, 0, 320};
    vibration_send(left, &value);
    pull(4800, pk);
    assert(pk[0] == 0 && pk[1] == 0 && pk[2] == 0 && near(pk[3], .4f));
    // The channel map comes from the settings (haptics_channel_map): swapped.
    g_settings.haptics_map[0] = 3; g_settings.haptics_map[1] = 2;
    update_sync(ds_pad, true);
    pull(4800, pk);
    assert(pk[2] > .3f && pk[3] == 0);
    g_settings.haptics_map[0] = 2; g_settings.haptics_map[1] = 3;
    update_sync(ds_pad, true);

    // Strength: Rumble strength and Haptics strength both scale the gain.
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    vibration_send(right, &(VibrationValue){0, 160, 0, 320});
    g_settings.rumble_strength = 50; update_sync(ds_pad, true);
    pull(4800, pk); assert(near(pk[2], .125f));
    g_settings.rumble_strength = 100; g_settings.haptics_strength = 200; update_sync(ds_pad, true);
    pull(4800, pk); assert(pk[2] > .4f && pk[2] <= 1);
    g_settings.haptics_strength = 0; update_sync(ds_pad, true);
    pull(4800, pk); assert(pk[2] == 0);
    g_settings.haptics_strength = 100; update_sync(ds_pad, true);
    pull(4800, pk); assert(near(pk[2], .25f));

    // The frequency scale changes what is playing, without reopening the stream.
    pull(4800, pk); assert(near(haptics.voice[0].target[1], 160));
    int opened = streams_open;
    g_settings.haptics_low_freq_scale = .75f; update_sync(ds_pad, true);
    pull(4800, pk); assert(near(haptics.voice[0].target[1], 120) && near(pk[2], .25f) && streams_open == opened);
    g_settings.haptics_low_freq_scale = 1; update_sync(ds_pad, true);
    pull(4800, pk); assert(near(haptics.voice[0].target[1], 160));

    // Permission, the player's toggle and focus silence the haptics as they do the motors.
    allow = 0; command(204, &allow, 1); update_sync(ds_pad, true);
    pull(4800, pk); assert(pk[2] == 0 && pk[3] == 0);
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});  // (refused while not permitted)
    pull(4800, pk); assert(pk[2] == 0);
    allow = 1; command(204, &allow, 1); update_sync(ds_pad, true);
    pull(4800, pk); assert(pk[2] == 0);  // (no old effect comes back)
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    pull(4800, pk); assert(near(pk[2], .25f));  // (straight from the HID command, before the event loop runs)
    g_settings.rumble = false; update_sync(ds_pad, true);
    pull(4800, pk); assert(pk[2] == 0);
    g_settings.rumble = true; update_sync(ds_pad, true);
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    update_sync(ds_pad, false);
    pull(4800, pk); assert(pk[2] == 0 && motor_low == 0);
    update_sync(ds_pad, true);
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    pull(4800, pk); assert(near(pk[2], .25f));

    // The lease: a stalled event loop (no refresh for more than 100 ms) fades the actuators out on the audio thread.
    now += 150;
    pull(4800, pk); assert(pk[2] == 0);
    update_sync(ds_pad, true);  // (alive again: the game's value still stands, as for the motors)
    pull(4800, pk); assert(near(pk[2], .25f));

    // Vibration mode: Classic closes the stream and gives the motors back.
    g_settings.vibration_mode = VIBRATION_MODE_CLASSIC;
    update_sync(ds_pad, true);
    assert(!ds_haptics_out_active() && streams_open == 0 && audio_refs == 0 && motor_low == 32768);
    assert(strstr(ds_haptics_out_status(), "Classic"));
    g_settings.vibration_mode = VIBRATION_MODE_HAPTICS;
    now += 10; update_sync(ds_pad, true);
    assert(ds_haptics_out_active() && streams_open == 1 && motor_low == 0);

    // From a rumble still on to the haptics, with a slow HID write in flight and another rumble waiting behind it: the
    // waiting one is dropped, 0, 0 is the last thing sent, and nothing else goes to the motors while the haptics play.
    g_settings.vibration_mode = VIBRATION_MODE_CLASSIC;
    vibration_send(left, &(VibrationValue){.6f, 160, 0, 320});
    update_sync(ds_pad, true);
    assert(audio_blocked);
    sent_waiting = false;
    atomic_store(&rumble_gate, true);
    vibration_send(left, &(VibrationValue){.7f, 160, 0, 320});
    vibration_update(ds_pad, true);
    while (!atomic_load(&rumble_held)) sleep_ms(1);  // (the worker has taken it)
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    vibration_update(ds_pad, true);
    g_settings.vibration_mode = VIBRATION_MODE_HAPTICS;
    now += 10; vibration_update(ds_pad, true);
    atomic_store(&rumble_gate, false);
    vibration_flush();
    assert(ds_haptics_out_active() && !audio_blocked && motor_low == 0 && motor_high == 0 && !sent_waiting);
    for (int i = 0; i < 5; i++) {
        now += 60;
        vibration_send(left, &(VibrationValue){.5f + .1f * (float)(i & 1), 160, .3f, 320});
        update_sync(ds_pad, true);
    }
    assert(!audio_blocked && rumble_in_haptics == 0);
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    update_sync(ds_pad, true);

    // The endpoint goes away (cable pulled before the controller is seen gone): closed, motors, then back on hot-plug.
    ndevices = 1;
    now += 1000; update_sync(ds_pad, true);
    assert(!ds_haptics_out_active() && streams_open == 0 && audio_refs == 0 && motor_low == 32768);
    devices[ndevices++] = (FakeDevice){12, "DualSense Wireless Controller", 4};
    now += 300; update_sync(ds_pad, true);
    assert(ds_haptics_out_active() && stream_dev == 12);

    // The controller disconnects: the stream closes with it.
    vibration_pad_closed(ds_pad);
    assert(streams_open == 0 && audio_refs == 0 && strstr(ds_haptics_out_status(), "no controller"));
    update_sync(NULL, false);

    // Bluetooth DualSense: no haptics audio, the motors.
    ds_wireless = true;
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    now += 3000; update_sync(ds_pad, true);
    assert(!ds_haptics_out_active() && streams_open == 0 && audio_refs == 0 && strstr(ds_haptics_out_status(), "Bluetooth"));
    assert(motor_low == 32768);
    ds_wireless = false;

    // The device fails to open: the motors, and a retry later.
    open_fails = true;
    now += 3000; update_sync(ds_pad, true);
    assert(!ds_haptics_out_active() && audio_refs == 0 && strstr(ds_haptics_out_status(), "did not open"));
    assert(motor_low == 32768);
    open_fails = false;
    now += 3000; update_sync(ds_pad, true);
    assert(ds_haptics_out_active() && motor_low == 0);

    // A new install's low gain: the game's strongest hit (.1125) is .056 on the actuators at 1, and nearly full at the
    // default. On the motors (Classic, Bluetooth, another controller) the gain changes nothing.
    vibration_send(left, &(VibrationValue){.1125f, 160, 0, 320});
    update_sync(ds_pad, true);
    pull(4800, pk); assert(near(pk[2], .056f));
    g_settings.haptics_low_gain = HAPTICS_LOW_GAIN_DEFAULT;
    vibration_pad_closed(ds_pad);
    now += 3000; update_sync(ds_pad, true);
    pull(4800, pk); assert(ds_haptics_out_active() && pk[2] > .8f && pk[2] <= 1 && pk[3] == 0);
    uint16_t plain = (uint16_t)lroundf(.1125f * 65535);
    g_settings.vibration_mode = VIBRATION_MODE_CLASSIC;
    now += 100; update_sync(ds_pad, true); assert(motor_low == plain && motor_high == 0 && streams_open == 0);
    g_settings.vibration_mode = VIBRATION_MODE_HAPTICS;
    ds_wireless = true;
    now += 3000; update_sync(ds_pad, true); assert(motor_low == plain && motor_high == 0 && streams_open == 0);
    ds_wireless = false;
    now += 100; update_sync(pad, true); assert(motor_low == plain && motor_high == 0 && streams_open == 0);
    vibration_pad_closed(pad);

    // The ini's tuning keys reach the core when the device opens.
    g_settings.haptics_low_gain = 1; g_settings.haptics_high_gain = 3;
    g_settings.haptics_low_freq_scale = .75f;
    g_settings.haptics_side_gain[0] = 1; g_settings.haptics_side_gain[1] = .4f;
    g_settings.haptics_curve_points = 2;
    g_settings.haptics_curve_hz[0] = 80; g_settings.haptics_curve_gain[0] = 1;
    g_settings.haptics_curve_hz[1] = 320; g_settings.haptics_curve_gain[1] = .5f;
    vibration_pad_closed(ds_pad);
    now += 3000; update_sync(ds_pad, true);
    assert(ds_haptics_out_active() && haptics.p.high_gain == 3 && haptics.p.low_freq_scale == .75f &&
           haptics.p.side_gain[1] == .4f && haptics.p.curve_points == 2);
    vibration_send(right, &(VibrationValue){.5f, 80, 0, 320});
    vibration_send(left, &(VibrationValue){.5f, 80, 0, 320});
    pull(4800, pk); assert(near(pk[2], .25f) && near(pk[3], .1f));  // (the right side at .4)

    // SAVAGEWIND_HAPTICS_TEST: a pulse on the left actuator, then on the right, whatever the strength; then the game's.
    vibration_pad_closed(ds_pad);
    set_haptics_test(true);
    g_settings.haptics_strength = 0;
    now += 3000; update_sync(ds_pad, true);
    pull(24000, pk); assert(pk[2] == 0 && pk[3] == 0);  // (a wait: the actuators settle)
    pull(14400, pk); assert(pk[0] == 0 && pk[1] == 0 && pk[2] > .9f && pk[2] <= 1 && pk[3] == 0);
    pull(9600, pk); assert(pk[2] == 0 && pk[3] == 0);
    pull(14400, pk); assert(pk[0] == 0 && pk[1] == 0 && pk[2] == 0 && pk[3] > .9f && pk[3] <= 1);
    pull(9600, pk); assert(pk[2] == 0 && pk[3] == 0);
    g_settings.haptics_strength = 100; update_sync(ds_pad, true);
    pull(4800, pk); assert(near(pk[2], .25f) && near(pk[3], .1f));
    set_haptics_test(false);

    // Our own effects play with the haptics only: not with haptics_effects off, without focus, without rumble, or on
    // the motors; and the strength scales them.
    vibration_clear();
    now += 200;
#define EFFECT_PEAK() (ds_effect_play(DS_EFFECT_HIT_SWORD, 1, -1), pull(4800, pk), pull_peak())
    update_sync(ds_pad, true); float effect = EFFECT_PEAK(); assert(effect > .5f);
    pull(24000, pk);
    g_settings.haptics_strength = 50; update_sync(ds_pad, true);
    assert(fabsf(EFFECT_PEAK() - effect / 2) < .1f); pull(24000, pk);
    g_settings.haptics_strength = 100;
    g_settings.haptics_effects = false; update_sync(ds_pad, true); assert(EFFECT_PEAK() == 0);
    g_settings.haptics_effects = true;
    update_sync(ds_pad, false); assert(EFFECT_PEAK() == 0);
    g_settings.rumble = false; update_sync(ds_pad, true); assert(EFFECT_PEAK() == 0);
    g_settings.rumble = true;
    g_settings.vibration_mode = VIBRATION_MODE_CLASSIC; update_sync(ds_pad, true);
    ds_effect_play(DS_EFFECT_HIT_SWORD, 1, 0); update_sync(ds_pad, true);
    assert(motor_low == 0 && motor_high == 0 && streams_open == 0);
    g_settings.vibration_mode = VIBRATION_MODE_HAPTICS; now += 3000; update_sync(ds_pad, true);
    pull(4800, pk); assert(pull_peak() == 0);  // (what was asked meanwhile does not come out late)
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});

    // Switching to another controller closes the DualSense's stream; that one gets the motors.
    update_sync(pad, true);
    assert(!ds_haptics_out_active() && streams_open == 0 && audio_refs == 0 && motor_low == 32768);
    vibration_pad_closed(pad);

    // Adaptive triggers: from zone 6 on, a bit per zone and three bits of force each; and loose again by themselves.
    enum { R2 = 10, L2 = 21 };
    g_settings.vibration_mode = VIBRATION_MODE_HAPTICS;
    vibration_clear();
    now += 3000; reports = 0;
#define HOLD_R2() ds_trigger_hold(DS_TRIGGER_R2, ds_trigger_resist(DS_TRIGGER_PAST_PRESS, 3))
    HOLD_R2(); update_sync(pad, true); assert(reports == 0 && !ds_triggers_in_use());  // (not a DualSense)
    update_sync(ds_pad, true); assert(reports == 1 && report[R2] == 0x21 && report[L2] == 5);
    assert(report[R2 + 1] == 0xc0 && report[R2 + 2] == 3);
#define FORCES() (report[R2 + 3] | report[R2 + 4] << 8 | report[R2 + 5] << 16 | report[R2 + 6] << 24)
    assert(FORCES() == 02222 << 18);
    now += 100; update_sync(ds_pad, true); assert(reports == 1);  // (nothing new: nothing sent)
    now += 60; update_sync(ds_pad, true); assert(reports == 2 && report[R2] == 5 && report[L2] == 5);
    // Changes are spaced out, but never the way back to loose.
    now += 100; HOLD_R2(); update_sync(ds_pad, true); assert(reports == 3);
    now += 5; ds_trigger_hold(DS_TRIGGER_R2, ds_trigger_vibrate(6, 99, 40));
    update_sync(ds_pad, true); assert(reports == 3);
    now += 30; update_sync(ds_pad, true); assert(reports == 4 && report[R2] == 0x26 && report[R2 + 9] == 40);
    assert(FORCES() == 05555 << 18);  // (99: the most, 6)
    now += 1; ds_trigger_hold(DS_TRIGGER_R2, DS_TRIGGER_OFF); update_sync(ds_pad, true); assert(reports == 5 && report[R2] == 5);
#define LOOSE_WHEN(on, off) do { now += 100; HOLD_R2(); update_sync(ds_pad, true); assert(report[R2] == 0x21); \
        assert(ds_triggers_in_use()); on; assert(report[R2] == 5 && !ds_triggers_in_use()); \
        unsigned n = reports; now += 50; HOLD_R2(); off; \
        update_sync(ds_pad, true); assert(reports == n + 1 && report[R2] == 0x21); } while (0)
    LOOSE_WHEN(update_sync(ds_pad, false), (void)0);  // no focus
    LOOSE_WHEN((menu_open = true, update_sync(ds_pad, true)), menu_open = false);
    LOOSE_WHEN((g_settings.adaptive_triggers = false, update_sync(ds_pad, true)), g_settings.adaptive_triggers = true);
    LOOSE_WHEN((vibration_permit(false), update_sync(ds_pad, true)), vibration_permit(true));
    g_settings.rumble = false; now += 100; HOLD_R2(); update_sync(ds_pad, true);
    assert(report[R2] == 0x21);  // (Controller rumble is not their switch)
    g_settings.rumble = true;
    // An effect for a finger at rest moves past the press point once the trigger is pressed.
#define HOLD_L2() ds_trigger_hold(DS_TRIGGER_L2, ds_trigger_resist(1, 3))
    now += 200; HOLD_L2(); update_sync(ds_pad, true); assert(report[L2 + 1] == 0xfe && report[R2] == 5);
    now += 100; l2_axis = 20000; HOLD_L2(); update_sync(ds_pad, true); assert(report[L2 + 1] == 0xc0);
    l2_axis = 0; now += 200; HOLD_R2(); update_sync(ds_pad, true); assert(report[L2] == 5 && report[R2] == 0x21);
    // A slope: light where the finger rests, hard at the end. Whole on the way in, also at the press point; with the
    // finger past it, what is left of it is as strong as before, and nothing pushes back over that point.
#define HOLD_STRING() (ds_trigger_hold(DS_TRIGGER_R2, ds_trigger_slope(1, 2, 7)), update_sync(ds_pad, true))
#define ZONE_FORCE(z) (1 + ((unsigned)FORCES() >> (3 * (z)) & 7))
    now += 200; HOLD_STRING(); assert(report[R2] == 0x21 && report[R2 + 1] == 0xfe && report[R2 + 2] == 3);
    assert(ZONE_FORCE(1) == 2 && ZONE_FORCE(9) == 7);
    for (int z = 2; z < 10; z++) assert(ZONE_FORCE(z) >= ZONE_FORCE(z - 1));
    unsigned at_six = ZONE_FORCE(6), string = reports;
    now += 100; r2_axis = 16500; HOLD_STRING(); assert(reports == string);
    now += 100; r2_axis = 25000; HOLD_STRING();
    assert(reports == string + 1 && report[R2 + 1] == 0xc0 && ZONE_FORCE(6) == at_six && ZONE_FORCE(9) == 7);
    now += 100; r2_axis = 16500; HOLD_STRING(); assert(reports == string + 1);
    now += 100; r2_axis = 5000; HOLD_STRING(); assert(reports == string + 2 && report[R2 + 1] == 0xfe);
    r2_axis = 0; now += 200; HOLD_R2(); update_sync(ds_pad, true); assert(report[R2 + 1] == 0xc0);
    // On the motors: a change waits until they stop.
    g_settings.vibration_mode = VIBRATION_MODE_CLASSIC;
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    update_sync(ds_pad, true); unsigned waiting = reports;
    now += 200; update_sync(ds_pad, true); assert(reports == waiting && motor_low == 32768);
    vibration_clear(); update_sync(ds_pad, true); assert(motor_low == 0);
    now += 1; update_sync(ds_pad, true); assert(reports == waiting + 1 && report[R2] == 5);
    // Stiff with the motors on, then another controller: the old one is let go of all the same.
    now += 100; HOLD_R2(); update_sync(ds_pad, true); update_sync(ds_pad, true); assert(report[R2] == 0x21);
    vibration_send(left, &(VibrationValue){.5f, 160, 0, 320});
    HOLD_R2(); update_sync(ds_pad, true); assert(motor_low == 32768 && report[R2] == 0x21);
    update_sync(ds_pad, false); assert(report[R2] == 5);  // (pad_use's call)
    waiting = reports - 1;
    // One that does not take them is asked once; it plugged in again, once more. At the end both are loose for good.
    vibration_pad_closed(ds_pad);
    effect_fails = true; HOLD_R2(); update_sync(ds_pad, true);
    assert(!ds_triggers_in_use());
    effect_fails = false; now += 50; HOLD_R2(); update_sync(ds_pad, true); assert(reports == waiting + 1);
    vibration_pad_closed(ds_pad);
    now += 50; HOLD_R2(); update_sync(ds_pad, true); assert(reports == waiting + 2 && report[R2] == 0x21);
    hold_at_exit = true; ds_triggers_shutdown(); assert(reports == waiting + 3 && report[R2] == 5);
    now += 50; HOLD_R2(); update_sync(ds_pad, true); assert(reports == waiting + 3);
    vibration_pad_closed(ds_pad);

    assert(rumble_in_haptics == 0);

    puts("vibration: HID packets, batching, motors, focus, disconnect, async rumble and reboot checks passed");
    puts("vibration: DualSense haptics routing, permission, strength, lease, channel map, hot-plug and fallback checks passed");
    puts("vibration: adaptive trigger reports, expiry, focus, menu, switch, motors, failure and exit checks passed");
    return 0;
}
