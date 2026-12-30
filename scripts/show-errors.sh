#!/bin/bash
# Prints the useful lines of build.log. On GitHub they also appear on the run's summary page.
cd "$(dirname "$0")/.."; [ -f build.log ] || exit 0
L="$(grep -vE '^ *("?[^ ]*/)?(cc|c\+\+|gcc|g\+\+|clang|clang\+\+|New|Old:?) |ld: warning' build.log | grep -E "error|[Uu]ndefined|duplicate symbol|cannot find|not found|too long|No such|Killed|\*\*\*" | cut -c1-400 | head -25)"
[ -n "$L" ] || L="$(tail -15 build.log | cut -c1-400)"
echo "$L"
[ -z "${GITHUB_ACTIONS:-}" ] || { L="${L//'%'/%25}"; L="${L//$'\r'/}"; echo "::error title=Build log::${L//$'\n'/%0A}"; }
