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
```

Output:

- `out/run1.txt`: the report.
- `out/run1.json`: the summary.
- `out/run1-haptic.csv` and `out/run1-triggers.csv`: raw samples (`t_s, sensor, x, y, z, l2, r2`).

On exit the program always leaves the controller clean: triggers without effect, no rumble, no audio.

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

## Build

MSYS2 UCRT64 on Windows:

```sh
clang -std=c11 -Wall -Wextra -O2 -o ds_probe.exe ds_probe.c $(pkg-config --cflags --libs sdl3) -lm
```

On macOS (Homebrew SDL3), the same without `.exe`. The audio part needs the controller on USB.

## Running on the PC remotely

Audio is not reliable over SSH. The program has to run inside the user's desktop session through an interactive scheduled task. A locked screen is fine, but a session must be logged in. So that no window pops up, the task calls a `.vbs` that runs the `.cmd` hidden:

```bat
schtasks /Create /TN SWDSProbe /TR "wscript.exe C:\path\ds_probe\run.vbs haptic run1" /SC ONCE /ST 23:59 /SD 01/01/2030 /IT /RU <user> /F
schtasks /Run /TN SWDSProbe
rem ... wait for out\run1.done ...
schtasks /Delete /TN SWDSProbe /F
```

`run.vbs` and `run.cmd` live in this folder. `run.cmd` puts `C:\msys64\ucrt64\bin` on PATH, starts `ds_probe.exe` at low priority and writes its exit code to `out\<tag>.done`.

## Results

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
