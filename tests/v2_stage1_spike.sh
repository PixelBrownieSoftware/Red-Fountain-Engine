#!/bin/sh
# Stage-1 native self-hosting spike verification.
#   2a: compile/assemble/run tests/v2_stage1_inline_optimizer.real with the
#       REAL-native assembler + ELF writer.
#   2b: concatenate reader/core/resolve/ir/optimize + stage1 driver, compile
#       and assemble natively, then run on compiler/v2/abi.real and
#       compiler/v2/optimize.real.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-v2-stage1.XXXXXX")
trap 'rm -rf "$dir"' EXIT

compile_asm() {
    src=$1
    asm=$2
    V2_SRC="$src" V2_ASM="$asm" \
        "$game" --headless --ticks 1 tests/v2_stage1_compile_asm.real \
        >/dev/null
}

assemble_elf() {
    asm=$1
    elf=$2
    V2_ASM="$asm" V2_OUT="$elf" \
        "$game" --headless --ticks 1 tests/v2_stage1_assemble_elf.real \
        >/dev/null
}

# --- 2a: inline optimizer/evaluator ---
compile_asm tests/v2_stage1_inline_optimizer.real "$dir/stage1a.s"
assemble_elf "$dir/stage1a.s" "$dir/stage1a.elf"
chmod +x "$dir/stage1a.elf"
out_a=$("$dir/stage1a.elf")
printf '2a output:\n%s\n' "$out_a"
test "$out_a" = "42
OPT-OK"
echo "2a PASS: size=$(wc -c < "$dir/stage1a.elf") bytes"

if [ "${STAGE1_FAST:-0}" = "1" ]; then
    echo "stage1 fast inline PASS"
    exit 0
fi

# --- 2b: minimal CLI driver over actual reader/core/resolve/ir/optimize ---
cat compiler/v2/reader.real \
    compiler/v2/core.real \
    compiler/v2/resolve.real \
    compiler/v2/ir.real \
    compiler/v2/optimize.real \
    tests/v2_stage1_driver.real >"$dir/stage1b_src.real"
compile_asm "$dir/stage1b_src.real" "$dir/stage1b.s"
assemble_elf "$dir/stage1b.s" "$dir/stage1b.elf"
chmod +x "$dir/stage1b.elf"
echo "2b PASS build: asm=$(wc -c < "$dir/stage1b.s") bytes elf=$(wc -c < "$dir/stage1b.elf") bytes"

out_abi=$("$dir/stage1b.elf" compiler/v2/abi.real)
printf '2b abi.real output:\n%s\n' "$out_abi"
case "$out_abi" in
    OK*61*) ;;
    *) echo "2b abi.real summary mismatch" >&2; exit 1 ;;
esac

out_opt=$("$dir/stage1b.elf" compiler/v2/optimize.real)
printf '2b optimize.real output:\n%s\n' "$out_opt"
case "$out_opt" in
    OK*11*) ;;
    *) echo "2b optimize.real summary mismatch" >&2; exit 1 ;;
esac

if "$dir/stage1b.elf" "$dir/no-such-file.real" >/dev/null; then
    echo "2b missing-file unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    test "$status" -eq 2
fi

if "$dir/stage1b.elf" >/dev/null; then
    echo "2b no-args unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    test "$status" -eq 5
fi

echo "stage1 spike PASS"
