# DualSense tools

| File | What it is |
|---|---|
| `ds_probe.c`, `run.cmd`, `run.vbs` | standalone probe of the controller: haptics through USB audio, triggers (below) |
| `hd_haptics_wav.c` | renders a vibration CSV to a 4-channel .wav; example inputs in `sequences/` |
| `vib_capture_run.sh`, `scenarios/` | plays a scripted scenario in the game, hidden and on a copy of a save, and captures its vibration |
| `vib_capture_report.py` | plots and tables of those captures |
| `bow_feel.c` | Link's bow in the hand, without the game: R2 as its string, in three strengths (`make bow-feel`) |
| `effects_report.c` | how a whole session came out, from its log: how long the controller vibrates, what each effect takes up, what reaches the limiter and what plays together (`make effects-report`) |
| `feel_steps.c` | Link's steps, climbing and hooves without the game: walk with the stick and compare three variants, or measure them with the accelerometer (`make feel-steps`) |

How the haptics work, which effects there are and how to add one: `docs/dualsense/` (in Spanish). The effects are data:
`runtime/dualsense/ds_effects_table.h`, one line each.

## Debugging in the game

Environment variables, alone or together. They write to the game's log:

| Variable | Logs |
|---|---|
| `SAVAGEWIND_HAPTICS_EVENTS=1` | every effect asked for, also the ones that do not play and why (`off`, `paused`); weapon wear, blows and their side, trigger changes |
| `SAVAGEWIND_LINK_ACTIONS=1` | each of Link's actions as it starts |
| `SAVAGEWIND_LOG_CONTACTS=1` | every contact event (steps, hits, landings, Stasis, trees), from any actor |
| `SAVAGEWIND_VIBRATION=1` | the vibration the game itself asks for |
| `SAVAGEWIND_VIB_CAPTURE=<file.csv>` | the same, to a file that `hd_haptics_wav` reads |
| `SAVAGEWIND_HAPTICS_TEST=1` | nothing: a pulse on each side when the controller opens, past every gain |

When something is not felt:

1. Not in the log: the event does not arrive. Look at the actions and the contacts.
2. In the log with `: off` or `: paused`: the effects are off, the game has no focus or is paused, or the mode is Classic.
3. In the log and still not felt: try `SAVAGEWIND_HAPTICS_TEST=1`. If its pulse is not felt either, the output is the problem. On Windows, check that the volume of the DualSense is at 100 %.
4. A whole family missing: its hook may not be there. Look for `left out` in the log of `make gen` and run `tools/test_game_sites.py`. Some hooks also say `[gamelib] ... not recognized` as the game starts, but not all.

For a hidden test run add `SAVAGEWIND_HIDDEN=1`, `SAVAGEWIND_NO_AUDIO=1` and `SDL_VIDEO_ALLOW_SCREENSAVER=1`, and point `SAVAGEWIND_SAVE_DIR` and `SAVAGEWIND_SETTINGS` at copies. `SAVAGEWIND_CONTROL=<port>` lets `tools/swctl.py` drive it (`docs/CONTROL.md`).

If you copy `build/` from another worktree, touch the sources that differ first: copied objects can be newer than them, and `make` then leaves them out.

# ds_probe: DualSense probe, hands off

Standalone program (C + SDL3) that checks the two foundations of DualSense support:

1. **Haptics through USB audio.** Over USB the DualSense shows up as a 4-channel audio device. Channels 3 and 4 drive the left and right actuators.
2. **Adaptive triggers.** Sent with `SDL_SendGamepadEffect` using the body of the DualSense output report (SDL's `DS5EffectsState_t`).

The controller measures itself: the accelerometer and gyroscope are recorded while each segment plays, and each segment's RMS (DC removed) is compared with the silent segments.

## Modes

```sh
ds_probe list     out/run1   # audio playback devices: channels, rate, format
ds_probe haptic   out/run1   # tones on channel 3, 4, both and a sweep; RMS per segment
ds_probe triggers out/run1   # trigger effects; RMS per segment and send errors
ds_probe all      out/run1   # all three, in order
ds_probe tone     out/run1 rumble            # 120 Hz tones after a rumble step (see below)
ds_probe response out/run1                   # 40-640 Hz at 0.055, 0.11, 0.3 and 1.0, channels 3 and 4
ds_probe response out/run1 160:0.9,80:0.9    # the same for a chosen list of Hz:amplitude (max 20)
ds_probe volume   out/run1 1.0               # macOS: read or set the system volume of the DualSense output
```

Output:

- `out/run1.txt`: the report.
- `out/run1.json`: the summary.
- `out/run1-<mode>.csv` for `haptic`, `triggers`, `tone` and `response`: raw samples (`t_s, sensor, x, y, z, l2, r2`).

On exit `list`, `haptic`, `triggers` and `all` leave the controller clean: triggers without effect, no rumble, no audio. `tone`, `response` and `volume` set no trigger effects and skip that cleanup, because its reports would reset the haptics mode that the next run has to observe.

### haptic

Opens the device whose name contains "DualSense" or "Wireless Controller" with a 4-channel, 48 kHz, f32 stream. In SDL, 4 channels are FL, FR, BL, BR: index 2 is channel 3 and index 3 is channel 4.

| Segment | Length |
|---|---|
| silence | 1 s |
| 120 Hz on channel 3 only | 1.5 s |
| silence | 1 s |
| 120 Hz on channel 4 only | 1.5 s |
| silence | 1 s |
| 120 Hz on channels 3 and 4 | 1.5 s |
| silence | 1 s |
| log sweep 40 to 600 Hz on channels 3 and 4 | 6 s |
| silence | 1 s |

A 0.5 s unmeasured silence comes first. Each segment is trimmed by 0.25 s on both sides to absorb output latency and actuator ramp-up. The sweep is reported in bands: 40–80, 80–160, 160–320 and 320–600 Hz.

The `xsil` column is the segment RMS divided by the mean of the silent segments. A tone that moves an actuator should be clearly above 1. The accelerometer rate is limited, so high tones arrive aliased: their energy shows, their frequency does not.

### triggers

| Segment | Length | R2 | L2 |
|---|---|---|---|
| baseline | 1.5 s | off (0x05) | off |
| resistance | 1.5 s | 0x21 from zone 0, strength 8 | off |
| weapon | 1.5 s | 0x25 zones 2–6, strength 8 | off |
| vibration | 2 s | 0x26 from zone 0, amplitude 8, 100 Hz | same |
| legacy vibration | 2 s | 0x06 15/63/128 (from SDL's testcontroller) | same |
| off | 1.5 s | off | off |

The program checks that `SDL_SendGamepadEffect` returns no error. Resistance and weapon force cannot be measured without pressing the triggers: that has to be checked by hand. The L2max and R2max columns confirm nobody pressed them during the run.

### tone

Plays 0.8 s of 120 Hz at 0.8 on channel 3, channel 4 and both, after one of these steps:

| Step | What it does |
|---|---|
| `none` | nothing |
| `rumble` | `SDL_RumbleGamepad(0x8000, 0x8000, 200)`, then `0, 0` |
| `rumble-restore01` | the same, then `SDL_SendGamepadEffect` with `ucEnableBits1 = 0x01` and motors at 0 |
| `rumble-restore00` | the same, then `SDL_SendGamepadEffect` with every enable bit at 0 |
| `rumble-held` | rumble `0x0100` active during all the tones |
| `interrupt` | 200 ms of rumble in the middle of a 3.5 s tone, to time the recovery |
| `triggers` | trigger effects sent every 50 ms for one second in the middle of the same tone, as the game does while a bow is drawn |

## Build

MSYS2 UCRT64 on Windows:

```sh
clang -std=c11 -Wall -Wextra -O2 -o ds_probe.exe ds_probe.c $(pkg-config --cflags --libs sdl3) -lm
```

On macOS (Homebrew SDL3):

```sh
clang -std=c11 -Wall -Wextra -O2 -o ds_probe ds_probe.c $(pkg-config --cflags --libs sdl3) -lm -framework CoreAudio -framework CoreFoundation
```

The audio part needs the controller on USB.

## Running on the PC remotely

Audio is not reliable over SSH. The program has to run inside the user's desktop session through an interactive scheduled task. A locked screen is fine, but a session must be logged in. So that no window pops up, the task calls a `.vbs` that runs the `.cmd` hidden:

```bat
schtasks /Create /TN SWDSProbe /TR "wscript.exe C:\path\ds_probe\run.vbs haptic run1" /SC ONCE /ST 23:59 /SD 01/01/2030 /IT /RU <user> /F
schtasks /Run /TN SWDSProbe
rem ... wait for out\run1.done ...
schtasks /Delete /TN SWDSProbe /F
```

`run.vbs` and `run.cmd` live in this folder. `run.cmd` puts `C:\msys64\ucrt64\bin` on PATH, starts `ds_probe.exe` at low priority and writes its exit code to `out\<tag>.done`.

## Results: Windows

First run on the PC, 2026-12-19: Windows 11, SDL 3.4.22, WASAPI, DualSense on USB (`054C:0CE6`), lying still on a desk, nobody touching it.

### Audio device

`Altavoces (3- DualSense Wireless Controller)`: 4 channels, 48000 Hz, `SDL_AUDIO_F32LE`, 480-frame device buffer (1024 when only listed). SDL reports no custom channel map, so the default 4-channel order FL FR BL BR applies: channel 3 is index 2 and channel 4 is index 3.

### haptic

Accelerometer RMS (m/s², DC removed, 250 Hz sampling); `xsil` = RMS over the mean of the silent segments.

| Segment | acc RMS | x | y | z | xsil | gyro RMS |
|---|---|---|---|---|---|---|
| silence 1 | 0.134 | 0.074 | 0.026 | 0.109 | 2.2 | 0.0023 |
| 120 Hz, channel 3 only | 1.542 | 1.475 | 0.214 | 0.399 | 25.2 | 0.0529 |
| silence 2 | 0.056 | 0.024 | 0.023 | 0.046 | 0.9 | 0.0017 |
| 120 Hz, channel 4 only | 4.053 | 1.959 | 1.007 | 3.402 | 66.2 | 0.0601 |
| silence 3 | 0.035 | 0.018 | 0.020 | 0.023 | 0.6 | 0.0016 |
| 120 Hz, channels 3 and 4 | 4.045 | 0.286 | 1.401 | 3.784 | 66.1 | 0.0098 |
| silence 4 | 0.046 | 0.027 | 0.034 | 0.017 | 0.8 | 0.0017 |
| sweep 40–80 Hz | 8.880 | 0.378 | 4.970 | 7.349 | 145.0 | 0.1327 |
| sweep 80–160 Hz | 4.722 | 0.240 | 2.146 | 4.199 | 77.1 | 0.0268 |
| sweep 160–320 Hz | 1.302 | 0.078 | 0.489 | 1.205 | 21.3 | 0.0113 |
| sweep 320–600 Hz | 1.158 | 0.115 | 0.673 | 0.935 | 18.9 | 0.0136 |
| silence 5 | 0.034 | 0.017 | 0.026 | 0.014 | 0.6 | 0.0015 |

Findings:

- **Channels 3 and 4 each drive their own actuator.** Each one alone moves the controller 25× and 66× above silence. Channels 1 and 2 are not needed for haptics.
- **The two actuators are mirror images.** Alone, each one turns the controller (gyro RMS 0.053 and 0.060 rad/s). Played together in phase, the rotation cancels (0.010) and so does most of the x-axis motion (1.5–2.0 → 0.29), while z adds up. That is what two actuators on opposite sides of the body produce. So the mapping channel 3 = left, channel 4 = right is consistent with the data. The sensors alone cannot prove which side is which, so a quick check by hand is still worth doing.
- **Channel 4 is stronger** at the same amplitude (about 2.6× channel 3 at 120 Hz). This could be the actuators themselves or how the controller sits on the desk. The engine may need a per-side gain; it is worth repeating with the controller in hand.
- **Frequency response:** strongest in 40–80 Hz, about half in 80–160 Hz, and around 1/7 above 160 Hz. Above roughly 125 Hz the accelerometer aliases, so those bands show energy, not frequency.
- `silence 1` sits at 2.2× the other silences: the actuators settle for a moment after the stream opens. Ignore it, or open the stream a little before the first effect.

### triggers

All six `SDL_SendGamepadEffect` calls returned no error (`trigger sends with error: 0`), including the cleanup at exit. With the triggers at rest the accelerometer and gyroscope show nothing above silence for any effect (xsil 0.8–1.1), including both trigger vibration modes: the trigger motors only make themselves felt with a finger on the trigger. L2max and R2max stayed at 0. Resistance, weapon and vibration force have to be checked by hand.

On exit the program sent triggers off (`05`) and closed the audio. The controller was left with no effects.

## Results: macOS

2026-12-25: Apple M5, macOS 26.6, SDL 3.4.22, CoreAudio, DualSense on USB (firmware `0x0630`), lying still on a desk. SDL uses its **HIDAPI** driver. Steam was running and had the controller open; its HID traffic was not captured. Values are accelerometer RMS in m/s²; at rest it reads about 0.02.

### System volume

The macOS output volume of the controller was 0.00 (-100 dB), not muted. It only has a main control. It does not attenuate channels 3 and 4:

| Volume | Channel 3 | Channel 4 | Both |
|---|---|---|---|
| 0.00, run 1 | 2.21 | 3.14 | 3.05 |
| 0.00, run 2 | 2.21 | 2.62 | 2.67 |
| 1.00 | 2.11 | 3.00 | 3.18 |

Everything below was measured at 1.00. The value survived closing and reopening the device.

### Does classic rumble turn audio haptics off?

Three runs per case, each in its own process:

| Case | Channel 3 | Channel 4 | Both |
|---|---|---|---|
| a. `none` | 2.05 / 2.69 / 2.42 | 3.11 / 3.74 / 3.63 | 3.28 / 3.44 / 3.46 |
| b. `rumble` | 2.20 / 2.48 / 2.42 | 3.45 / 3.78 / 3.67 | 3.32 / 3.49 / 3.51 |
| c. `none`, right after b | 2.40 / 2.42 / 2.45 | 3.79 / 3.88 / 3.64 | 3.63 / 3.46 / 3.53 |
| d. `rumble-restore01` | 2.58 / 2.44 / 2.41 | 3.79 / 3.97 / 3.63 | 3.21 / 3.47 / 3.57 |
| d. `rumble-restore00` | 2.59 / 2.33 / 2.40 | 3.77 / 3.58 / 3.61 | 3.53 / 3.49 / 3.60 |
| `rumble-held` | 0.90 / 0.86 / 0.82 | 0.87 / 0.95 / 0.84 | 0.93 / 0.88 / 0.83 |

- **Yes, while a nonzero rumble is active.** In `rumble-held` the silences read the same as the tones (0.82 to 0.93): only the motors are felt, the audio is ignored.
- **No, it does not stick.** After `0, 0` audio haptics come back on their own. In `interrupt` the tone is back within about 60 ms (read in 40 ms windows, 3 of 3 runs). No extra report is needed.
- Case c cannot isolate what the previous process left behind: SDL sends reports with the rumble bits clear when it opens the controller.
- Not tested: whether a `0x01` report brings audio back while a rumble is still active.

### Do trigger effects turn audio haptics off?

No. macOS, USB, firmware 0x0630, one run of `tone triggers`: 3.60 m/s² before, 3.57 while 20 effects are sent and 3.55 after, against 0.02 in silence. Those reports set only the two trigger bits (`ucEnableBits1 = 0x0c`).

### Response by frequency and amplitude

Mean of three runs:

| Channel | Tone | 0.055 | 0.11 | 0.3 | 1.0 |
|---|---|---|---|---|---|
| 3 | 40 Hz | 0.021 | 0.022 | 0.418 | 1.770 |
| 3 | 80 Hz | 0.041 | 1.044 | 1.791 | 3.812 |
| 3 | 160 Hz | 0.204 | 0.289 | 0.435 | 1.252 |
| 3 | 320 Hz | 0.120 | 0.147 | 0.199 | 0.615 |
| 3 | 640 Hz | 0.022 | 0.024 | 0.032 | 0.086 |
| 4 | 40 Hz | 0.024 | 0.024 | 0.034 | 2.330 |
| 4 | 80 Hz | 0.044 | 0.102 | 0.382 | 6.866 |
| 4 | 160 Hz | 0.163 | 0.431 | 1.013 | 2.413 |
| 4 | 320 Hz | 0.078 | 0.147 | 0.363 | 1.085 |
| 4 | 640 Hz | 0.026 | 0.024 | 0.038 | 0.102 |

Channel 3 / channel 4 at more levels. Mean of three runs, except two for 60 Hz at 0.4 and for 80 and 120 Hz at 0.2, 0.4 and 0.55:

| Amplitude | 60 Hz | 80 Hz | 120 Hz | 160 Hz |
|---|---|---|---|---|
| 0.2 | - | 1.29 / 0.76 | 0.90 / 1.05 | 0.25 / 0.39 |
| 0.4 | 3.44 / 4.68 | 2.19 / 2.87 | 1.83 / 1.85 | 0.43 / 0.77 |
| 0.55 | - | 2.93 / 4.01 | 1.73 / 2.41 | 0.58 / 1.25 |
| 0.9 | 6.17 / 12.32 | 3.60 / 6.16 | 2.66 / 3.96 | 0.94 / 2.09 |

- The game's typical output (0.055 at 160 Hz) is 8 to 10 times above rest, but 5 to 13 times below 0.9. Whether a hand feels it was not measured.
- The response is not linear. At 40 and 80 Hz weak signals barely move the actuators, so lowering the frequency only pays off together with more gain.
- From 0.2 up, 120 Hz moves the controller about 2 to 4 times as much as 160 Hz.
- Limits: the controller was on a desk, not in a hand. The accelerometer samples at 250 Hz and may filter tones from 160 Hz up, so those rows could read low.
