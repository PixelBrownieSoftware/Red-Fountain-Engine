#!/bin/sh
# Native Stage-1 pure-REAL AST evaluator / Regeneration Latch verification:
#   driver REAL source -> rsfrg x86-64 asm -> REAL-native assembler/ELF -> run
# Covers REPL eval, function hot-swap into a live dispatch cell called from
# precompiled native code, evaluator -> native calls, persistent preservation,
# syntax/runtime rollback, changed-file reload, and repeated-reload GC stress.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"
ulimit -s 65536 2>/dev/null || true

if [ ! -x "$game" ]; then
    echo "rsfrg latch test: game binary not executable: $game" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-rsfrg-latch.XXXXXX")
trap 'rm -rf "$dir"' EXIT

RSFRG_SRC="$root/tests/rsfrg_latch_test.real" RSFRG_ASM="$dir/latch.s" \
    "$game" --headless --ticks 1 tests/rsfrg_stage1_compile_asm.real \
    >"$dir/compile.log" 2>&1
test -s "$dir/latch.s"
RSFRG_ASM="$dir/latch.s" RSFRG_OUT="$dir/latch" \
    "$game" --headless --ticks 1 tests/rsfrg_stage1_assemble_elf.real \
    >"$dir/assemble.log" 2>&1
test -s "$dir/latch"
chmod +x "$dir/latch"

"$dir/latch" "$dir/reload.real" >"$dir/latch.out"
grep -q '^"LATCH-OK"$' "$dir/latch.out"
test "$(wc -l < "$dir/latch.out")" -eq 1

echo "rsfrg latch native test passed"
