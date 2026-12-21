#!/bin/sh
# Compare C-hosted and native REAL runtime launcher/world-workbench discovery.
set -eu

if [ "$#" -lt 3 ]; then
    echo "usage: runtime_launcher_parity_test.sh GAME NATIVE-RUNTIME PROJECT" >&2
    exit 2
fi

game=$1
native=$2
project=$3
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

if [ ! -x "$game" ]; then
    echo "runtime launcher test: game binary not executable: $game" >&2
    exit 1
fi
if [ ! -x "$native" ]; then
    echo "runtime launcher test: native runtime not executable: $native" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-runtime-launcher.XXXXXX")
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/config-legacy" "$dir/config-real" "$dir/config-native"

run_and_extract() {
    name=$1
    config=$2
    shift 2
    if ! REDEN_WORLDS_DIR=tests/fixtures REDEN_CONFIG_DIR="$config" \
            "$@" >"$dir/$name.out" 2>"$dir/$name.err"; then
        echo "runtime launcher test: $name failed" >&2
        sed -n '1,20p' "$dir/$name.err" >&2 || true
        sed -n '1,20p' "$dir/$name.out" >&2 || true
        exit 1
    fi
    grep -E '^"REAL-LAUNCHER-PARITY-(OK|FAIL)"$' "$dir/$name.out" >"$dir/$name.marker" || true
    test "$(cat "$dir/$name.marker")" = '"REAL-LAUNCHER-PARITY-OK"'
}

run_and_extract legacy "$dir/config-legacy" "$game" --headless --ticks 1 "$project"
run_and_extract real "$dir/config-real" "$game" --headless --ticks 1 --real-runtime "$project"
run_and_extract native "$dir/config-native" "$native" "$project"

cmp "$dir/legacy.marker" "$dir/real.marker"
cmp "$dir/legacy.marker" "$dir/native.marker"
echo "Runtime launcher parity tests passed"
