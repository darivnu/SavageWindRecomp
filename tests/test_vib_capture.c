// HD rumble capture writer (runtime/dualsense/vib_capture.c) with synthetic values: no game, no controller.
// Checks the CSV format (what tools/dualsense/hd_haptics_wav reads), change-only rows, keep-alive rows, flush while
// open, close, the handle -> side mapping and the env-driven game hook. make test-vib-capture
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../runtime/dualsense/vib_capture.h"

// setenv and TMPDIR are POSIX: MinGW / UCRT has _putenv_s, and Windows keeps its temporary folder in TEMP.
static int set_env(const char *name, const char *value) {
#ifdef _WIN32
    return _putenv_s(name, value);
#else
    return setenv(name, value, 1);
#endif
}

static const char *temp_dir(void) {
#ifdef _WIN32
    const char *d = getenv("TEMP");
    if (!d) d = getenv("TMP");
    return d ? d : ".";
#else
    const char *d = getenv("TMPDIR");
    return d ? d : "/tmp";
#endif
}

#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);               \
            fprintf(stderr, __VA_ARGS__);                                      \
            fprintf(stderr, "\n");                                             \
            return 1;                                                          \
        }                                                                      \
    } while (0)

typedef struct { double t; int side; float la, lf, ha, hf; } Row;

// Reads the data rows of a capture; returns how many, or -1 on a line that is neither a comment, the header nor a row.
static int read_rows(const char *path, Row *rows, int max, int *comments) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[256];
    int n = 0, header = 0;
    *comments = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') { (*comments)++; continue; }
        if (!strcmp(line, "t_ms,side,low_amp,low_freq,high_amp,high_freq\n")) { header++; continue; }
        Row r;
        char end;
        if (sscanf(line, "%lf,%d,%f,%f,%f,%f%c", &r.t, &r.side, &r.la, &r.lf, &r.ha, &r.hf, &end) != 7 || end != '\n')
            return fclose(f), -1;
        if (n < max) rows[n] = r;
        n++;
    }
    fclose(f);
    return header == 1 ? n : -1;
}

static char path[256];

static int test_format_and_change_only(void) {
    VibCapture *c = vib_capture_open(path, 1000, 0);
    CHECK(c, "open %s", path);
    VibrationValue idle = {0, 160, 0, 320}, hit = {0.8f, 180, 0.5f, 360}, hit2 = {0.4f, 180, 0.25f, 360};
    CHECK(vib_capture_push(c, 0, 0, &idle), "first value of the left side is written");
    CHECK(vib_capture_push(c, 0, 1, &idle), "first value of the right side is written");
    CHECK(!vib_capture_push(c, 5, 0, &idle), "same value again is not");
    CHECK(!vib_capture_push(c, 5, 1, &idle), "same value again is not (right)");
    CHECK(vib_capture_push(c, 16.7, 1, &hit), "a change is written");
    CHECK(!vib_capture_push(c, 33.3, 1, &hit), "the same change again is not");
    CHECK(vib_capture_push(c, 50, 1, &hit2), "another change is");
    CHECK(!vib_capture_push(c, 50, 2, &hit2), "side 2 is refused");
    CHECK(!vib_capture_push(c, 50, -1, &hit2), "side -1 is refused");
    vib_capture_close(c);

    Row r[16];
    int comments;
    int n = read_rows(path, r, 16, &comments);
    CHECK(n == 4, "4 rows, got %d", n);
    CHECK(comments == 1, "one comment line, got %d", comments);
    CHECK(r[0].t == 0 && r[0].side == 0 && r[0].la == 0 && r[0].lf == 160 && r[0].ha == 0 && r[0].hf == 320, "row 0");
    CHECK(r[1].side == 1, "row 1 side");
    CHECK(r[2].t == 16.7 && r[2].side == 1 && r[2].la == 0.8f && r[2].lf == 180 && r[2].ha == 0.5f && r[2].hf == 360,
          "row 2: %.3f %d %f %f %f %f", r[2].t, r[2].side, r[2].la, r[2].lf, r[2].ha, r[2].hf);
    CHECK(r[3].t == 50 && r[3].la == 0.4f && r[3].ha == 0.25f, "row 3");
    for (int i = 1; i < n; i++) CHECK(r[i].t >= r[i - 1].t, "times never go backwards");
    return 0;
}

static int test_keepalive(void) {
    VibCapture *c = vib_capture_open(path, 100, 0);
    CHECK(c, "open");
    VibrationValue v = {0.3f, 120, 0.1f, 240};
    int written = 0;
    for (int frame = 0; frame <= 60; frame++)  // one second at 60 Hz, never changing
        written += vib_capture_push(c, frame * 1000.0 / 60, 0, &v);
    vib_capture_close(c);
    // 0, then one every >= 100 ms: 100.0 (frame 6), 200.0 (12) ... 1000 (60) -> 11 rows
    CHECK(written == 11, "11 keep-alive rows for a steady second, got %d", written);
    Row r[32];
    int comments, n = read_rows(path, r, 32, &comments);
    CHECK(n == 11, "11 rows in the file, got %d", n);
    for (int i = 1; i < n; i++) CHECK(r[i].t - r[i - 1].t >= 99.9, "rows at least the keep-alive apart");
    return 0;
}

static int test_flush_while_open(void) {
    VibCapture *c = vib_capture_open(path, 1000, 0);
    CHECK(c, "open");
    VibrationValue v = {0.5f, 160, 0.5f, 320};
    for (int i = 0; i < 100; i++) {
        v.low_amplitude = (float)i / 100;
        vib_capture_push(c, i, i & 1, &v);
    }
    vib_capture_flush(c);
    Row r[128];
    int comments, n = read_rows(path, r, 128, &comments);  // (the file is still open for writing)
    CHECK(n == 100, "flush puts every queued row in the file, got %d", n);
    // and the writer flushes by itself too, without an explicit flush
    vib_capture_push(c, 200, 0, &(VibrationValue){1, 1, 1, 1});
    usleep(400 * 1000);
    n = read_rows(path, r, 128, &comments);
    CHECK(n == 101, "the writer flushes on its own within 400 ms, got %d", n);
    CHECK(vib_capture_dropped(c) == 0, "nothing dropped");
    vib_capture_close(c);
    return 0;
}

static int test_many_values(void) {  // more than the ring holds, as fast as possible: nothing lost or reordered
    VibCapture *c = vib_capture_open(path, 1000, 0);
    CHECK(c, "open");
    int queued = 0;
    for (int i = 0; i < 50000; i++) {
        VibrationValue v = {(float)(i % 1000) / 1000, 160, 0, 320};
        queued += vib_capture_push(c, i * 0.1, 0, &v);
    }
    uint64_t dropped = vib_capture_dropped(c);
    vib_capture_close(c);
    static Row r[50000];
    int comments, n = read_rows(path, r, 50000, &comments);
    CHECK(n == queued, "rows %d == queued %d", n, queued);
    CHECK((uint64_t)queued + dropped == 50000, "queued %d + dropped %llu == 50000", queued, (unsigned long long)dropped);
    CHECK(comments == (dropped ? 2 : 1), "a drop count comment only when something was dropped");
    for (int i = 1; i < n; i++) CHECK(r[i].t > r[i - 1].t, "in order");
    return 0;
}

static int test_sides(void) {
    // handles as input.c's hid_vibration_handles gives them: type 3, player 0 or handheld (0x20), device bit 16
    CHECK(vib_capture_side(0x00000003) == 0, "player 0 left");
    CHECK(vib_capture_side(0x00010003) == 1, "player 0 right");
    CHECK(vib_capture_side(0x00002003) == 0, "handheld left");
    CHECK(vib_capture_side(0x00012003) == 1, "handheld right");
    CHECK(vib_capture_side(0x00000103) == -1, "player 1 is not ours");
    CHECK(vib_capture_side(0x00000004) == -1, "another type is not ours");
    return 0;
}

static int test_game_hook(void) {  // the env-driven path hid_set.c calls, with its own clock
    set_env("SAVAGEWIND_VIB_CAPTURE", path);
    VibrationValue a = {0.2f, 150, 0.4f, 300}, b = {0, 160, 0, 320};
    vib_capture_send(0x00010003, &a);
    vib_capture_send(0x00010003, &a);  // unchanged: not written
    vib_capture_send(0x00000103, &a);  // not our player: not written
    usleep(20 * 1000);
    vib_capture_send(0x00010003, &b);
    usleep(400 * 1000);                // the writer flushes by itself
    Row r[8];
    int comments, n = read_rows(path, r, 8, &comments);
    CHECK(n == 2, "2 rows from the hook, got %d", n);
    CHECK(r[0].side == 1 && r[0].t >= 0 && r[0].t < 5, "first row at ~0 ms, right side (t %.3f)", r[0].t);
    CHECK(r[1].t >= 15, "monotonic clock moves (t %.3f)", r[1].t);
    CHECK(comments == 2, "the hook's header has the wall clock anchor (t0_unix_ms), got %d comments", comments);
    return 0;  // (closed by the atexit handler)
}

int main(void) {
    snprintf(path, sizeof path, "%s/vib_capture_test_%d.csv", temp_dir(), (int)getpid());
    int fail = test_format_and_change_only() || test_keepalive() || test_flush_while_open() || test_many_values() ||
               test_sides() || test_game_hook();
    if (!fail) printf("vib_capture: all tests passed\n");
    return fail;
}
