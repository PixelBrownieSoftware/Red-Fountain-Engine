#!/bin/sh
# Verify the native Red Stone Forge (REAL compiler rsfrg) command-line interface.
set -eu

redstone=$1
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-redstone.XXXXXX")
trap 'rm -rf "$dir"' EXIT

"$redstone" --help >"$dir/help.out"
grep -q 'Red Stone Forge' "$dir/help.out"
grep -q -- '--elf' "$dir/help.out"
grep -q -- '--assemble' "$dir/help.out"
grep -q -- '--project' "$dir/help.out"

"$redstone" --version >"$dir/version.out"
grep -q 'Red Stone Forge' "$dir/version.out"

if "$redstone" >"$dir/noargs.out" 2>&1; then
    echo "redstone accepted no arguments" >&2
    exit 1
else
    status=$?
fi
test "$status" -eq 5
grep -q 'USAGE' "$dir/noargs.out"

cat >"$dir/args.real" <<'EOF'
(print (arg-count))
(print (nth 1 (args)))
(print (nth 2 (args)))
EOF

"$redstone" "$dir/args.real" >"$dir/summary.out"
grep -q '^OK$' "$dir/summary.out"

"$redstone" --asm "$dir/args.real" "$dir/args.s" >"$dir/asm.out"
grep -q '^ASM$' "$dir/asm.out"
test -s "$dir/args.s"

"$redstone" --assemble "$dir/args.s" "$dir/args-assembled" >"$dir/assemble.out"
grep -q '^ELF$' "$dir/assemble.out"
test -s "$dir/args-assembled"
chmod +x "$dir/args-assembled"

"$redstone" --elf "$dir/args.real" "$dir/args-direct" >"$dir/elf.out"
grep -q '^ELF$' "$dir/elf.out"
test -s "$dir/args-direct"
chmod +x "$dir/args-direct"
cmp "$dir/args-assembled" "$dir/args-direct"

printf '3\n"alpha"\n"beta"\n' >"$dir/expected"
"$dir/args-assembled" alpha beta >"$dir/assembled-run.out"
cmp "$dir/expected" "$dir/assembled-run.out"
"$dir/args-direct" alpha beta >"$dir/direct-run.out"
cmp "$dir/expected" "$dir/direct-run.out"

# Manifest-aware project compilation preserves project-file root resolution
# and loads manifest files in listed order.
mkdir -p "$dir/world"
cat >"$dir/world/manifest.real" <<'EOF'
(project
  (id "redstone-cli-world")
  (title "Redstone CLI World")
  (version "0.1.0")
  (entry "main.real")
  (files ("lib.real" "main.real"))
  (save (schema 1)))
EOF
cat >"$dir/world/lib.real" <<'EOF'
(define (double x) (* x 2))
EOF
cat >"$dir/world/main.real" <<'EOF'
(load-file (project-file "lib.real"))
(print (double 21))
(print (string? (file-read (project-file "data.txt"))))
EOF
printf 'world data' >"$dir/world/data.txt"

"$redstone" --project "$dir/world" >"$dir/project-summary.out"
grep -q '^OK$' "$dir/project-summary.out"

"$redstone" --asm --project "$dir/world" "$dir/project.s" >"$dir/project-asm.out"
grep -q '^ASM$' "$dir/project-asm.out"
test -s "$dir/project.s"

"$redstone" --elf --project "$dir/world" "$dir/project" >"$dir/project-elf.out"
grep -q '^ELF$' "$dir/project-elf.out"
test -s "$dir/project"
chmod +x "$dir/project"
"$dir/project" >"$dir/project-run.out"
printf '42\n#t\n' >"$dir/project.expected"
cmp "$dir/project.expected" "$dir/project-run.out"

if "$redstone" --elf --project "$dir/no-such-world" "$dir/nope" >"$dir/nope.out" 2>&1; then
    echo "missing manifest project unexpectedly compiled" >&2
    exit 1
else
    status=$?
    test "$status" -eq 2
fi

cat >"$dir/dispatch.real" <<'EOF'
(define x 10)
(define (bump) (set! x (+ x 1)) x)
(define-persistent saved 5)
(print (dispatch-count))
(print (dispatch-name (dispatch-find "x")))
(print (dispatch-flags (dispatch-find "x")))
(print (dispatch-flags (dispatch-find "saved")))
(print (dispatch-ref (dispatch-find "x")))
(print (dispatch-set! (dispatch-find "x") 42))
(print x)
(print (dispatch-find "bump"))
(print (dispatch-find "missing"))
EOF
"$redstone" --asm "$dir/dispatch.real" "$dir/dispatch.s" >"$dir/dispatch-asm.out"
grep -q '^rsfrg_dispatch_entries:$' "$dir/dispatch.s"
grep -q '^rsfrg_dispatch_name_0:$' "$dir/dispatch.s"
grep -q '^\.quad rsfrg_dispatch_name_0$' "$dir/dispatch.s"
"$redstone" --elf "$dir/dispatch.real" "$dir/dispatch" >"$dir/dispatch-elf.out"
chmod +x "$dir/dispatch"
"$dir/dispatch" >"$dir/dispatch-run.out"
cat >"$dir/dispatch.expected" <<'EOF'
3
"x"
0
1
10
42
42
1
nil
EOF
cmp "$dir/dispatch.expected" "$dir/dispatch-run.out"

echo "Red Stone Forge CLI tests passed"
