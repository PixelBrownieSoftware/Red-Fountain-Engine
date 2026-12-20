#!/bin/sh
# Stage-1 native self-hosting spike verification.
#   2a: compile/assemble/run tests/rsfrg_stage1_inline_optimizer.real with the
#       REAL-native assembler + ELF writer.
#   2b: load reader/macro/expand/core/resolve/ir/optimize/closure/x86_64/
#       x86_asm/elf64 + stage1 driver via top-level load-file, compile and
#       assemble natively, then run on compiler modules, a tiny fixture,
#       full native --elf builds, 64-bit immediate assembly fixtures, and
#       the Stage-1 == Stage-2 == Stage-3 fixed-point bootstrap check.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"
# Host interpreter recursion depth for assembling the larger compiler image.
ulimit -s 65536 2>/dev/null || true

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-rsfrg-stage1.XXXXXX")
trap 'rm -rf "$dir"' EXIT

compile_asm() {
    src=$1
    asm=$2
    RSFRG_SRC="$src" RSFRG_ASM="$asm" \
        "$game" --headless --ticks 1 tests/rsfrg_stage1_compile_asm.real \
        >/dev/null
}

assemble_elf() {
    asm=$1
    elf=$2
    RSFRG_ASM="$asm" RSFRG_OUT="$elf" \
        "$game" --headless --ticks 1 tests/rsfrg_stage1_assemble_elf.real \
        >/dev/null
}

# --- 2a: inline optimizer/evaluator ---
compile_asm tests/rsfrg_stage1_inline_optimizer.real "$dir/stage1a.s"
assemble_elf "$dir/stage1a.s" "$dir/stage1a.elf"
chmod +x "$dir/stage1a.elf"
out_a=$("$dir/stage1a.elf")
printf '2a output:\n%s\n' "$out_a"
test "$out_a" = "42
\"OPT-OK\""
echo "2a PASS: size=$(wc -c < "$dir/stage1a.elf") bytes"

if [ "${STAGE1_FAST:-0}" = "1" ]; then
    echo "stage1 fast inline PASS"
    exit 0
fi

# --- 2b: native CLI driver over reader/expand/core/resolve/ir/optimize ---
compile_asm tests/rsfrg_stage1_program.real "$dir/stage1b.s"
assemble_elf "$dir/stage1b.s" "$dir/stage1b.elf"
chmod +x "$dir/stage1b.elf"
echo "2b PASS build: asm=$(wc -c < "$dir/stage1b.s") bytes elf=$(wc -c < "$dir/stage1b.elf") bytes"

check_summary() {
    file=$1
    forms=$2
    out=$("$dir/stage1b.elf" "$file")
    printf '2b %s output:\n%s\n' "$file" "$out"
    first=$(printf '%s\n' "$out" | sed -n '1p')
    second=$(printf '%s\n' "$out" | sed -n '2p')
    test "$first" = "OK"
    test "$second" = "$forms"
}

check_summary compiler/redstoneforge/abi.real 75
check_summary compiler/redstoneforge/optimize.real 17
check_summary compiler/redstoneforge/closure.real 174
check_summary compiler/redstoneforge/x86_64.real 305
check_summary compiler/redstoneforge/elf64.real 162
check_summary compiler/redstoneforge/x86_asm.real 124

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

# --- 2c: tiny fixture byte-identical ELF (host pipeline vs full native) ---
printf '(print 42)\n' >"$dir/tiny.real"
compile_asm "$dir/tiny.real" "$dir/tiny_host.s"
assemble_elf "$dir/tiny_host.s" "$dir/tiny_host.elf"
tiny_out=$("$dir/stage1b.elf" --elf "$dir/tiny.real" "$dir/tiny_native.elf")
printf '2c tiny native --elf output:\n%s\n' "$tiny_out"
case "$tiny_out" in
    ELF*) ;;
    *) echo "2c tiny native --elf failed" >&2; exit 1 ;;
esac
cmp "$dir/tiny_host.elf" "$dir/tiny_native.elf"
chmod +x "$dir/tiny_native.elf"
test "$("$dir/tiny_native.elf")" = "42"
echo "2c PASS: tiny ELF byte-identical"

# --- 2d: full native compile + assemble + ELF run (stage1a workload) ---
native_a_out=$("$dir/stage1b.elf" --elf tests/rsfrg_stage1_inline_optimizer.real "$dir/stage1a_native.elf")
printf '2d stage1a native --elf output:\n%s\n' "$native_a_out"
case "$native_a_out" in
    ELF*) ;;
    *) echo "2d stage1a native --elf failed" >&2; exit 1 ;;
esac
native_a_heap=$(printf '%s\n' "$native_a_out" | sed -n '3p')
test "$native_a_heap" -gt 0
cmp "$dir/stage1a.elf" "$dir/stage1a_native.elf"
chmod +x "$dir/stage1a_native.elf"
test "$("$dir/stage1a_native.elf")" = "42
\"OPT-OK\""
echo "2d PASS: stage1a native ELF byte-identical heap=$native_a_heap"

# --- 2e: full native compile of x86_asm.real through assemble + ELF ---
asm_out=$("$dir/stage1b.elf" --elf compiler/redstoneforge/x86_asm.real "$dir/x86_asm_native.elf")
printf '2e x86_asm.real native --elf output:\n%s\n' "$asm_out"
case "$asm_out" in
    ELF*) ;;
    *) echo "2e x86_asm.real native --elf failed" >&2; exit 1 ;;
esac

# --- 2f: native 64-bit immediate parsing at/past 2^60-1 and negatives ---
cat >"$dir/wide_i64.s" <<'EOF'
.intel_syntax noprefix
.text
.globl _start
_start:
 mov rax, 1152921504606846976
 mov rcx, 1152921504606846975
 mov rdx, 9223372036854775807
 mov rbx, -9223372036854775808
 mov rsi, 18446744073709551615
 mov rdi, -1
 ret
.data
.quad 1152921504606846976
.quad 1152921504606846975
.quad -9223372036854775808
.quad 18446744073709551615
EOF
assemble_elf "$dir/wide_i64.s" "$dir/wide_i64_host.elf"
"$dir/stage1b.elf" --assemble "$dir/wide_i64.s" "$dir/wide_i64_native.elf" >/dev/null
cmp "$dir/wide_i64_host.elf" "$dir/wide_i64_native.elf"
cat >"$dir/wide_bad.s" <<'EOF'
.text
_start:
 mov rax, 18446744073709551616
EOF
if "$dir/stage1b.elf" --assemble "$dir/wide_bad.s" "$dir/wide_bad.elf" >"$dir/wide_bad.out" 2>&1; then
    echo "2f wide overflow unexpectedly assembled" >&2
    exit 1
else
    status=$?
    test "$status" -eq 10
fi
grep -q "integer literal out of range" "$dir/wide_bad.out"
echo "2f PASS: native wide immediates byte-identical and overflow rejected"

# --- 2g: Stage-1 -> Stage-2 -> Stage-3 fixed-point bootstrap check ---
stage2_out=$("$dir/stage1b.elf" --elf tests/rsfrg_stage1_program.real "$dir/stage2.elf")
printf '2g Stage-1 -> Stage-2 output:\n%s\n' "$stage2_out"
case "$stage2_out" in
    ELF*) ;;
    *) echo "2g Stage-1 -> Stage-2 failed" >&2; exit 1 ;;
esac
stage2_heap=$(printf '%s\n' "$stage2_out" | sed -n '3p')
test "$stage2_heap" -gt 33554432
chmod +x "$dir/stage2.elf"
stage3_out=$("$dir/stage2.elf" --elf tests/rsfrg_stage1_program.real "$dir/stage3.elf")
printf '2g Stage-2 -> Stage-3 output:\n%s\n' "$stage3_out"
case "$stage3_out" in
    ELF*) ;;
    *) echo "2g Stage-2 -> Stage-3 failed" >&2; exit 1 ;;
esac
chmod +x "$dir/stage3.elf"
cmp "$dir/stage1b.elf" "$dir/stage2.elf"
cmp "$dir/stage2.elf" "$dir/stage3.elf"
echo "2g PASS: Stage-1 == Stage-2 == Stage-3 size=$(wc -c < "$dir/stage2.elf") bytes"

echo "stage1 spike PASS"
