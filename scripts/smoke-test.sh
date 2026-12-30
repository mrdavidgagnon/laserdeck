#!/bin/bash
# Starts a packaged build, opens a few pages, plays a clip and quits: bash scripts/smoke-test.sh dist/<name>
# It never arms a laser. Works on a copy, so the package stays clean.
set -uo pipefail
T="$(mktemp -d)"; cp -R "$1/." "$T/"; [ -z "${EXTRA_DLLS:-}" ] || cp $EXTRA_DLLS "$T/"
printf '%s\n' '2 key 49' '3 big 0' '4 big 2' '5 big -1' '7 stat' '8 quit' > "$T/steps.txt"
for f in "$T/LaserDeck.app/Contents/MacOS/LaserDeck" "$T/bin/LaserDeck" "$T/LaserDeck.exe"; do [ -f "$f" ] && EXE="$f"; done
S="$T/steps.txt"; ! command -v cygpath > /dev/null || S="$(cygpath -m "$S")"
cd "$(dirname "$EXE")"; "$EXE" --script "$S" > "$T/out.txt" 2>&1 & PID=$!
for i in $(seq 90); do kill -0 $PID 2>/dev/null || break; sleep 1; done
CODE=0; if kill -0 $PID 2>/dev/null; then kill -9 $PID; CODE=hung; else wait $PID || CODE=$?; fi
grep '^STAT' "$T/out.txt" || true
if [ "$CODE" = 0 ] && grep -q '^STAT' "$T/out.txt"; then echo "It starts, runs and quits"; exit 0; fi
if grep -q 'NSGL: Failed to find a suitable pixel format' "$T/out.txt"; then      # GitHub's Apple Silicon machines
  echo "::warning title=Launch test skipped::This machine has no OpenGL, so the app loaded but could not open its window"; exit 0
fi
L="exit $CODE: $(grep -v 'Adding another parameter' "$T/out.txt" | tail -15 | cut -c1-300)"; echo "$L"
[ -z "${GITHUB_ACTIONS:-}" ] || echo "::error title=Launch test::${L//$'\n'/%0A}"
if command -v cygpath > /dev/null && command -v gdb > /dev/null; then      # Windows: find out where it stopped
  timeout 100 gdb -batch -ex 'set breakpoint pending on' -ex 'set pagination off' -ex 'break ExitProcess' -ex run -ex 'info threads' -ex 'bt 25' --args "$EXE" --script "$S" > "$T/gdb.txt" 2>&1
  G="$(grep -vE 'Adding another parameter|^\[New Thread|^\[Thread|^warning' "$T/gdb.txt" | tail -45 | cut -c1-200)"; echo "$G"
  [ -z "${GITHUB_ACTIONS:-}" ] || echo "::error title=Debugger::${G//$'\n'/%0A}"
  printf '%s\n' '0 noui 1' '7 stat' '8 quit' > "$T/steps.txt"; CODE=0; timeout 60 "$EXE" --script "$S" > "$T/out2.txt" 2>&1 || CODE=$?
  echo "::error title=Without drawing::exit $CODE $(grep '^STAT' "$T/out2.txt" | cut -c1-200)"
fi
exit 1
