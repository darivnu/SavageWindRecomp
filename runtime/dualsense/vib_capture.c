// HD rumble capture to CSV (vib_capture.h).
#include "vib_capture.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { RING = 8192, FLUSH_MS = 100 };

typedef struct { double t_ms; int side; VibrationValue v; } Row;

struct VibCapture {
    FILE *f;
    double keepalive_ms;
    pthread_mutex_t lock;
    pthread_cond_t wake, done;
    pthread_t writer;
    Row ring[RING];
    uint64_t head, tail, written;  // head: next free slot; tail: next row to write; written: rows in the file
    uint64_t dropped;
    bool stop;
    // change detection, per side (game thread side of the lock)
    bool have[2];
    VibrationValue last[2];
    double last_t[2];
};

static bool same(const VibrationValue *a, const VibrationValue *b) { return memcmp(a, b, sizeof *a) == 0; }

static void write_row(FILE *f, const Row *r) {
    fprintf(f, "%.3f,%d,%.4f,%.2f,%.4f,%.2f\n", r->t_ms, r->side, r->v.low_amplitude, r->v.low_frequency,
            r->v.high_amplitude, r->v.high_frequency);
}

static void *writer_main(void *arg) {
    VibCapture *c = arg;
    pthread_mutex_lock(&c->lock);
    for (;;) {
        while (c->tail != c->head) {
            Row r = c->ring[c->tail % RING];
            c->tail++;
            pthread_mutex_unlock(&c->lock);
            write_row(c->f, &r);
            pthread_mutex_lock(&c->lock);
        }
        pthread_mutex_unlock(&c->lock);
        fflush(c->f);
        pthread_mutex_lock(&c->lock);
        c->written = c->tail;
        pthread_cond_broadcast(&c->done);
        if (c->stop && c->tail == c->head) break;
        if (c->tail == c->head) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += FLUSH_MS * 1000000L;
            if (ts.tv_nsec >= 1000000000L) ts.tv_sec++, ts.tv_nsec -= 1000000000L;
            pthread_cond_timedwait(&c->wake, &c->lock, &ts);
        }
    }
    pthread_mutex_unlock(&c->lock);
    return NULL;
}

VibCapture *vib_capture_open(const char *path, double keepalive_ms, double unix_ms_at_zero) {
    FILE *f = fopen(path, "w");
    if (!f) return NULL;
    VibCapture *c = calloc(1, sizeof *c);
    if (!c) return fclose(f), NULL;
    c->f = f;
    c->keepalive_ms = keepalive_ms > 0 ? keepalive_ms : 1000;
    pthread_mutex_init(&c->lock, NULL);
    pthread_cond_init(&c->wake, NULL);
    pthread_cond_init(&c->done, NULL);
    fprintf(f, "# Savage Wind HD rumble capture (SAVAGEWIND_VIB_CAPTURE); keep-alive %.0f ms\n", c->keepalive_ms);
    if (unix_ms_at_zero > 0) fprintf(f, "# t0_unix_ms=%.3f\n", unix_ms_at_zero);
    fputs("t_ms,side,low_amp,low_freq,high_amp,high_freq\n", f);
    fflush(f);
    if (pthread_create(&c->writer, NULL, writer_main, c) != 0) {
        fclose(f);
        free(c);
        return NULL;
    }
    return c;
}

bool vib_capture_push(VibCapture *c, double t_ms, int side, const VibrationValue *value) {
    if (!c || side < 0 || side > 1 || !value) return false;
    bool queued = false;
    pthread_mutex_lock(&c->lock);
    if (!c->have[side] || !same(&c->last[side], value) || t_ms - c->last_t[side] >= c->keepalive_ms) {
        if (c->head - c->tail < RING) {
            c->ring[c->head % RING] = (Row){t_ms, side, *value};
            c->head++;
            queued = true;
        } else {
            c->dropped++;
        }
        // (a dropped change still counts as seen: the next differing value is written, not this one late)
        c->have[side] = true;
        c->last[side] = *value;
        c->last_t[side] = t_ms;
        if (c->head - c->tail >= RING / 2) pthread_cond_signal(&c->wake);
    }
    pthread_mutex_unlock(&c->lock);
    return queued;
}

void vib_capture_flush(VibCapture *c) {
    if (!c) return;
    pthread_mutex_lock(&c->lock);
    uint64_t want = c->head;
    pthread_cond_signal(&c->wake);
    while (c->written < want) pthread_cond_wait(&c->done, &c->lock);
    pthread_mutex_unlock(&c->lock);
}

uint64_t vib_capture_dropped(VibCapture *c) {
    if (!c) return 0;
    pthread_mutex_lock(&c->lock);
    uint64_t d = c->dropped;
    pthread_mutex_unlock(&c->lock);
    return d;
}

void vib_capture_close(VibCapture *c) {
    if (!c) return;
    pthread_mutex_lock(&c->lock);
    c->stop = true;
    pthread_cond_signal(&c->wake);
    pthread_mutex_unlock(&c->lock);
    pthread_join(c->writer, NULL);
    if (c->dropped) fprintf(c->f, "# dropped %llu values (ring full)\n", (unsigned long long)c->dropped);
    fclose(c->f);
    pthread_mutex_destroy(&c->lock);
    pthread_cond_destroy(&c->wake);
    pthread_cond_destroy(&c->done);
    free(c);
}

// The same mapping as vibration.c's device(): the handles input.c hands out for our one player / handheld.
int vib_capture_side(uint32_t handle) {
    uint32_t id = (handle >> 8) & 0xff;
    return (handle & 0xfffe00ffu) == 3 && (id == 0 || id == 0x20) ? (int)((handle >> 16) & 1) : -1;
}

// ------------------------------------------------------------------ the game's capture
static _Atomic int state;  // 0 not looked yet, 1 off, 2 on
static pthread_mutex_t open_lock = PTHREAD_MUTEX_INITIALIZER;
static VibCapture *game_capture;
static struct timespec t0;

static void close_at_exit(void) {
    pthread_mutex_lock(&open_lock);
    VibCapture *c = game_capture;
    game_capture = NULL;
    atomic_store(&state, 1);
    pthread_mutex_unlock(&open_lock);
    vib_capture_close(c);
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)(ts.tv_sec - t0.tv_sec) * 1000.0 + (double)(ts.tv_nsec - t0.tv_nsec) / 1e6;
}

static void open_game_capture(void) {
    pthread_mutex_lock(&open_lock);
    if (atomic_load(&state) == 0) {
        const char *path = getenv("SAVAGEWIND_VIB_CAPTURE");
        const char *ka = getenv("SAVAGEWIND_VIB_CAPTURE_KEEPALIVE_MS");
        if (path && *path) {
            struct timespec wall;
            clock_gettime(CLOCK_MONOTONIC, &t0);
            clock_gettime(CLOCK_REALTIME, &wall);
            game_capture = vib_capture_open(path, ka ? atof(ka) : 1000, (double)wall.tv_sec * 1000.0 + (double)wall.tv_nsec / 1e6);
            if (game_capture) {
                atexit(close_at_exit);
                fprintf(stderr, "[vib_capture] writing %s\n", path);
            } else {
                fprintf(stderr, "[vib_capture] cannot open %s\n", path);
            }
        }
        atomic_store(&state, game_capture ? 2 : 1);
    }
    pthread_mutex_unlock(&open_lock);
}

void vib_capture_send(uint32_t handle, const VibrationValue *value) {
    int s = atomic_load_explicit(&state, memory_order_acquire);
    if (s == 1) return;
    if (s == 0) {
        open_game_capture();
        if (atomic_load(&state) != 2) return;
    }
    int side = vib_capture_side(handle);
    if (side < 0) return;
    pthread_mutex_lock(&open_lock);  // (uncontended: only the exit handler takes it later)
    if (game_capture) vib_capture_push(game_capture, now_ms(), side, value);
    pthread_mutex_unlock(&open_lock);
}
