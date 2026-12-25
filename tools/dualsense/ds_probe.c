// DualSense probe: haptics through USB audio channels 3/4 and adaptive triggers,
// measured with the controller's own accelerometer (nobody touches the pad).
//
//   ds_probe list     <out-prefix>   audio playback devices and their formats
//   ds_probe haptic   <out-prefix>   tones on channel 3, 4, both, sweep; accel RMS per segment
//   ds_probe triggers <out-prefix>   trigger effects via SDL_SendGamepadEffect; accel RMS per segment
//   ds_probe all      <out-prefix>   the three in order
//   ds_probe tone     <out-prefix> [none|rumble|rumble-restore01|rumble-restore00|rumble-held|interrupt|triggers]
//                                    short 120 Hz tones on channel 3, 4 and both, after a rumble step; triggers:
//                                    trigger effects sent every 50 ms in the middle of a long one
//   ds_probe volume   <out-prefix> <0..1>  set the system volume of the DualSense output (macOS)
//   ds_probe response <out-prefix> [Hz:amp,...]  40-640 Hz at four amplitudes, or the given points,
//                                    on channel 3 and on channel 4
//
// Writes <out-prefix>.txt (report), <out-prefix>.json (summary) and, for haptic, triggers,
// tone and response, <out-prefix>-<mode>.csv (raw sensor samples). Ends with no audio and no
// rumble; list, haptic, triggers and all also turn the trigger effects off.
//
// Build (MSYS2 UCRT64): clang -O2 -o ds_probe.exe ds_probe.c $(pkg-config --cflags --libs sdl3) -lm
// Build (macOS): the same plus -framework CoreAudio -framework CoreFoundation
#include <SDL3/SDL.h>
#ifdef __APPLE__
#include <CoreAudio/CoreAudio.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE 48000
#define CHANNELS 4
#define MAX_SAMPLES 200000
#define MAX_SEGMENTS 96

// DualSense output report body as SDL expects it in SDL_SendGamepadEffect.
// Same layout as DS5EffectsState_t in SDL's src/joystick/hidapi/SDL_hidapi_ps5.c.
typedef struct {
    Uint8 ucEnableBits1;              // 0
    Uint8 ucEnableBits2;              // 1
    Uint8 ucRumbleRight;              // 2
    Uint8 ucRumbleLeft;               // 3
    Uint8 ucHeadphoneVolume;          // 4
    Uint8 ucSpeakerVolume;            // 5
    Uint8 ucMicrophoneVolume;         // 6
    Uint8 ucAudioEnableBits;          // 7
    Uint8 ucMicLightMode;             // 8
    Uint8 ucAudioMuteBits;            // 9
    Uint8 rgucRightTriggerEffect[11]; // 10
    Uint8 rgucLeftTriggerEffect[11];  // 21
    Uint8 rgucUnknown1[6];            // 32
    Uint8 ucEnableBits3;              // 38
    Uint8 rgucUnknown2[2];            // 39
    Uint8 ucLedAnim;                  // 41
    Uint8 ucLedBrightness;            // 42
    Uint8 ucPadLights;                // 43
    Uint8 ucLedRed;                   // 44
    Uint8 ucLedGreen;                 // 45
    Uint8 ucLedBlue;                  // 46
} DS5Effects;
SDL_COMPILE_TIME_ASSERT(ds5_effects_size, sizeof(DS5Effects) == 47);

#define DS5_ENABLE_RUMBLE_EMULATION 0x01 // ucEnableBits1; firmware >= 2.24 uses ucEnableBits3 0x04 instead
#define DS5_ENABLE_RIGHT_TRIGGER 0x04
#define DS5_ENABLE_LEFT_TRIGGER 0x08

typedef struct {
    Uint64 t; // SDL_GetTicksNS() time of the event
    int sensor; // SDL_SENSOR_ACCEL or SDL_SENSOR_GYRO
    float v[3];
    Sint16 l2, r2;
} Sample;

typedef struct {
    const char *name;
    double start, len; // seconds from t0
    double f0, f1;     // sweep band (0 if not a band)
} Segment;

typedef struct {
    double acc_rms, acc_axis[3], gyro_rms;
    int acc_n, gyro_n;
    int l2_max, r2_max;
} Stats;

static FILE *txt, *json;
static Sample samples[MAX_SAMPLES];
static int nsamples;
static int json_first = 1;

static void out(const char *fmt, ...) SDL_PRINTF_VARARG_FUNC(1);
static void out(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(txt, fmt, ap);
    va_end(ap);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(txt);
}

static void json_key(const char *key) {
    fprintf(json, "%s\n  \"%s\": ", json_first ? "" : ",", key);
    json_first = 0;
}

static void json_str(FILE *f, const char *s) {
    fputc('"', f);
    for (; s && *s; s++) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        if ((unsigned char)*s >= 0x20) fputc(*s, f);
    }
    fputc('"', f);
}

static const char *fmt_name(SDL_AudioFormat f) {
    const char *n = SDL_GetAudioFormatName(f);
    return n ? n : "?";
}

static int is_dualsense_name(const char *n) {
    return n && (SDL_strcasestr(n, "DualSense") || SDL_strcasestr(n, "Wireless Controller"));
}

// ---------------------------------------------------------------- list

static SDL_AudioDeviceID list_devices(int write_json) {
    int count = 0;
    SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&count);
    SDL_AudioDeviceID found = 0;
    out("audio driver: %s\n", SDL_GetCurrentAudioDriver());
    out("playback devices: %d\n", count);
    if (write_json) {
        json_key("audio_driver");
        json_str(json, SDL_GetCurrentAudioDriver());
        json_key("devices");
        fputc('[', json);
    }
    for (int i = 0; i < count; i++) {
        SDL_AudioSpec spec;
        int frames = 0;
        const char *name = SDL_GetAudioDeviceName(ids[i]);
        bool ok = SDL_GetAudioDeviceFormat(ids[i], &spec, &frames);
        int ds = is_dualsense_name(name);
        out("  [%u] %s%s: %d ch, %d Hz, %s, %d frames\n", (unsigned)ids[i], name ? name : "?",
            ds ? " (DUALSENSE)" : "", ok ? spec.channels : -1, ok ? spec.freq : -1,
            ok ? fmt_name(spec.format) : "?", frames);
        if (write_json) {
            fprintf(json, "%s{\"id\": %u, \"name\": ", i ? ", " : "", (unsigned)ids[i]);
            json_str(json, name);
            fprintf(json, ", \"channels\": %d, \"freq\": %d, \"format\": \"%s\", \"frames\": %d, \"dualsense\": %s}",
                    ok ? spec.channels : -1, ok ? spec.freq : -1, ok ? fmt_name(spec.format) : "?", frames,
                    ds ? "true" : "false");
        }
        if (ds && !found) found = ids[i];
    }
    if (write_json) fputc(']', json);
    SDL_free(ids);
    return found;
}

// ---------------------------------------------------------------- system volume

// Report the volume and mute the system applies to the DualSense output. `set` >= 0 changes the volume first.
static int system_volume(float set) {
    int rc = set >= 0;
#ifdef __APPLE__
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    AudioObjectID ids[64];
    UInt32 size = sizeof ids;
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &size, ids)) return 1;
    for (UInt32 i = 0; i < size / sizeof ids[0]; i++) {
        CFStringRef cf = NULL;
        UInt32 n = sizeof cf;
        char name[256] = "";
        addr = (AudioObjectPropertyAddress){kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal,
                                            kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(ids[i], &addr, 0, NULL, &n, &cf) || !cf) continue;
        CFStringGetCString(cf, name, sizeof name, kCFStringEncodingUTF8);
        CFRelease(cf);
        addr = (AudioObjectPropertyAddress){kAudioDevicePropertyStreams, kAudioDevicePropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        if (!is_dualsense_name(name) || AudioObjectGetPropertyDataSize(ids[i], &addr, 0, NULL, &n) || !n) continue;
        if (set >= 0) {
            Float32 v = set;
            addr = (AudioObjectPropertyAddress){kAudioDevicePropertyVolumeScalar, kAudioDevicePropertyScopeOutput,
                                                kAudioObjectPropertyElementMain};
            rc = AudioObjectSetPropertyData(ids[i], &addr, 0, NULL, sizeof v, &v) != 0;
        }
        out("system volume of \"%s\":", name);
        for (UInt32 ch = 0; ch <= CHANNELS; ch++) { // element 0 is the main control
            Float32 vol = 0, db = 0;
            UInt32 mute = 0;
            char what[16] = "main";
            if (ch) SDL_snprintf(what, sizeof what, "ch%u", (unsigned)ch);
            addr.mElement = ch;
            addr.mSelector = kAudioDevicePropertyVolumeScalar;
            n = sizeof vol;
            bool has_vol = !AudioObjectGetPropertyData(ids[i], &addr, 0, NULL, &n, &vol);
            addr.mSelector = kAudioDevicePropertyVolumeDecibels;
            n = sizeof db;
            if (has_vol) AudioObjectGetPropertyData(ids[i], &addr, 0, NULL, &n, &db);
            addr.mSelector = kAudioDevicePropertyMute;
            n = sizeof mute;
            bool has_mute = !AudioObjectGetPropertyData(ids[i], &addr, 0, NULL, &n, &mute);
            if (has_vol) out(" %s %.2f (%.1f dB)", what, vol, db);
            else out(" %s no volume control", what);
            out("%s;", !has_mute ? "" : mute ? " MUTED" : " unmuted");
        }
        out("\n");
    }
#else
    out("system volume: not supported on this platform\n");
#endif
    return rc;
}

// ---------------------------------------------------------------- gamepad + sensors

static SDL_Gamepad *open_pad(void) {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    SDL_Gamepad *pad = NULL;
    for (int i = 0; i < count && !pad; i++) {
        if (SDL_GetGamepadTypeForID(ids[i]) == SDL_GAMEPAD_TYPE_PS5) pad = SDL_OpenGamepad(ids[i]);
    }
    SDL_free(ids);
    if (!pad) {
        out("gamepad: no PS5 gamepad found (%d gamepads)\n", count);
        return NULL;
    }
    SDL_JoystickConnectionState cs = SDL_GetGamepadConnectionState(pad);
    out("gamepad: %s, connection %s\n", SDL_GetGamepadName(pad),
        cs == SDL_JOYSTICK_CONNECTION_WIRED ? "WIRED (USB)" :
        cs == SDL_JOYSTICK_CONNECTION_WIRELESS ? "WIRELESS (BT)" : "unknown");
    // SDL tags the GUID of HIDAPI joysticks with 'h' in byte 14. Only that driver sends DualSense reports.
    SDL_GUID guid = SDL_GetJoystickGUID(SDL_GetGamepadJoystick(pad));
    out("SDL driver: %s (guid tag 0x%02x), firmware 0x%04x, path %s\n", guid.data[14] == 'h' ? "HIDAPI" : "NOT HIDAPI",
        guid.data[14], SDL_GetGamepadFirmwareVersion(pad), SDL_GetGamepadPath(pad));
    bool a = SDL_SetGamepadSensorEnabled(pad, SDL_SENSOR_ACCEL, true);
    bool g = SDL_SetGamepadSensorEnabled(pad, SDL_SENSOR_GYRO, true);
    out("sensors: accel %s (%.0f Hz), gyro %s (%.0f Hz)%s%s\n", a ? "on" : "FAIL",
        SDL_GetGamepadSensorDataRate(pad, SDL_SENSOR_ACCEL), g ? "on" : "FAIL",
        SDL_GetGamepadSensorDataRate(pad, SDL_SENSOR_GYRO), (a && g) ? "" : " - ", (a && g) ? "" : SDL_GetError());
    return pad;
}

// Pump events for `ms`, recording sensor samples.
static void record_for(SDL_Gamepad *pad, Uint64 ms) {
    Uint64 end = SDL_GetTicksNS() + ms * 1000000ull;
    while (SDL_GetTicksNS() < end) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type != SDL_EVENT_GAMEPAD_SENSOR_UPDATE || nsamples >= MAX_SAMPLES) continue;
            Sample *s = &samples[nsamples++];
            s->t = e.gsensor.timestamp;
            s->sensor = e.gsensor.sensor;
            memcpy(s->v, e.gsensor.data, sizeof s->v);
            s->l2 = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
            s->r2 = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        }
        SDL_DelayNS(500000);
    }
}

static Stats stats_window(Uint64 t0, double from, double to) {
    Stats st = {0};
    Uint64 a = t0 + (Uint64)(from * 1e9), b = t0 + (Uint64)(to * 1e9);
    double mean[3] = {0}, gmean[3] = {0};
    for (int i = 0; i < nsamples; i++) {
        Sample *s = &samples[i];
        if (s->t < a || s->t >= b) continue;
        if (s->sensor == SDL_SENSOR_ACCEL) {
            for (int k = 0; k < 3; k++) mean[k] += s->v[k];
            st.acc_n++;
            if (abs(s->l2) > st.l2_max) st.l2_max = abs(s->l2);
            if (abs(s->r2) > st.r2_max) st.r2_max = abs(s->r2);
        } else if (s->sensor == SDL_SENSOR_GYRO) {
            for (int k = 0; k < 3; k++) gmean[k] += s->v[k];
            st.gyro_n++;
        }
    }
    if (st.acc_n) for (int k = 0; k < 3; k++) mean[k] /= st.acc_n;
    if (st.gyro_n) for (int k = 0; k < 3; k++) gmean[k] /= st.gyro_n;
    double var[3] = {0}, gvar = 0;
    for (int i = 0; i < nsamples; i++) {
        Sample *s = &samples[i];
        if (s->t < a || s->t >= b) continue;
        if (s->sensor == SDL_SENSOR_ACCEL) {
            for (int k = 0; k < 3; k++) var[k] += (s->v[k] - mean[k]) * (s->v[k] - mean[k]);
        } else if (s->sensor == SDL_SENSOR_GYRO) {
            for (int k = 0; k < 3; k++) gvar += (s->v[k] - gmean[k]) * (s->v[k] - gmean[k]);
        }
    }
    double tot = 0;
    for (int k = 0; k < 3; k++) {
        st.acc_axis[k] = st.acc_n ? sqrt(var[k] / st.acc_n) : 0;
        tot += st.acc_n ? var[k] / st.acc_n : 0;
    }
    st.acc_rms = sqrt(tot);
    st.gyro_rms = st.gyro_n ? sqrt(gvar / st.gyro_n) : 0;
    return st;
}

static void write_csv(const char *prefix, const char *mode, Uint64 t0) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s-%s.csv", prefix, mode);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "t_s,sensor,x,y,z,l2,r2\n");
    for (int i = 0; i < nsamples; i++) {
        Sample *s = &samples[i];
        fprintf(f, "%.6f,%s,%.5f,%.5f,%.5f,%d,%d\n", ((double)s->t - (double)t0) / 1e9,
                s->sensor == SDL_SENSOR_ACCEL ? "acc" : "gyro", s->v[0], s->v[1], s->v[2], s->l2, s->r2);
    }
    fclose(f);
    out("raw samples: %s (%d)\n", path, nsamples);
}

// Margin trimmed from each segment edge: covers audio output latency and actuator ramp.
#define EDGE 0.25

static void report_segments(const char *mode, const Segment *seg, int nseg, Uint64 t0) {
    Stats st[MAX_SEGMENTS];
    double sil = 0;
    int nsil = 0;
    for (int i = 0; i < nseg; i++) {
        double from = seg[i].start + EDGE, to = seg[i].start + seg[i].len - EDGE;
        if (seg[i].f0 > 0) { from = seg[i].start; to = seg[i].start + seg[i].len; } // sweep bands: already sliced
        st[i] = stats_window(t0, from, to);
        if (!strncmp(seg[i].name, "silence", 7)) { sil += st[i].acc_rms; nsil++; }
    }
    sil = nsil ? sil / nsil : 0;
    out("\n%-28s %6s %9s %8s %8s %8s %6s %9s %6s %6s\n", "segment", "n_acc", "acc_rms", "x", "y", "z",
        "xsil", "gyro_rms", "L2max", "R2max");
    json_key(mode);
    fprintf(json, "{\"silence_mean_acc_rms\": %.6f, \"segments\": [", sil);
    for (int i = 0; i < nseg; i++) {
        double ratio = sil > 0 ? st[i].acc_rms / sil : 0;
        out("%-28s %6d %9.5f %8.5f %8.5f %8.5f %6.1f %9.5f %6d %6d\n", seg[i].name, st[i].acc_n, st[i].acc_rms,
            st[i].acc_axis[0], st[i].acc_axis[1], st[i].acc_axis[2], ratio, st[i].gyro_rms, st[i].l2_max,
            st[i].r2_max);
        fprintf(json,
                "%s{\"name\": \"%s\", \"start\": %.3f, \"len\": %.3f, \"n_acc\": %d, \"acc_rms\": %.6f, "
                "\"acc_axis\": [%.6f, %.6f, %.6f], \"x_silence\": %.2f, \"gyro_rms\": %.6f, \"l2_max\": %d, "
                "\"r2_max\": %d}",
                i ? ", " : "", seg[i].name, seg[i].start, seg[i].len, st[i].acc_n, st[i].acc_rms, st[i].acc_axis[0],
                st[i].acc_axis[1], st[i].acc_axis[2], ratio, st[i].gyro_rms, st[i].l2_max, st[i].r2_max);
    }
    fputs("]}", json);
    out("(acc in m/s^2 without DC; x = x-axis RMS etc.; xsil = acc_rms / mean of silence segments; "
        "segment edges trimmed %.2f s)\n", EDGE);
}

// ---------------------------------------------------------------- haptic

typedef struct {
    const char *name;
    double len;
    int mask;    // bit c => tone on channel index c (0-based)
    double f0, f1; // f1 != f0 => log sweep
    double amp;    // 0 => default 0.8
} Tone;

static void synth(float *buf, size_t frame0, const Tone *t) {
    size_t n = (size_t)(t->len * RATE);
    double phase = 0, fade = 0.02 * RATE;
    for (size_t i = 0; i < n; i++) {
        double x = (double)i / n;
        double f = t->f0 == t->f1 ? t->f0 : t->f0 * pow(t->f1 / t->f0, x);
        phase += 2 * SDL_PI_D * f / RATE;
        double env = 1;
        if (i < fade) env = i / fade;
        if (n - i < fade) env = (n - i) / fade;
        float v = t->mask ? (float)((t->amp > 0 ? t->amp : 0.8) * env * sin(phase)) : 0.f;
        for (int c = 0; c < CHANNELS; c++) buf[(frame0 + i) * CHANNELS + c] = (t->mask >> c & 1) ? v : 0.f;
    }
}

static int run_haptic(const char *prefix) {
    out("\n=== haptic ===\n");
    SDL_AudioDeviceID dev = list_devices(0);
    if (!dev) {
        out("ERROR: no DualSense audio device (USB). Is the pad on Bluetooth?\n");
        return 1;
    }
    SDL_Gamepad *pad = open_pad();
    // Channel index 2 = "channel 3" (SDL quad layout: FL FR BL BR), index 3 = "channel 4".
    const Tone plan[] = {
        {"preroll (not measured)", 0.5, 0, 0, 0, 0},
        {"silence 1", 1.0, 0, 0, 0, 0},
        {"ch3 only (idx2) 120Hz", 1.5, 1 << 2, 120, 120, 0},
        {"silence 2", 1.0, 0, 0, 0, 0},
        {"ch4 only (idx3) 120Hz", 1.5, 1 << 3, 120, 120, 0},
        {"silence 3", 1.0, 0, 0, 0, 0},
        {"ch3+ch4 120Hz", 1.5, (1 << 2) | (1 << 3), 120, 120, 0},
        {"silence 4", 1.0, 0, 0, 0, 0},
        {"sweep 40-600Hz ch3+ch4", 6.0, (1 << 2) | (1 << 3), 40, 600, 0},
        {"silence 5", 1.0, 0, 0, 0, 0},
    };
    const int nplan = (int)SDL_arraysize(plan);
    double total = 0;
    for (int i = 0; i < nplan; i++) total += plan[i].len;
    size_t frames = (size_t)(total * RATE) + RATE;
    float *buf = SDL_calloc(frames * CHANNELS, sizeof(float));
    size_t f = 0;
    for (int i = 0; i < nplan; i++) {
        synth(buf, f, &plan[i]);
        f += (size_t)(plan[i].len * RATE);
    }

    SDL_AudioSpec spec = {SDL_AUDIO_F32, CHANNELS, RATE};
    SDL_AudioStream *stream = SDL_OpenAudioDeviceStream(dev, &spec, NULL, NULL);
    if (!stream) {
        out("ERROR: SDL_OpenAudioDeviceStream: %s\n", SDL_GetError());
        SDL_free(buf);
        if (pad) SDL_CloseGamepad(pad);
        return 1;
    }
    SDL_AudioDeviceID phys = SDL_GetAudioStreamDevice(stream);
    SDL_AudioSpec dspec;
    int dframes = 0;
    SDL_GetAudioDeviceFormat(phys, &dspec, &dframes);
    out("opened: %s, stream 4ch/48000/f32 -> device %d ch, %d Hz, %s, %d frames\n", SDL_GetAudioDeviceName(phys),
        dspec.channels, dspec.freq, fmt_name(dspec.format), dframes);
    int nmap = 0;
    int *map = SDL_GetAudioDeviceChannelMap(phys, &nmap);
    if (map) {
        out("device channel map:");
        for (int i = 0; i < nmap; i++) out(" %d", map[i]);
        out("\n");
        SDL_free(map);
    } else {
        out("device channel map: default (SDL order FL FR BL BR for 4 ch)\n");
    }
    json_key("haptic_device");
    fprintf(json, "{\"name\": ");
    json_str(json, SDL_GetAudioDeviceName(phys));
    fprintf(json, ", \"channels\": %d, \"freq\": %d, \"format\": \"%s\", \"frames\": %d}", dspec.channels,
            dspec.freq, fmt_name(dspec.format), dframes);

    record_for(pad, 300); // drain startup events
    nsamples = 0;
    SDL_PutAudioStreamData(stream, buf, (int)(f * CHANNELS * sizeof(float)));
    SDL_FlushAudioStream(stream);
    Uint64 t0 = SDL_GetTicksNS();
    SDL_ResumeAudioStreamDevice(stream);
    record_for(pad, (Uint64)(total * 1000) + 300);
    SDL_DestroyAudioStream(stream);
    SDL_free(buf);

    Segment seg[MAX_SEGMENTS];
    int nseg = 0;
    double t = 0;
    for (int i = 0; i < nplan; i++) {
        if (i > 0 && plan[i].f0 == plan[i].f1) seg[nseg++] = (Segment){plan[i].name, t, plan[i].len, 0, 0};
        if (plan[i].f0 != plan[i].f1) {
            static const double edges[] = {40, 80, 160, 320, 600};
            static char names[4][40];
            for (int b = 0; b < 4; b++) {
                double x0 = log(edges[b] / plan[i].f0) / log(plan[i].f1 / plan[i].f0);
                double x1 = log(edges[b + 1] / plan[i].f0) / log(plan[i].f1 / plan[i].f0);
                SDL_snprintf(names[b], sizeof names[b], "sweep band %.0f-%.0fHz", edges[b], edges[b + 1]);
                seg[nseg++] = (Segment){names[b], t + x0 * plan[i].len, (x1 - x0) * plan[i].len, edges[b], edges[b + 1]};
            }
        }
        t += plan[i].len;
    }
    // stats for non-band segments trim EDGE; bands use their own windows
    report_segments("haptic", seg, nseg, t0);
    write_csv(prefix, "haptic", t0);
    if (pad) SDL_CloseGamepad(pad);
    return 0;
}

// ---------------------------------------------------------------- tone, response

// Play `plan` on a fresh 4-channel stream and report every entry after the preroll.
static void trig_off(Uint8 *d);
static void trig_feedback(Uint8 *d, int position, int strength);
static bool send_triggers(SDL_Gamepad *pad, const Uint8 *right, const Uint8 *left, const char *what);

static int play_and_report(SDL_Gamepad *pad, const char *mode, const char *prefix, const Tone *plan, int nplan,
                           int interrupt) {
    size_t frames = 0, f = 0;
    for (int i = 0; i < nplan; i++) frames += (size_t)(plan[i].len * RATE);
    float *buf = SDL_calloc(frames * CHANNELS, sizeof(float));
    Segment seg[MAX_SEGMENTS];
    double t = 0;
    for (int i = 0; i < nplan; i++) {
        synth(buf, f, &plan[i]);
        f += (size_t)(plan[i].len * RATE);
        if (i > 0) seg[i - 1] = (Segment){plan[i].name, t, plan[i].len, 0, 0};
        t += plan[i].len;
    }
    SDL_AudioSpec spec = {SDL_AUDIO_F32, CHANNELS, RATE};
    SDL_AudioDeviceID dev = list_devices(0);
    SDL_AudioStream *stream = dev ? SDL_OpenAudioDeviceStream(dev, &spec, NULL, NULL) : NULL;
    if (!stream) {
        out("ERROR: cannot open the DualSense audio device: %s\n", dev ? SDL_GetError() : "not found");
        SDL_free(buf);
        return 1;
    }
    nsamples = 0;
    SDL_PutAudioStreamData(stream, buf, (int)(frames * CHANNELS * sizeof(float)));
    SDL_FlushAudioStream(stream);
    Uint64 t0 = SDL_GetTicksNS();
    SDL_ResumeAudioStreamDevice(stream);
    if (interrupt == 2) { // a second of trigger changes in the middle of the audio, as a bow being drawn sends
        Uint8 effect[11];
        record_for(pad, 2500);
        for (int i = 0; i < 20; i++) {
            trig_feedback(effect, 6, 1 + i % 6);
            send_triggers(pad, effect, effect, "L2+R2 resistance");
            record_for(pad, 50);
        }
        trig_off(effect);
        send_triggers(pad, effect, effect, "off");
    }
    if (interrupt == 1) { // 200 ms of rumble in the middle of the audio
        record_for(pad, 2500);
        out("rumble 0x8000 on at %.3f s", (SDL_GetTicksNS() - t0) / 1e9);
        SDL_RumbleGamepad(pad, 0x8000, 0x8000, 1000);
        record_for(pad, 200);
        SDL_RumbleGamepad(pad, 0, 0, 0);
        out(", 0,0 at %.3f s\n", (SDL_GetTicksNS() - t0) / 1e9);
    }
    record_for(pad, (Uint64)(t * 1000) + 300 - (interrupt == 2 ? 3500 : interrupt ? 2700 : 0));
    SDL_DestroyAudioStream(stream);
    SDL_free(buf);
    report_segments(mode, seg, nplan - 1, t0);
    write_csv(prefix, mode, t0);
    return 0;
}

// Report body that only touches the haptics bits: motors at 0, 0x02 and ucEnableBits3 0x04 clear.
static void send_audio_mode(SDL_Gamepad *pad, Uint8 bits1) {
    DS5Effects e;
    SDL_zero(e);
    e.ucEnableBits1 = bits1;
    bool ok = SDL_SendGamepadEffect(pad, &e, sizeof e);
    out("SDL_SendGamepadEffect ucEnableBits1=%02x ucEnableBits3=00 motors 0: %s\n", bits1, ok ? "ok" : SDL_GetError());
}

static int run_tone(const char *prefix, const char *before) {
    static const char *const steps[] = {"none", "rumble", "rumble-restore01", "rumble-restore00", "rumble-held",
                                        "interrupt", "triggers"};
    int step = -1;
    for (int i = 0; i < (int)SDL_arraysize(steps); i++) if (!strcmp(before, steps[i])) step = i;
    if (step < 0) {
        out("ERROR: unknown tone step %s\n", before);
        return 2;
    }
    out("\n=== tone (before: %s) ===\n", before);
    system_volume(-1);
    SDL_Gamepad *pad = open_pad();
    if (!pad) return 1;
    record_for(pad, 300);
    if (step >= 1 && step <= 3) {
        bool on = SDL_RumbleGamepad(pad, 0x8000, 0x8000, 200);
        nsamples = 0;
        Uint64 t0 = SDL_GetTicksNS();
        record_for(pad, 200);
        Stats st = stats_window(t0, 0.05, 0.2);
        bool off = SDL_RumbleGamepad(pad, 0, 0, 0);
        out("rumble 0x8000 200 ms: %s, acc_rms %.3f; rumble 0,0: %s\n", on ? "ok" : SDL_GetError(), st.acc_rms,
            off ? "ok" : SDL_GetError());
        record_for(pad, 500); // let the motors stop
    }
    if (step == 2) send_audio_mode(pad, DS5_ENABLE_RUMBLE_EMULATION);
    if (step == 3) send_audio_mode(pad, 0);
    // The weakest nonzero rumble (1/255) keeps the pad in rumble mode. It still shakes the pad
    // (about 0.9 m/s^2), but far less than a working tone.
    if (step == 4) out("rumble 0x0100 held: %s\n", SDL_RumbleGamepad(pad, 0x0100, 0x0100, 60000) ? "ok" : SDL_GetError());
    record_for(pad, 200);
    const Tone plan[] = {
        {"preroll (not measured)", 0.5, 0, 0, 0, 0},
        {"silence 1", 0.8, 0, 0, 0, 0},
        {"ch3 120Hz", 0.8, 1 << 2, 120, 120, 0},
        {"silence 2", 0.8, 0, 0, 0, 0},
        {"ch4 120Hz", 0.8, 1 << 3, 120, 120, 0},
        {"silence 3", 0.8, 0, 0, 0, 0},
        {"ch3+ch4 120Hz", 0.8, (1 << 2) | (1 << 3), 120, 120, 0},
        {"silence 4", 0.8, 0, 0, 0, 0},
    };
    const Tone longtone[] = {
        {"preroll (not measured)", 0.5, 0, 0, 0, 0},
        {"silence 1", 1.0, 0, 0, 0, 0},
        {"ch3+ch4 120Hz before", 1.0, (1 << 2) | (1 << 3), 120, 120, 0},
        {"ch3+ch4 120Hz during", 1.0, (1 << 2) | (1 << 3), 120, 120, 0},
        {"ch3+ch4 120Hz after", 1.5, (1 << 2) | (1 << 3), 120, 120, 0},
        {"silence 2", 1.0, 0, 0, 0, 0},
    };
    int rc = step >= 5 ? play_and_report(pad, "tone", prefix, longtone, (int)SDL_arraysize(longtone), step - 4)
                       : play_and_report(pad, "tone", prefix, plan, (int)SDL_arraysize(plan), 0);
    if (step == 4) {
        SDL_RumbleGamepad(pad, 0, 0, 0);
        SDL_Delay(300);
    }
    SDL_CloseGamepad(pad);
    return rc;
}

// `points` is a list like "160:0.2,80:0.9" (Hz:amplitude); NULL runs the default grid.
static int run_response(const char *prefix, const char *points) {
    static const double freqs[] = {40, 80, 160, 320, 640}, amps[] = {0.055, 0.11, 0.3, 1.0};
    static char names[40][32];
    double pt[20][2];
    Tone plan[2 + 2 * 40];
    int npt = 0, n = 0, k = 0;
    if (points) {
        for (const char *c = points; c && npt < 20; c = strchr(c, ','), c = c ? c + 1 : NULL) {
            if (sscanf(c, "%lf:%lf", &pt[npt][0], &pt[npt][1]) != 2 || pt[npt][0] <= 0 || pt[npt][1] <= 0 ||
                pt[npt][1] > 1) {
                out("ERROR: bad point list %s\n", points);
                return 2;
            }
            npt++;
        }
    } else {
        for (int f = 0; f < 5; f++)
            for (int a = 0; a < 4; a++, npt++) { pt[npt][0] = freqs[f]; pt[npt][1] = amps[a]; }
    }
    out("\n=== response ===\n");
    system_volume(-1);
    SDL_Gamepad *pad = open_pad();
    if (!pad) return 1;
    record_for(pad, 300);
    plan[n++] = (Tone){"preroll (not measured)", 0.5, 0, 0, 0, 0};
    plan[n++] = (Tone){"silence", 1.0, 0, 0, 0, 0};
    for (int ch = 2; ch < 4; ch++) {
        for (int i = 0; i < npt; i++, k++) {
            SDL_snprintf(names[k], sizeof names[k], "ch%d %.0fHz amp %.3f", ch + 1, pt[i][0], pt[i][1]);
            plan[n++] = (Tone){names[k], 0.9, 1 << ch, pt[i][0], pt[i][0], pt[i][1]};
            plan[n++] = (Tone){"silence", 0.8, 0, 0, 0, 0};
        }
    }
    int rc = play_and_report(pad, "response", prefix, plan, n, 0);
    SDL_CloseGamepad(pad);
    return rc;
}

// ---------------------------------------------------------------- triggers

// Effect encodings (DualSense "zone" trigger modes, as used by DSX / Nielk1's notes).
static void trig_off(Uint8 *d) { memset(d, 0, 11); d[0] = 0x05; }

static void trig_feedback(Uint8 *d, int position, int strength) { // 0x21: resistance from zone `position` (0-9), strength 1-8
    Uint32 active = 0, forces = 0;
    memset(d, 0, 11);
    for (int i = position; i < 10; i++) {
        forces |= (Uint32)((strength - 1) & 7) << (3 * i);
        active |= 1u << i;
    }
    d[0] = 0x21; d[1] = active & 0xff; d[2] = (active >> 8) & 0xff;
    d[3] = forces & 0xff; d[4] = (forces >> 8) & 0xff; d[5] = (forces >> 16) & 0xff; d[6] = (forces >> 24) & 0xff;
}

static void trig_weapon(Uint8 *d, int start, int end, int strength) { // 0x25: click between zones start (2-7) and end (start+1..8)
    Uint16 ss = (Uint16)((1u << start) | (1u << end));
    memset(d, 0, 11);
    d[0] = 0x25; d[1] = ss & 0xff; d[2] = ss >> 8; d[3] = (Uint8)(strength - 1);
}

static void trig_vibration(Uint8 *d, int position, int amplitude, int freq) { // 0x26: vibration from zone `position`, amplitude 1-8, Hz
    Uint32 active = 0, amps = 0;
    memset(d, 0, 11);
    for (int i = position; i < 10; i++) {
        amps |= (Uint32)((amplitude - 1) & 7) << (3 * i);
        active |= 1u << i;
    }
    d[0] = 0x26; d[1] = active & 0xff; d[2] = (active >> 8) & 0xff;
    d[3] = amps & 0xff; d[4] = (amps >> 8) & 0xff; d[5] = (amps >> 16) & 0xff; d[6] = (amps >> 24) & 0xff;
    d[9] = (Uint8)freq;
}

static bool send_triggers(SDL_Gamepad *pad, const Uint8 *right, const Uint8 *left, const char *what) {
    DS5Effects e;
    SDL_zero(e);
    e.ucEnableBits1 = DS5_ENABLE_RIGHT_TRIGGER | DS5_ENABLE_LEFT_TRIGGER;
    memcpy(e.rgucRightTriggerEffect, right, 11);
    memcpy(e.rgucLeftTriggerEffect, left, 11);
    bool ok = SDL_SendGamepadEffect(pad, &e, sizeof e);
    out("  send %-34s R=%02x %02x %02x %02x %02x %02x %02x .. %02x  L=%02x .. -> %s%s\n", what, right[0], right[1],
        right[2], right[3], right[4], right[5], right[6], right[9], left[0], ok ? "ok" : "ERROR ",
        ok ? "" : SDL_GetError());
    return ok;
}

static int run_triggers(const char *prefix) {
    out("\n=== triggers ===\n");
    SDL_Gamepad *pad = open_pad();
    if (!pad) return 1;
    Uint8 off[11], res[11], weap[11], vib[11], legacy[11] = {0x06, 15, 63, 128, 0, 0, 0, 0, 0, 0, 0};
    trig_off(off);
    trig_feedback(res, 0, 8);
    trig_weapon(weap, 2, 6, 8);
    trig_vibration(vib, 0, 8, 100);
    struct { const char *name; double len; const Uint8 *r, *l; } plan[] = {
        {"baseline (off)", 1.5, off, off},
        {"R2 resistance 0x21 full", 1.5, res, off},
        {"R2 weapon 0x25 z2-6 s8", 1.5, weap, off},
        {"L2+R2 vibration 0x26 100Hz", 2.0, vib, vib},
        {"L2+R2 legacy 0x06 (SDL test)", 2.0, legacy, legacy},
        {"off again", 1.5, off, off},
    };
    const int nplan = (int)SDL_arraysize(plan);
    int errors = 0;
    record_for(pad, 300);
    nsamples = 0;
    Uint64 t0 = SDL_GetTicksNS();
    Segment seg[MAX_SEGMENTS];
    double t = 0;
    for (int i = 0; i < nplan; i++) {
        if (!send_triggers(pad, plan[i].r, plan[i].l, plan[i].name)) errors++;
        record_for(pad, (Uint64)(plan[i].len * 1000));
        seg[i] = (Segment){plan[i].name, t, plan[i].len, 0, 0};
        t += plan[i].len;
    }
    // Segment "silence" reference for xsil: the baseline and final off.
    seg[0].name = "silence (baseline, off)";
    seg[nplan - 1].name = "silence (off again)";
    report_segments("triggers", seg, nplan, t0);
    json_key("trigger_send_errors");
    fprintf(json, "%d", errors);
    out("trigger sends with error: %d (force must be checked by hand: pending Daniel)\n", errors);
    write_csv(prefix, "triggers", t0);
    SDL_CloseGamepad(pad);
    return errors ? 1 : 0;
}

// ---------------------------------------------------------------- cleanup

static void leave_clean(void) {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (int i = 0; i < count; i++) {
        if (SDL_GetGamepadTypeForID(ids[i]) != SDL_GAMEPAD_TYPE_PS5) continue;
        SDL_Gamepad *pad = SDL_OpenGamepad(ids[i]);
        if (!pad) continue;
        Uint8 off[11];
        trig_off(off);
        out("\ncleanup:\n");
        send_triggers(pad, off, off, "triggers off");
        SDL_RumbleGamepad(pad, 0, 0, 0);
        SDL_Delay(300); // effects go out on SDL's rumble thread
        SDL_CloseGamepad(pad);
    }
    SDL_free(ids);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s list|haptic|triggers|all|tone|response|volume <out-prefix> [tone step | Hz:amp,... | volume]\n", argv[0]);
        return 2;
    }
    const char *mode = argv[1], *prefix = argv[2];
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s.txt", prefix);
    txt = fopen(path, "w");
    SDL_snprintf(path, sizeof path, "%s.json", prefix);
    json = fopen(path, "w");
    if (!txt || !json) {
        fprintf(stderr, "cannot write %s.*\n", prefix);
        return 2;
    }
    fputc('{', json);

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        out("ERROR: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    int v = SDL_GetVersion();
    out("ds_probe mode=%s SDL %d.%d.%d\n", mode, SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v),
        SDL_VERSIONNUM_MICRO(v));
    SDL_Delay(500); // let HIDAPI enumerate the pad
    SDL_UpdateGamepads();

    int rc = 0;
    int all = !strcmp(mode, "all");
    if (all || !strcmp(mode, "list")) {
        out("\n=== list ===\n");
        SDL_AudioDeviceID ds = list_devices(1);
        system_volume(-1);
        json_key("dualsense_audio_found");
        fputs(ds ? "true" : "false", json);
        if (!ds) { out("ERROR: no DualSense audio device\n"); rc = 1; }
    }
    if (all || !strcmp(mode, "haptic")) rc |= run_haptic(prefix);
    if (all || !strcmp(mode, "triggers")) rc |= run_triggers(prefix);
    // These modes set no trigger effects. They skip the cleanup because its reports would reset
    // the haptics mode that the next run has to observe.
    if (!strcmp(mode, "tone")) rc |= run_tone(prefix, argc > 3 ? argv[3] : "none");
    else if (!strcmp(mode, "response")) rc |= run_response(prefix, argc > 3 ? argv[3] : NULL);
    else if (!strcmp(mode, "volume")) rc |= system_volume(argc > 3 ? (float)SDL_clamp(SDL_atof(argv[3]), 0, 1) : -1);
    else leave_clean();

    json_key("rc");
    fprintf(json, "%d", rc);
    fputs("\n}\n", json);
    fclose(json);
    out("done rc=%d\n", rc);
    fclose(txt);
    SDL_Quit();
    return rc;
}
