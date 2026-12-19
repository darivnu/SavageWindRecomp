// Capture of the game's HD rumble to CSV, to study what the game really sends per action (docs/dualsense/).
//
//   SAVAGEWIND_VIB_CAPTURE=<path.csv>              turns it on (relative paths: the working directory)
//   SAVAGEWIND_VIB_CAPTURE_KEEPALIVE_MS=<ms>       an unchanged value is written again after this long (default 1000)
//
// One row per value the game sends through HID 201 / 206 that differs from the last one of that side, plus a
// keep-alive row while an unchanged value keeps coming: t_ms,side,low_amp,low_freq,high_amp,high_freq (side 0 = left
// Joy-Con, 1 = right; t_ms from the monotonic clock, 0 at the first value). The values are the game's, unclamped.
// The same format tools/dualsense/hd_haptics_wav reads, so a capture renders to a 4-channel .wav as it is.
// The game thread only copies the value into a ring; a writer thread formats, writes and flushes it (every 100 ms,
// and at exit). If the ring fills, values are dropped and counted (a comment at the end of the file).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "../vibration.h"

// Called by hid_set.c for every SendVibrationValue(s). Does nothing (one atomic load) unless SAVAGEWIND_VIB_CAPTURE
// is set.
void vib_capture_send(uint32_t handle, const VibrationValue *value);

// The writer itself, with explicit times: what the game hook drives, and what tests/test_vib_capture.c checks.
// unix_ms_at_zero > 0 adds "# t0_unix_ms=<ms>" to the header: the wall clock at t_ms 0, to line a capture up with a
// script's steps (tools/dualsense/vib_capture_run.sh writes them next to it).
typedef struct VibCapture VibCapture;
VibCapture *vib_capture_open(const char *path, double keepalive_ms, double unix_ms_at_zero);
// Queues one value if it is a change for that side or a keep-alive is due; returns whether it was queued.
bool vib_capture_push(VibCapture *c, double t_ms, int side, const VibrationValue *value);
void vib_capture_flush(VibCapture *c);    // waits until everything queued so far is in the file
uint64_t vib_capture_dropped(VibCapture *c);
void vib_capture_close(VibCapture *c);    // flushes, stops the writer, closes the file, frees c
// Side of a vibration handle (as vibration.c reads them): 0 left, 1 right, -1 not our player's.
int vib_capture_side(uint32_t handle);
