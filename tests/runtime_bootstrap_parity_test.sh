#!/bin/sh
# Compare legacy C-driven bootstrap, --real-runtime bootstrap, and the native
# REAL runtime seed on the same REAL headless fixture.
set -eu

if [ "$#" -lt 3 ]; then
    echo "usage: runtime_bootstrap_parity_test.sh GAME NATIVE-RUNTIME PROJECT" >&2
    exit 2
fi

game=$1
native=$2
project=$3
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

if [ ! -x "$game" ]; then
    echo "runtime bootstrap test: game binary not executable: $game" >&2
    exit 1
fi
if [ ! -x "$native" ]; then
    echo "runtime bootstrap test: native runtime not executable: $native" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-runtime-bootstrap.XXXXXX")
trap 'rm -rf "$dir"' EXIT

run_and_extract() {
    name=$1
    shift
    if ! "$@" >"$dir/$name.out" 2>"$dir/$name.err"; then
        echo "runtime bootstrap test: $name failed" >&2
        sed -n '1,20p' "$dir/$name.err" >&2 || true
        sed -n '1,20p' "$dir/$name.out" >&2 || true
        exit 1
    fi
    grep -E '^"RUNTIME-BOOTSTRAP-PARITY-(OK|FAIL)"$' "$dir/$name.out" >"$dir/$name.marker" || true
    test "$(cat "$dir/$name.marker")" = '"RUNTIME-BOOTSTRAP-PARITY-OK"'
}

run_and_extract legacy "$game" --headless --ticks 1 "$project"
run_and_extract real "$game" --headless --ticks 1 --real-runtime "$project"
run_and_extract native "$native" "$project"

cmp "$dir/legacy.marker" "$dir/real.marker"
cmp "$dir/legacy.marker" "$dir/native.marker"
echo "Runtime bootstrap parity tests passed"
