// DualSense haptics settings (Controls > Vibration mode, Haptics strength; haptics_channel_map in the ini only): saved
// to savagewind.ini and read back, with bad values refused or clamped. make test-haptics-settings
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../runtime/settings.c"
#include "../runtime/hle/bindings.c"
bool input_pad_id_sensor_only(SDL_JoystickID id) { (void)id; return false; }  // (runtime/hle/input.c)
bool input_toggle_sprint_action(bool held) { return held; }  // (runtime/hle/input.c)
GameSites g_site;  // (no game: bindings.c finds no HUD prompt)

const TextLanguage g_text_languages[] = {{"Auto", NULL, NULL}};
const VoiceLanguage g_voice_languages[] = {{"Auto", NULL}};
const int g_ntext_languages = 1, g_nvoice_languages = 1;
int input_pad_family(void) { return 0; }
bool fsr3_upscaler_enabled(void) { return false; }
float winsize_refresh_rate(void) { return 0; }
bool framepace_dialogue_ui(void) { return false; }
bool input_cam_live(void) { return false; }
bool rtr_supported(void) { return true; }  // (settings.c: the ray-traced presets are offered with it)
uint64_t rt_log_bytes;  // (rt.h's LOG: runtime/dispatch.c)
void rt_log_capped(void) {}

static void load_text(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
    settings_reload();
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *path = argv[1];
    setenv("SAVAGEWIND_SETTINGS", path, 1);

    // A new install, with no file: haptics when a DualSense has them, 100 %, the game's low band raised, every effect
    // and the triggers on, actuators on channels 3 and 4.
    remove(path);
    settings_reload();
    assert(g_settings.vibration_mode == VIBRATION_MODE_HAPTICS);
    assert(g_settings.haptics_strength == HAPTICS_STRENGTH_DEFAULT);
    assert(g_settings.rumble && g_settings.rumble_strength == RUMBLE_STRENGTH_DEFAULT);
    assert(g_settings.haptics_low_gain == 16 && g_settings.haptics_high_gain == 1);
    assert(g_settings.haptics_side_gain[0] == 1 && g_settings.haptics_side_gain[1] == 1);
    assert(g_settings.haptics_low_freq_scale == 1 && g_settings.haptics_curve_points == 0);
    assert(g_settings.haptics_effects && g_settings.haptics_steps == 100 && g_settings.adaptive_triggers);
    assert(g_settings.haptics_map[0] == 2 && g_settings.haptics_map[1] == 3);

    // An older file without these keys gets the same; one that has them keeps its own.
    load_text(path, "settings_version = 3\n");
    assert(g_settings.vibration_mode == VIBRATION_MODE_HAPTICS && g_settings.haptics_low_gain == 16);
    load_text(path, "settings_version = 3\nvibration_mode = classic\nhaptics_low_gain = 1\n");
    assert(settings_save_to(path));
    g_settings.vibration_mode = VIBRATION_MODE_HAPTICS;
    g_settings.haptics_low_gain = 16;
    settings_reload();
    assert(g_settings.vibration_mode == VIBRATION_MODE_CLASSIC && g_settings.haptics_low_gain == 1);

    // Round trip.
    g_settings.vibration_mode = VIBRATION_MODE_CLASSIC;
    g_settings.haptics_strength = 150;
    g_settings.haptics_map[0] = 3;
    g_settings.haptics_map[1] = 2;
    assert(settings_save_to(path));
    g_settings.vibration_mode = VIBRATION_MODE_HAPTICS;
    g_settings.haptics_strength = 100;
    g_settings.haptics_map[0] = 2;
    g_settings.haptics_map[1] = 3;
    settings_reload();
    assert(g_settings.vibration_mode == VIBRATION_MODE_CLASSIC);
    assert(g_settings.haptics_strength == 150);
    assert(g_settings.haptics_map[0] == 3 && g_settings.haptics_map[1] == 2);
    FILE *f = fopen(path, "r");
    char line[256];
    int seen = 0;
    while (f && fgets(line, sizeof line, f)) {
        seen += !strcmp(line, "vibration_mode = classic\n");
        seen += !strcmp(line, "haptics_strength = 150\n");
        seen += !strcmp(line, "haptics_channel_map = 3,2\n");
    }
    if (f) fclose(f);
    assert(seen == 3);

    // Bad values: the strength is clamped; an unknown mode or a map out of range leaves the current value.
    load_text(path, "settings_version = 3\nvibration_mode = haptics\nhaptics_strength = 999\nhaptics_channel_map = -1, 1\n");
    assert(g_settings.vibration_mode == VIBRATION_MODE_HAPTICS && g_settings.haptics_strength == HAPTICS_STRENGTH_MAX);
    assert(g_settings.haptics_map[0] == -1 && g_settings.haptics_map[1] == 1);
    load_text(path, "settings_version = 3\nvibration_mode = loud\nhaptics_strength = -5\nhaptics_channel_map = 9,2\n");
    assert(g_settings.vibration_mode == VIBRATION_MODE_HAPTICS && g_settings.haptics_strength == HAPTICS_STRENGTH_MIN);
    assert(g_settings.haptics_map[0] == -1 && g_settings.haptics_map[1] == 1);

    // Tuning keys (ini only): band gains, side gains and the frequency curve, read and written back.
    load_text(path, "settings_version = 3\nhaptics_low_gain = 0.8\nhaptics_high_gain = 2.5\nhaptics_side_gain = 1, 0.4\n"
                    "haptics_low_freq_scale = 0.75\n"
                    "haptics_curve = 40:1, 80:1,160:0.5 , 320:0.14\n");
    assert(g_settings.haptics_low_freq_scale == .75f);
    assert(g_settings.haptics_low_gain == .8f && g_settings.haptics_high_gain == 2.5f);
    assert(g_settings.haptics_side_gain[0] == 1 && g_settings.haptics_side_gain[1] == .4f);
    assert(g_settings.haptics_curve_points == 4 && g_settings.haptics_curve_hz[2] == 160 &&
           g_settings.haptics_curve_gain[2] == .5f && g_settings.haptics_curve_gain[3] == .14f);
    assert(settings_save_to(path));
    g_settings.haptics_curve_points = 0;
    g_settings.haptics_side_gain[1] = 1;
    g_settings.haptics_low_freq_scale = 1;
    settings_reload();
    assert(g_settings.haptics_curve_points == 4 && g_settings.haptics_curve_hz[3] == 320 && g_settings.haptics_side_gain[1] == .4f);
    assert(g_settings.haptics_low_freq_scale == .75f);
    // Our own effects: off, and the repeating ones turned down; the percentage is clamped.
    load_text(path, "settings_version = 3\nhaptics_effects = 0\nhaptics_steps = 40\nadaptive_triggers = 0\n");
    assert(!g_settings.haptics_effects && g_settings.haptics_steps == 40 && !g_settings.adaptive_triggers);
    assert(settings_save_to(path));
    g_settings.haptics_effects = true; g_settings.haptics_steps = 100; g_settings.adaptive_triggers = true;
    settings_reload();
    assert(!g_settings.haptics_effects && g_settings.haptics_steps == 40 && !g_settings.adaptive_triggers);
    load_text(path, "settings_version = 3\nhaptics_effects = 1\nhaptics_steps = 900\n");
    assert(g_settings.haptics_effects && g_settings.haptics_steps == 100);
    // An empty curve is flat, and is what a fresh file holds.
    load_text(path, "settings_version = 3\nhaptics_curve =\n");
    assert(g_settings.haptics_curve_points == 0);
    assert(settings_save_to(path));
    settings_reload();
    assert(g_settings.haptics_curve_points == 0);

    puts("haptics settings: defaults, save / load round trip and bad values checks passed");
    return 0;
}
