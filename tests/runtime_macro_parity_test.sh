#!/bin/sh
# Compare C-hosted and native REAL runtime procedural macro/language parity.
set -eu
if [ "$#" -lt 3 ]; then
    echo "usage: runtime_macro_parity_test.sh GAME NATIVE-RUNTIME PROJECT" >&2
    exit 2
fi
game=$1
native=$2
project=$3
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"
for exe in "$game" "$native"; do
    if [ ! -x "$exe" ]; then
        echo "runtime macro test: binary not executable: $exe" >&2
        exit 1
    fi
done
dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-runtime-macro.XXXXXX")
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/config"
run_and_extract() {
    name=$1
    shift
    if ! REDEN_CONFIG_DIR="$dir/config" "$@" >"$dir/$name.out" 2>"$dir/$name.err"; then
        echo "runtime macro test: $name failed" >&2
        sed -n '1,20p' "$dir/$name.err" >&2 || true
        sed -n '1,20p' "$dir/$name.out" >&2 || true
        exit 1
    fi
    grep -E '^"REAL-MACRO-PARITY-(OK|FAIL)"$' "$dir/$name.out" >"$dir/$name.marker" || true
    test "$(cat "$dir/$name.marker")" = '"REAL-MACRO-PARITY-OK"'
}
run_and_extract legacy "$game" --headless --ticks 1 "$project"
run_and_extract native "$native" "$project"
cmp "$dir/legacy.marker" "$dir/native.marker"
echo "Runtime macro parity tests passed"
