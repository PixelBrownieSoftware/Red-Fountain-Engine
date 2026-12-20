#!/bin/sh
# Red Stone Forge parity harness: compare C-hosted REAL interpreter output against
# native Red Stone Forge ELF output for the same REAL source fixtures.
set -eu

if [ "$#" -lt 2 ]; then
    echo "usage: redstone_parity_test.sh /path/to/game /path/to/redstone" >&2
    exit 2
fi

game=$1
redstone=$2
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-redstone-parity.XXXXXX")
trap 'rm -rf "$dir"' EXIT

run_c_reference() {
    file=$1
    out=$2
    if timeout 30 "$game" --headless --ticks 1 "$file" >"$dir/c.raw" 2>&1; then
        grep -Ev '^\[|^$' "$dir/c.raw" >"$out" || true
        return 0
    fi
    return 1
}

run_native() {
    file=$1
    elf=$2
    out=$3
    if ! timeout 60 "$redstone" --elf "$file" "$elf" >"$dir/compile.log" 2>&1; then
        return 1
    fi
    chmod +x "$elf" 2>/dev/null || return 1
    if timeout 30 "$elf" >"$out" 2>"$dir/native.err"; then
        return 0
    fi
    return 1
}

passed=0
failed=0
open_gaps=0
closed_gaps=0

for file in "$root/tests/fixtures/redstone-parity/cases/"*.real; do
    [ -e "$file" ] || continue
    label=$(basename "$file")
    c_out="$dir/c-$label.out"
    n_out="$dir/n-$label.out"
    elf="$dir/$label.elf"
    if ! run_c_reference "$file" "$c_out"; then
        echo "FAIL case $label (C reference failed)"
        sed -n '1,8p' "$dir/c.raw" || true
        failed=$((failed + 1))
        continue
    fi
    if ! run_native "$file" "$elf" "$n_out"; then
        echo "FAIL case $label (native compile/run failed)"
        sed -n '1,8p' "$dir/compile.log" || true
        sed -n '1,8p' "$dir/native.err" 2>/dev/null || true
        failed=$((failed + 1))
        continue
    fi
    if cmp -s "$c_out" "$n_out"; then
        echo "PASS case $label"
        passed=$((passed + 1))
    else
        echo "FAIL case $label (output mismatch)"
        diff -u "$c_out" "$n_out" || true
        failed=$((failed + 1))
    fi
done

for file in "$root/tests/fixtures/redstone-parity/gaps/"*.real; do
    [ -e "$file" ] || continue
    label=$(basename "$file")
    c_out="$dir/gap-c-$label.out"
    n_out="$dir/gap-n-$label.out"
    elf="$dir/gap-$label.elf"
    if ! run_c_reference "$file" "$c_out"; then
        echo "FAIL gap fixture $label (C reference failed)"
        sed -n '1,8p' "$dir/c.raw" || true
        failed=$((failed + 1))
        continue
    fi
    if run_native "$file" "$elf" "$n_out" && cmp -s "$c_out" "$n_out"; then
        echo "GAP-CLOSED $label (move fixture to cases/)"
        closed_gaps=$((closed_gaps + 1))
    else
        echo "GAP $label"
        open_gaps=$((open_gaps + 1))
    fi
done

echo "Red Stone Forge parity: $passed cases passed, $failed failed; $open_gaps known gaps open, $closed_gaps closed"

if [ "$failed" -ne 0 ] || [ "$closed_gaps" -ne 0 ]; then
    exit 1
fi
