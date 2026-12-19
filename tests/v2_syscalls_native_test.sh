#!/bin/sh
# Native v2 syscall verification:
#   REAL source -> v2 x86-64 asm -> GNU as -> ld -> execute
# Uses file-read, file-write, file-exists?, args/arg-count and exit without C/libc.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"

if [ ! -x "$game" ]; then
    echo "v2 syscall test: game binary not executable: $game" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-v2-syscalls.XXXXXX")
trap 'rm -rf "$dir"' EXIT

printf 'alpha from fixture\nbeta line\n' >"$dir/input.txt"
printf 'stale output that must be truncated completely\n' >"$dir/output.txt"

cat >"$dir/program.real" <<'EOF'
(if (not (equal? (append '(1 2) '(3 4)) '(1 2 3 4))) (exit 9))
(if (not (equal? (reverse '(1 2 3)) '(3 2 1))) (exit 10))
(if (not (equal? (map (lambda (x) (+ x 1)) '(1 2 3)) '(2 3 4))) (exit 11))
(if (not (equal? (write-to-string -45) "-45")) (exit 12))
(if (not (= (string->number "123") 123)) (exit 13))
(if (not (equal? (nth 1 (catch-result 'x (lambda () (throw 'x 7)))) 7)) (exit 14))
(if (not (equal? (nth 1 (catch-result 'x (lambda () 5))) 5)) (exit 15))
(if (not (= (car (catch-result 'x (lambda () 5))) #t)) (exit 16))
(if (< (heap-used) 1) (exit 17))
(define g 10)
(define (bump-g) (set! g (+ g 1)) g)
(set! g 20)
(if (not (= (bump-g) 21)) (exit 7))
(define (mut-test x y)
  (set! x (+ x 1))
  (let ((z (lambda () (set! y (+ y x)) y)))
    (set! y (+ y 1))
    (z)))
(if (not (= (mut-test 1 2) 5)) (exit 6))
(define (id x) x)
(define (tail-id x) (id x))
(define (tail-loop n)
  (if (= n 0) 0 (tail-loop (tail-id (- n 1)))))
(if (not (= (tail-loop 10) 0)) (exit 8))
(define cli (args))
(define in-path (nth 1 cli))
(define out-path (nth 2 cli))
(if (= (arg-count) 3)
    (if (file-exists? in-path)
        (let ((text (file-read in-path)))
          (if (null? text)
              (exit 3)
              (if (file-write out-path text)
                  (exit 0)
                  (exit 4))))
        (exit 2))
    (exit 5))
EOF

cat >"$dir/driver.real" <<EOF
(load-file "compiler/v2/reader.real")
(load-file "compiler/v2/expand.real")
(load-file "compiler/v2/core.real")
(load-file "compiler/v2/resolve.real")
(load-file "compiler/v2/ir.real")
(load-file "compiler/v2/optimize.real")
(load-file "compiler/v2/closure.real")
(load-file "compiler/v2/x86_64.real")
(let* ((source (file-read "$dir/program.real"))
       (expanded (v2-expand-result source)))
  (if (not (nth 0 expanded)) (error "expand failed"))
  (let ((core (v2-lower-syntax-list-result (nth 1 expanded) "program.real")))
    (if (not (nth 0 core)) (error "core failed"))
    (let ((resolved (v2-resolve-program-result (nth 1 core) "program.real")))
      (if (not (nth 0 resolved)) (error "resolve failed"))
      (let ((anf (v2-anf-lower-result (nth 1 resolved) "program.real")))
        (if (not (nth 0 anf)) (error "anf failed"))
        (let* ((optimized (v2-optimize (nth 1 anf)))
               (closure (v2-closure-convert-result optimized "program.real")))
          (if (not (nth 0 closure)) (error "closure failed"))
          (let ((asm (v2-x86-compile-program-result (nth 1 closure) "program.real")))
            (if (not (nth 0 asm)) (error "x86 compile failed"))
            (if (not (file-write "$dir/program.s" (nth 1 asm)))
                (error "could not write assembly"))))))))
(define (update) nil)
EOF

"$game" --headless --ticks 1 "$dir/driver.real" >"$dir/game.out" 2>"$dir/game.err"
test -s "$dir/program.s"

as --64 -o "$dir/program.o" "$dir/program.s"
ld -e _start -o "$dir/program" "$dir/program.o"

"$dir/program" "$dir/input.txt" "$dir/output.txt"
cmp "$dir/input.txt" "$dir/output.txt"

if "$dir/program" "$dir/missing.txt" "$dir/missing-out.txt"; then
    echo "v2 syscall test: missing input unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    if [ "$status" -ne 2 ]; then
        echo "v2 syscall test: missing input exit status $status (expected 2)" >&2
        exit 1
    fi
fi

if "$dir/program" "$dir/input.txt" "$dir/no-such-dir/out.txt"; then
    echo "v2 syscall test: bad output path unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    if [ "$status" -ne 4 ]; then
        echo "v2 syscall test: bad output exit status $status (expected 4)" >&2
        exit 1
    fi
fi

if "$dir/program" "$dir/only-one-arg"; then
    echo "v2 syscall test: wrong argc unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    if [ "$status" -ne 5 ]; then
        echo "v2 syscall test: wrong argc exit status $status (expected 5)" >&2
        exit 1
    fi
fi

echo "v2 syscall native test passed"
