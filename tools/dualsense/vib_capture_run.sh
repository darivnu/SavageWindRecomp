#!/usr/bin/env bash
# One scripted vibration capture: loads a COPY of a save with "Continue", plays a scenario through the control socket
# (docs/CONTROL.md) and records every HD rumble value the game sends (SAVAGEWIND_VIB_CAPTURE,
# runtime/dualsense/vib_capture.h). The game runs hidden and muted; the player's saves and savagewind.ini are never
# touched: everything goes to build/vib_capture/.
#
#   tools/dualsense/vib_capture_run.sh <save slot folder> <scenario file> [name]
#
# <save slot folder>: one slot with game_data.sav and caption.sav (0/, 1/... of a save folder). Keep it outside the
# repository: saves are the player's and never go in git.
# Scenario file, one step per line ('#' comments and blank lines skipped):
#   sleep <seconds>         wait
#   rise <metres>           teleport Link straight up from where he is (a fall: plunge attack, fall damage)
#   <control command>       sent with tools/swctl.py (press y 30, hold zl, release all, stick l 0 1 60, goto ...,
#                           teleport ..., give ..., shot build/vib_capture/<file>.png, time set 12 ...)
# Output: build/vib_capture/<name>.csv (the capture), <name>.steps.csv (the wall clock of each step, which
# tools/dualsense/vib_capture_report.py marks on the plots), build/vib_capture/run-<name>/run.log.
# Any SAVAGEWIND_* the caller sets is passed on (SAVAGEWIND_TEST_WARP=plateau, SAVAGEWIND_TEST_TIME=12, ...).
# PORT=<n> picks the control port (default 7791). WAIT=<s>: how long to wait for the world (default 240).
set -euo pipefail
cd "$(dirname "$0")/../.."
save=${1:?usage: tools/dualsense/vib_capture_run.sh <save slot folder> <scenario file> [name]}
scenario=${2:?usage: tools/dualsense/vib_capture_run.sh <save slot folder> <scenario file> [name]}
name=${3:-$(basename "$scenario" .txt)}
[ -f "$save/game_data.sav" ] || { echo "no game_data.sav in $save" >&2; exit 1; }
exe=build/savagewind
[ -x "$exe" ] || exe=build/savagewind.exe
[ -x "$exe" ] || { echo "the game is not built" >&2; exit 1; }

out=build/vib_capture
d=$out/run-$name
rm -rf "$d" && mkdir -p "$d/save/save_0/0"
cp "$save"/*.sav "$d/save/save_0/0/"
printf 'settings_version = 3\nmenu_tip_seen = 1\nprecompile_shaders = 0\nrumble = 1\ncontroller_unfocused = 1\n' \
    > "$d/savagewind.ini"
port=${PORT:-7791}
py=$(command -v python3)
ctl() { "$py" tools/swctl.py --port "$port" "$@"; }

# "Continue" (as tools/linux/test_run.sh): B closes the add-on content notice, then A on the title menu's first entry.
input=330:B:4,380:B:4,430:B:4,500:A:4,540:A:4,580:A:4,620:A:4,660:A:4,700:A:4,740:A:4
rm -f "$out/$name.csv" "$out/$name.steps.csv"
env SAVAGEWIND_SETTINGS="$PWD/$d/savagewind.ini" SAVAGEWIND_SAVE_DIR="$PWD/$d/save" SAVAGEWIND_LAUNCHER_AUTOPLAY=1 \
    SAVAGEWIND_INPUT="$input" SAVAGEWIND_HIDDEN=1 SAVAGEWIND_NO_AUDIO=1 SAVAGEWIND_CONTROL="$port" \
    SAVAGEWIND_VIB_CAPTURE="$PWD/$out/$name.csv" SAVAGEWIND_VIBRATION=1 \
    "./$exe" extracted > "$d/run.log" 2>&1 &
pid=$!
trap 'kill -TERM $pid 2>/dev/null || true' EXIT

# The world is there once "pos" answers.
for _ in $(seq "${WAIT:-240}"); do
    kill -0 $pid 2>/dev/null || { echo "the game exited early: $d/run.log" >&2; exit 1; }
    ctl pos > /dev/null 2>&1 && break
    sleep 1
done
ctl pos > /dev/null 2>&1 || { echo "no world after ${WAIT:-240} s: $d/run.log" >&2; exit 1; }
echo "[$name] world loaded"
steps=$out/$name.steps.csv
echo "unix_ms,step" > "$steps"
step() { echo "$("$py" -c 'import time; print(round(time.time() * 1000, 1))'),$1" >> "$steps"; }

while IFS= read -r line || [ -n "$line" ]; do
    line=${line%%#*}
    line=$(echo "$line" | sed 's/^ *//; s/ *$//')
    [ -n "$line" ] || continue
    case "$line" in
        sleep\ *) sleep "${line#sleep }" ;;
        shot\ *) eval "ctl $line" > /dev/null || echo "[$name] (failed: $line)" ;;
        rise\ *)
            step "$line"
            up=${line#rise }
            to=$(ctl --json pos | "$py" -c "import json,sys; d=json.load(sys.stdin)['data']; print(d['x'], d['y'] + $up, d['z'])")
            echo "[$name] teleport $to"
            ctl teleport $to > /dev/null || echo "[$name] (failed: $line)" ;;
        *) echo "[$name] $line"; step "$line"; eval "ctl $line" > /dev/null || echo "[$name] (failed: $line)" ;;
    esac
done < "$scenario"

ctl exit > /dev/null 2>&1 || kill -TERM $pid 2>/dev/null || true
for _ in $(seq 30); do kill -0 $pid 2>/dev/null || break; sleep 1; done
kill -0 $pid 2>/dev/null && kill -KILL $pid
trap - EXIT
rows=$(grep -cv '^[#t]' "$out/$name.csv" 2>/dev/null || echo 0)
echo "[$name] capture: $out/$name.csv ($rows values), log: $d/run.log"
