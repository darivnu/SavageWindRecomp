// How a session of the game felt, from its log: replays every haptic effect it logged (SAVAGEWIND_HAPTICS_EVENTS=1),
// and the game's own vibration if it was captured (SAVAGEWIND_VIB_CAPTURE), through the real mixer and limiter, and says
// how long the controller vibrates, which effects do it, what reaches the limiter, how far a strong one stands out from
// what plays before it, and which ones start together. Built and run by hand:
//
//   make effects-report && build/effects_report [-g low_gain] [-f from_s] [-t to_s] log.txt [capture.csv]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../runtime/dualsense/ds_effects.c"
#include "../../runtime/dualsense/hd_haptics.h"

uint64_t rt_log_bytes;
void rt_log_capped(void) {}
bool framepace_paused(void) { return false; }
uint64_t plat_now_ns(void) { return 0; }

enum { RATE = 8000, WINDOW = RATE / 50, MAX = 200000 };  // (the engine's lowest: quick, and plenty for 300 Hz)
#define FELT .03f        // RMS of 20 ms from which it counts as vibrating
#define STRONG .6f       // a one-shot of at least this amplitude has to stand out
#define TOGETHER_MS 40   // two different effects this close are one moment
#define TWICE_MS 350     // the same effect again this soon

typedef struct { double t; int effect; float intensity, side, pitch; bool hold; } Logged;
typedef struct { double t; int side; VibrationValue v; } Value;
static Logged events[MAX];
static Value values[MAX];
static int nevents, nvalues;

static int effect_of(const char *name) {
    for (int i = 0; i < DS_EFFECT_COUNT; i++) if (!strcmp(table[i].name, name)) return i;
    return -1;
}

static double read_log(FILE *f) {  // the wall clock at the log's 0, in ms (0: not there)
    char line[512], kind[8], name[32];
    double t, wall, zero = 0;
    float a, s, p;
    while (fgets(line, sizeof line, f)) {
        const char *at = strstr(line, "[haptics] ");
        if (!at) continue;
        if (sscanf(at, "[haptics] clock %lf unix_ms %lf", &t, &wall) == 2) zero = wall - t * 1000;
        if (sscanf(at, "[haptics] %lf %7s %31s intensity %f side %f pitch %f", &t, kind, name, &a, &s, &p) != 6) continue;
        size_t n = strcspn(at, "\n");
        if ((n >= 5 && !strncmp(at + n - 5, ": off", 5)) || (n >= 8 && !strncmp(at + n - 8, ": paused", 8))) continue;
        int e = effect_of(name);
        if (e < 0 || nevents == MAX) continue;
        events[nevents++] = (Logged){t, e, a, s, p, !strcmp(kind, "hold")};
    }
    return zero;
}

static void read_capture(FILE *f, double zero) {
    char line[256];
    double wall = 0, t;
    VibrationValue v;
    int side;
    while (fgets(line, sizeof line, f)) {
        const char *at = strstr(line, "t0_unix_ms=");
        if (at) wall = atof(at + 11);
        if (sscanf(line, "%lf,%d,%f,%f,%f,%f", &t, &side, &v.low_amplitude, &v.low_frequency, &v.high_amplitude,
                   &v.high_frequency) != 6 || nvalues == MAX) continue;
        values[nvalues++] = (Value){(wall + t - zero) / 1000, side, v};
    }
    if (nvalues && (!wall || !zero)) fputs("(no common clock: the capture is left out)\n", stderr), nvalues = 0;
}

// The whole session: only: one effect alone (-1: all of them). game: with the game's vibration. Two samples a frame.
static float *render(double from, double to, int only, bool game, float low_gain, float limit, long *frames) {
    static HdHaptics h;
    HdHapticsParams p;
    hd_haptics_default_params(&p);
    p.sample_rate = RATE, p.low_gain = low_gain, p.limit = limit;
    hd_haptics_init(&h, &p);
    if (h.p.sample_rate != RATE) exit((fputs("the engine plays at another rate\n", stderr), 1));
    hd_haptics_set_mix(&h, ds_effects_mix);
    ds_effects_reset();
    ds_effects_set_live(true);
    seed = 0x2545f491;
    long n = (long)((to - from) * RATE), block = RATE / 200;
    float *out = calloc((size_t)(n + block) * 2, sizeof *out);
    if (!out) exit(1);
    int e = 0, v = 0;
    while (e < nevents && events[e].t < from) e++;
    while (v < nvalues && values[v].t < from) v++;
    for (long i = 0; i < n; i += block) {
        double now = from + (double)(i + block) / RATE;
        for (; e < nevents && events[e].t < now; e++)
            if (only < 0 || events[e].effect == only)
                send((DsEffect)events[e].effect, events[e].intensity, events[e].side, events[e].pitch, events[e].hold);
        for (; v < nvalues && values[v].t < now; v++)
            if (game) hd_haptics_set(&h, values[v].side, &values[v].v, 0);
        hd_haptics_render(&h, out + 2 * i, (int)block, 2, (HdHapticsMap){0, 1});
    }
    *frames = n;
    return out;
}

static float level(const float *x, long at, long len, long n) {  // the louder side's RMS
    double s[2] = {0, 0};
    long m = 0;
    for (long i = at < 0 ? 0 : at; i < at + len && i < n; i++, m++) s[0] += x[2 * i] * x[2 * i], s[1] += x[2 * i + 1] * x[2 * i + 1];
    return m ? (float)sqrt(fmax(s[0], s[1]) / (double)m) : 0;
}
static float loudest(const float *x, double from_s, double len_s, long n) {
    float best = 0;
    for (long i = (long)(from_s * RATE); i < (long)((from_s + len_s) * RATE); i += WINDOW / 2) best = fmaxf(best, level(x, i, WINDOW, n));
    return best;
}
static double felt(const float *x, long n) {  // the part of the time that it vibrates
    long on = 0, all = 0;
    for (long i = 0; i + WINDOW <= n; i += WINDOW, all++) on += level(x, i, WINDOW, n) >= FELT;
    return all ? (double)on / (double)all : 0;
}

int main(int argc, char **argv) {
    float low_gain = 16;
    double from = -1, to = -1;
    int a = 1;
    for (; a + 1 < argc && argv[a][0] == '-'; a += 2) {
        if (argv[a][1] == 'g') low_gain = (float)atof(argv[a + 1]);
        else if (argv[a][1] == 'f') from = atof(argv[a + 1]);
        else if (argv[a][1] == 't') to = atof(argv[a + 1]);
    }
    FILE *f = a < argc ? fopen(argv[a], "r") : NULL;
    if (!f) return fputs("usage: effects_report [-g low_gain] [-f from_s] [-t to_s] log.txt [capture.csv]\n", stderr), 2;
    double zero = read_log(f);
    fclose(f);
    if (++a < argc && (f = fopen(argv[a], "r"))) read_capture(f, zero), fclose(f);
    if (!nevents) return fputs("no effects in the log\n", stderr), 1;
    if (from < 0) from = events[0].t - 1;
    if (to < 0) to = events[nevents - 1].t + 2;

    long n;
    float *all = render(from, to, -1, true, low_gain, 1, &n), *raw = render(from, to, -1, true, low_gain, 1e6f, &n);
    long knee = 0, squeezed = 0;
    for (long i = 0; i < 2 * n; i++) {
        float x = fabsf(raw[i]);
        knee += x > .5f, squeezed += x > .5f && fabsf(all[i]) < .8f * x;
    }
    printf("%.0f s, %d calls%s\n", to - from, nevents, nvalues ? ", with the game's own vibration" : "");
    printf("vibrating %.0f %% of the time; past the limiter's knee %.2f %%, squeezed by over a fifth %.2f %%\n",
           100 * felt(all, n), 50. * (double)knee / (double)n, 50. * (double)squeezed / (double)n);
    if (nvalues) {
        for (int i = 0; i < nevents; i++) events[i].effect = -1 - events[i].effect;
        float *own = render(from, to, 9999, true, low_gain, 1, &n);
        for (int i = 0; i < nevents; i++) events[i].effect = -1 - events[i].effect;
        printf("the game's own alone: vibrating %.1f %%, loudest %.2f\n", 100 * felt(own, n), loudest(own, 0, to - from, n));
        free(own);
    }

    printf("\n%-14s %6s %8s %8s  %s\n", "effect", "calls", "time", "loudest", "stands out from what was there (median, least)");
    for (int k = 0; k < DS_EFFECT_COUNT; k++) {
        int calls = 0, m = 0;
        static float ratio[MAX];
        for (int i = 0; i < nevents; i++) {
            if (events[i].effect != k || events[i].t < from || events[i].t > to) continue;
            calls++;
            if (events[i].hold || table[k].amp * events[i].intensity < STRONG) continue;
            double at = events[i].t - from;
            float before = level(all, (long)((at - .4) * RATE), (long)(.38 * RATE), n);
            ratio[m++] = loudest(all, at, .15, n) / fmaxf(before, FELT);
        }
        if (!calls) continue;
        float *x = render(from, to, k, false, low_gain, 1, &n);
        printf("%-14s %6d %6.1f %% %8.2f", table[k].name, calls, 100 * felt(x, n), loudest(x, 0, to - from, n));
        free(x);
        for (int i = 1; i < m; i++) for (int j = i; j > 0 && ratio[j] < ratio[j - 1]; j--) { float t = ratio[j]; ratio[j] = ratio[j - 1], ratio[j - 1] = t; }
        if (m) printf("  x%.1f, x%.1f", ratio[m / 2], ratio[0]);
        putchar('\n');
    }

    static int pair[DS_EFFECT_COUNT][DS_EFFECT_COUNT];
    for (int i = 0; i < nevents; i++)
        for (int j = i + 1; j < nevents && events[j].t - events[i].t < TWICE_MS / 1000.; j++) {
            const Logged *p = &events[i], *q = &events[j];
            if (p->hold || q->hold) continue;
            double ms = (q->t - p->t) * 1000;
            if (p->effect == q->effect ? ms >= table[p->effect].gap : ms < TOGETHER_MS)
                pair[p->effect < q->effect ? p->effect : q->effect][p->effect < q->effect ? q->effect : p->effect]++;
        }
    printf("\ntogether (within %d ms), or the same one again (within %d ms, and it plays):\n", TOGETHER_MS, TWICE_MS);
    for (int i = 0; i < DS_EFFECT_COUNT; i++) for (int j = i; j < DS_EFFECT_COUNT; j++)
        if (pair[i][j]) printf("  %4d  %s%s%s\n", pair[i][j], table[i].name, i == j ? " again" : " + ", i == j ? "" : table[j].name);
    return 0;
}
