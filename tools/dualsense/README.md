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

Pending the first run on the PC.
