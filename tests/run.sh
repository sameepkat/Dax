#!/usr/bin/env bash
set -euo pipefail

dax_bin="${1:-./dax}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

export HOME="$tmp"
export XDG_CONFIG_HOME="$tmp/config"
export XDG_DATA_HOME="$tmp/data"

./build/pattern-match-test
POSIXLY_CORRECT=1 ./build/pattern-match-test --posix
python3 -u tests/shell/pattern_matching.py "$dax_bin"
LC_ALL=C "$dax_bin" tests/shell/smoke.dax
python3 -u tests/interactive/redraw.py "$dax_bin"
python3 -u tests/interactive/history_suggestion.py "$dax_bin"
python3 -u tests/interactive/completions.py "$dax_bin"
python3 -u tests/interactive/fuzzy_history.py "$dax_bin"
python3 -u tests/interactive/multiline_edit.py "$dax_bin"
python3 -u tests/interactive/tui_packages.py "$dax_bin"
