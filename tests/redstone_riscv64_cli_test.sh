#!/bin/sh
# Verify native RISC-V 64 code generation through the Red Stone Forge CLI.
# Usage: redstone_riscv64_cli_test.sh <redstone> <qemu-riscv64>
set -eu

redstone=$1
qemu=$2
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"

if [ ! -x "$qemu" ]; then
    echo "qemu-riscv64 not executable: $qemu" >&2
    exit 2
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-redstone-a64.XXXXXX")
trap 'rm -rf "$dir"' EXIT

cat >"$dir/program.real" <<'REAL'
(define (add x y) (+ x y))
(print (add 20 22))
(define (loop n acc)
  (if (= n 0) acc (loop (- n 1) (+ acc n))))
(print (loop 1000 0))
(define (make-counter start)
  (let ((n start))
    (lambda () (set! n (+ n 1)) n)))
(define c (make-counter 10))
(print (c))
(print (c))
(print (list 1 2))
(print (string-append "a" "b"))
(print (equal? (list 1 2) (list 1 2)))
(print (equal? 1.5 1.5))
(print (equal? 1.5 2.5))
(print (<= 1.5 2.5))
(print (<= 2.5 2.5))
(print (>= 2.5 1.5))
(print (>= 1.5 2.5))
REAL

"$redstone" --elf --target riscv64-linux "$dir/program.real" "$dir/program" >"$dir/compile.out"
grep -q '^ELF$' "$dir/compile.out"
test -s "$dir/program"
rv_machine=$(od -An -tx1 -j18 -N2 "$dir/program" | tr -d ' \n')
test "$rv_machine" = "f300"
rv_flags=$(od -An -tx1 -j48 -N4 "$dir/program" | tr -d ' \n')
test "$rv_flags" = "04000000"
chmod +x "$dir/program"

"$qemu" "$dir/program" >"$dir/run.out"
cat >"$dir/expected" <<'OUT'
42
500500
11
12
(1 2)
"ab"
#t
#t
#f
#t
#t
#t
#f
OUT
cmp "$dir/expected" "$dir/run.out"

# Projects also compile through the same target dispatch.
mkdir -p "$dir/world"
cat >"$dir/world/manifest.real" <<'MANIFEST'
(project
  (id "redstone-a64-world")
  (title "Redstone RV64 World")
  (version "0.1.0")
  (entry "main.real")
  (files ("main.real"))
  (save (schema 1)))
MANIFEST
cat >"$dir/world/main.real" <<'REAL'
(print (+ 7 8))
REAL
"$redstone" --elf --target riscv64-linux --project "$dir/world" "$dir/world-bin" >"$dir/project.out"
grep -q '^ELF$' "$dir/project.out"
chmod +x "$dir/world-bin"
printf '15\n' >"$dir/project.expected"
"$qemu" "$dir/world-bin" >"$dir/project.run"
cmp "$dir/project.expected" "$dir/project.run"

# Large stack frames exercise >2048-byte fp-relative slot addressing.
cat >"$dir/bigframe.real" <<'REAL'
(define (big x)
REAL
i=0
while [ "$i" -lt 400 ]; do
    printf '  (let ((a%d (+ x %d)))\n' "$i" "$i" >>"$dir/bigframe.real"
    i=$((i + 1))
done
i=399
while [ "$i" -gt 0 ]; do
    printf '    (+ a%d\n' "$i" >>"$dir/bigframe.real"
    i=$((i - 1))
done
printf '      a0' >>"$dir/bigframe.real"
i=0
while [ "$i" -lt 800 ]; do
    printf ')' >>"$dir/bigframe.real"
    i=$((i + 1))
done
printf '\n(print (big 2))\n' >>"$dir/bigframe.real"
"$redstone" --elf --target riscv64-linux "$dir/bigframe.real" "$dir/bigframe-bin" >"$dir/bigframe.compile.out"
grep -q '^ELF$' "$dir/bigframe.compile.out"
chmod +x "$dir/bigframe-bin"
"$qemu" "$dir/bigframe-bin" >"$dir/bigframe.run"
printf '80600\n' >"$dir/bigframe.expected"
cmp "$dir/bigframe.expected" "$dir/bigframe.run"

# Reclaiming mark-sweep GC: root scanning, free-list reuse and live layout.
cat >"$dir/gc.real" <<'REAL'
(define failures 0)
(define (check condition code)
  (if condition
      #t
      (begin
        (print code)
        (set! failures (+ failures 1))
        #f)))
(define (churn n)
  (if (= n 0)
      #t
      (begin
        (list n n)
        (churn (- n 1)))))
(define keep (list 1 2 "three" (list 4 5)))
(define keep-entity (entity-set (entity-create "gc") "hp" 10))
(define keep-symbol (string->symbol "a64-gc-symbol"))
(define keep-float (string->number "3.5"))
(define (make-counter start)
  (let ((n start))
    (lambda () (set! n (+ n 1)) n)))
(define counter (make-counter 40))
(define (arg-root x)
  (churn 200)
  (gc-collect)
  (equal? x '(1 2 3)))
(define (handler-root v)
  (catch-result
    'gc-tag
    (lambda ()
      (churn 200)
      (gc-collect)
      (throw 'gc-tag v))))
(check (= (gc-count) 0) 10)
(check (= (heap-live) 0) 11)
(churn 1000)
(gc-collect)
(check (= (gc-count) 1) 12)
(check (= (gc-collect) (heap-live)) 13)
(check (> (heap-live) 0) 15)
(check (>= (heap-used) (heap-live)) 16)
(check (equal? keep '(1 2 "three" (4 5))) 17)
(check (= (entity-get keep-entity "hp") 10) 18)
(check (equal? keep-symbol (string->symbol "a64-gc-symbol")) 20)
(check (= keep-float 3.5) 21)
(check (= (counter) 41) 30)
(gc-collect)
(check (= (counter) 42) 31)
(check (arg-root (list 1 2 3)) 40)
(let ((v (list 'from 'handler)))
  (let ((r (handler-root v)))
    (check (eq? (car (cdr r)) v) 50)))
(churn 2000)
(gc-collect)
(define warm-used (heap-used))
(define warm-live (heap-live))
(define (stress n max-used)
  (if (= n 0)
      max-used
      (begin
        (churn 2000)
        (gc-collect)
        (stress (- n 1)
          (if (> (heap-used) max-used) (heap-used) max-used)))))
(define max-used (stress 20 warm-used))
(check (<= max-used (+ warm-used 1024)) 70)
(check (<= (heap-live) (+ warm-live 1024)) 72)
(check (equal? keep '(1 2 "three" (4 5))) 73)
(check (= (counter) 43) 74)
(if (= failures 0) (print "RV64-GC-OK") (exit 1))
REAL
"$redstone" --elf --target riscv64-linux "$dir/gc.real" "$dir/gc-bin" >"$dir/gc.compile.out"
grep -q '^ELF$' "$dir/gc.compile.out"
chmod +x "$dir/gc-bin"
"$qemu" "$dir/gc-bin" >"$dir/gc.run"
printf '"RV64-GC-OK"\n' >"$dir/gc.expected"
cmp "$dir/gc.expected" "$dir/gc.run"

echo "Red Stone Forge RISC-V 64 CLI tests passed"
