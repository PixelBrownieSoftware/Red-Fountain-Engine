#!/bin/sh
# Compare headless output of the same project running interpreted versus as a
# compiled RVM project through the engine bridge.
set -eu
if [ "$#" -lt 1 ]; then
    echo "usage: compiled_project_parity_test.sh GAME" >&2
    exit 2
fi
game=$1
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"
dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-compiled-parity.XXXXXX")
trap 'rm -rf "$dir"' EXIT
cache="$dir/cache"
mkdir -p "$cache"
cat tests/fixtures/compiler-world/lib.real tests/fixtures/compiler-world/main.real >"$dir/single.real"
filter_output() {
    grep -Ev '^\[|^"\[GAME\] ' "$1" || true
}
timeout 60 "$game" --headless --ticks 2 "$dir/single.real" \
    >"$dir/interpreted.raw" 2>&1
timeout 90 "$game" --headless --ticks 2 --project tests/fixtures/compiler-world \
    >"$dir/compiled.raw" 2>&1
grep -q 'Running compiled project: tests/fixtures/compiler-world/manifest.real' \
    "$dir/compiled.raw"
filter_output "$dir/interpreted.raw" >"$dir/interpreted.out"
filter_output "$dir/compiled.raw" >"$dir/compiled.out"
if ! cmp -s "$dir/interpreted.out" "$dir/compiled.out"; then
    echo "compiled project parity mismatch:" >&2
    diff -u "$dir/interpreted.out" "$dir/compiled.out" >&2 || true
    exit 1
fi
echo "Compiled project parity passed"
