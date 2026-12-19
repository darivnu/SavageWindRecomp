#!/usr/bin/env python3
"""Plots and summarises HD rumble captures (SAVAGEWIND_VIB_CAPTURE, runtime/dualsense/vib_capture.h).

    vib_capture_report.py [-o build/vib_capture] [--threshold 0.01] [--pad-ms 500] capture.csv [...]

For each capture <name>.csv it writes <out>/<name>.png: amplitude and frequency over time, low and high band, left and
right side, on a time axis that starts --pad-ms before the first value above --threshold (or the first step). If
<name>.steps.csv sits next to the capture (tools/dualsense/vib_capture_run.sh writes it) and the capture has its
"# t0_unix_ms=" anchor, the script's steps are drawn as labelled vertical lines. Then <out>/summary.md and
<out>/summary.csv: per capture and side, the active span (first to last value above the threshold), peak and
time-weighted mean amplitude of each band over that span, and the frequency range of each band while it is above
the threshold.

Needs matplotlib (only for the PNGs; --no-plots skips them). Captures and outputs come from the game: keep them under
build/ (git-ignored), never in the repository.
"""
import argparse
import csv
import os
import sys

FIELDS = ("low_amp", "low_freq", "high_amp", "high_freq")


def read_capture(path):
    """Rows as (t_ms, side, low_amp, low_freq, high_amp, high_freq), comments and the header skipped."""
    rows = []
    with open(path, newline="") as f:
        for line in f:
            if not line.strip() or line.startswith("#") or line.startswith("t_ms"):
                continue
            t, side, la, lf, ha, hf = line.strip().split(",")[:6]
            rows.append((float(t), int(side), float(la), float(lf), float(ha), float(hf)))
    rows.sort(key=lambda r: r[0])
    return rows


def read_anchor(path):
    """The capture's "# t0_unix_ms=" anchor, or None."""
    with open(path) as f:
        for line in f:
            if line.startswith("# t0_unix_ms="):
                return float(line.split("=", 1)[1])
            if not line.startswith("#"):
                return None
    return None


def read_steps(path):
    """The steps of <name>.steps.csv next to a capture, as (t_ms in the capture's clock, label), or []."""
    steps_path = os.path.splitext(path)[0] + ".steps.csv"
    t0 = read_anchor(path)
    if t0 is None or not os.path.exists(steps_path):
        return []
    out = []
    with open(steps_path, newline="") as f:
        for row in csv.DictReader(f):
            out.append((float(row["unix_ms"]) - t0, row["step"]))
    return out


def side_series(rows, side):
    """Step series of one side: lists of times and of each field, the value holding until the next row."""
    out = {"t": []}
    for k in FIELDS:
        out[k] = []
    for r in rows:
        if r[1] != side:
            continue
        out["t"].append(r[0])
        for i, k in enumerate(FIELDS):
            out[k].append(r[2 + i])
    return out


def band_stats(s, amp, freq, threshold, end_ms):
    """Peak, time-weighted mean over the active span and frequency range of one band of one side."""
    t = s["t"]
    active = [i for i, a in enumerate(s[amp]) if a > threshold]
    if not active:
        return None
    first, last = active[0], active[-1]
    # the last active value holds until the next row (or the end of the capture)
    span_end = t[last + 1] if last + 1 < len(t) else end_ms
    span = span_end - t[first]
    weighted = 0.0
    for i in range(first, last + 1):
        nxt = t[i + 1] if i + 1 < len(t) else end_ms
        weighted += s[amp][i] * (min(nxt, span_end) - t[i])
    freqs = [s[freq][i] for i in active]
    return {
        "start_ms": t[first],
        "span_ms": span,
        "peak": max(s[amp][i] for i in active),
        "mean": weighted / span if span > 0 else s[amp][first],
        "freq_min": min(freqs),
        "freq_max": max(freqs),
    }


def summarise(name, rows, threshold):
    end_ms = rows[-1][0] if rows else 0.0
    out = []
    for side in (0, 1):
        s = side_series(rows, side)
        low = band_stats(s, "low_amp", "low_freq", threshold, end_ms)
        high = band_stats(s, "high_amp", "high_freq", threshold, end_ms)
        starts = [b["start_ms"] for b in (low, high) if b]
        ends = [b["start_ms"] + b["span_ms"] for b in (low, high) if b]
        out.append({
            "capture": name,
            "side": "left" if side == 0 else "right",
            "rows": len(s["t"]),
            "active_ms": (max(ends) - min(starts)) if starts else 0.0,
            "low": low,
            "high": high,
        })
    return out


def first_active_ms(rows, threshold):
    for r in rows:
        if r[2] > threshold or r[4] > threshold:
            return r[0]
    return rows[0][0] if rows else 0.0


def plot(name, rows, steps, png, threshold, pad_ms):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    starts = [first_active_ms(rows, threshold)] + [t for t, _ in steps]
    t0 = max(0.0, min(starts) - pad_ms)
    end = max([rows[-1][0] if rows else 0.0] + [t + 1000 for t, _ in steps])
    fig, axes = plt.subplots(2, 2, figsize=(12, 6.5), sharex=True)
    colors = {"low": "#2a6fdb", "high": "#e0682b"}
    for col, side in enumerate((0, 1)):
        s = side_series(rows, side)
        if not s["t"]:
            continue
        t = [(x - t0) / 1000.0 for x in s["t"]] + [(end - t0) / 1000.0]
        for band in ("low", "high"):
            amp = s[band + "_amp"] + [s[band + "_amp"][-1]]
            freq = s[band + "_freq"] + [s[band + "_freq"][-1]]
            axes[0][col].step(t, amp, where="post", color=colors[band], label=band + " band", linewidth=1.2)
            # frequency only matters while its band is audible: hide it where the amplitude is below the threshold
            fvis = [f if a > threshold else float("nan") for f, a in zip(freq, amp)]
            axes[1][col].step(t, fvis, where="post", color=colors[band], label=band + " band", linewidth=1.2)
        axes[0][col].set_title(("Left" if side == 0 else "Right") + " Joy-Con")
    for col in (0, 1):
        for i, (ts, label) in enumerate(steps):
            x = (ts - t0) / 1000.0
            for r in (0, 1):
                axes[r][col].axvline(x, color="#888888", linestyle="--", linewidth=0.8)
            axes[0][col].text(x, 0.98 - 0.07 * (i % 6), " " + label, fontsize=7, color="#444444", va="top")
    for col in (0, 1):
        axes[0][col].set_ylim(-0.02, 1.02)
        axes[0][col].set_ylabel("amplitude")
        axes[1][col].set_ylabel("frequency (Hz)")
        axes[1][col].set_xlabel("time (s)")
        axes[1][col].set_xlim(left=0)
        for r in (0, 1):
            axes[r][col].grid(True, alpha=0.3)
        axes[1][col].margins(y=0.15)
    handles, labels = axes[0][0].get_legend_handles_labels()
    if not handles:
        handles, labels = axes[0][1].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper right", ncol=2, fontsize=9)
    fig.suptitle(name)
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    fig.savefig(png, dpi=110)
    plt.close(fig)


def fmt(b, key, spec):
    return format(b[key], spec) if b else "-"


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("captures", nargs="+")
    ap.add_argument("-o", "--out", default="build/vib_capture")
    ap.add_argument("--threshold", type=float, default=0.01)
    ap.add_argument("--pad-ms", type=float, default=500)
    ap.add_argument("--no-plots", action="store_true")
    a = ap.parse_args(argv)
    os.makedirs(a.out, exist_ok=True)

    table = []
    for path in a.captures:
        name = os.path.splitext(os.path.basename(path))[0]
        rows = read_capture(path)
        if not rows:
            print(f"{path}: no values", file=sys.stderr)
            continue
        if not a.no_plots:
            plot(name, rows, read_steps(path), os.path.join(a.out, name + ".png"), a.threshold, a.pad_ms)
        table += summarise(name, rows, a.threshold)

    head = ["capture", "side", "rows", "active_ms", "low_peak", "low_mean", "low_freq_hz", "high_peak", "high_mean",
            "high_freq_hz"]
    lines = []
    for s in table:
        lo, hi = s["low"], s["high"]
        lines.append([
            s["capture"], s["side"], str(s["rows"]), f"{s['active_ms']:.0f}",
            fmt(lo, "peak", ".3f"), fmt(lo, "mean", ".3f"),
            f"{lo['freq_min']:.0f}-{lo['freq_max']:.0f}" if lo else "-",
            fmt(hi, "peak", ".3f"), fmt(hi, "mean", ".3f"),
            f"{hi['freq_min']:.0f}-{hi['freq_max']:.0f}" if hi else "-",
        ])
    with open(os.path.join(a.out, "summary.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(head)
        w.writerows(lines)
    md = ["| " + " | ".join(head) + " |", "|" + "---|" * len(head)] + ["| " + " | ".join(l) + " |" for l in lines]
    with open(os.path.join(a.out, "summary.md"), "w") as f:
        f.write(f"Amplitude threshold {a.threshold}; means are time-weighted over each band's active span.\n\n")
        f.write("\n".join(md) + "\n")
    print("\n".join(md))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
