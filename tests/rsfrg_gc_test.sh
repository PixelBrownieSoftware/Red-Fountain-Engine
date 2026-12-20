#!/bin/sh
# Native rsfrg mark-sweep GC verification:
#   REAL source -> rsfrg x86-64 asm -> REAL-native assembler/ELF -> execute
# Covers GC stats, root scanning (globals, closures/boxes, strings/symbols,
# handler payload), free-list reuse across repeated allocate/collect cycles,
# and preservation of live object identity/layout.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"

if [ ! -x "$game" ]; then
    echo "rsfrg gc test: game binary not executable: $game" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-rsfrg-gc.XXXXXX")
trap 'rm -rf "$dir"' EXIT

compile_program() {
    src=$1
    name=$2
    RSFRG_SRC="$src" RSFRG_ASM="$dir/$name.s" \
        "$game" --headless --ticks 1 tests/rsfrg_stage1_compile_asm.real \
        >"$dir/$name.compile.log" 2>&1
    test -s "$dir/$name.s"
    RSFRG_ASM="$dir/$name.s" RSFRG_OUT="$dir/$name" \
        "$game" --headless --ticks 1 tests/rsfrg_stage1_assemble_elf.real \
        >"$dir/$name.assemble.log" 2>&1
    test -s "$dir/$name"
    chmod +x "$dir/$name"
}

cat >"$dir/gc.real" <<'EOF'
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

(define (make-range n acc)
  (if (= n 0)
      acc
      (make-range (- n 1) (cons n acc))))

(define (float-churn n)
  (if (= n 0)
      #t
      (begin
        (+ n 0.25)
        (float-churn (- n 1)))))

(define (sum-list xs acc)
  (if (null? xs)
      acc
      (sum-list (cdr xs) (+ acc (car xs)))))

(define keep-list (list 1 2 "three" (list 4 5)))
(define keep-string (string-append "hello-" "world"))
(define keep-symbol (string->symbol "gc-symbol"))
(define keep-float (string->number "3.5"))
(define keep-global (list 'global 'root))
(define-persistent keep-persistent nil)
(dispatch-set! (dispatch-find "keep-persistent") (list 7 8))
(define keep-id (list 'identity))
(define keep-box 0)
(define (bump-box)
  (set! keep-box (+ keep-box 1))
  keep-box)
(define (make-counter start)
  (let ((n start))
    (lambda ()
      (set! n (+ n 1))
      n)))
(define counter (make-counter 40))
(define big-list (make-range 1000 '()))

(define (arg-root x)
  (churn 200)
  (gc-collect)
  (equal? x '(1 2 3)))

(define (stack-root)
  (let ((x (list 'stack 'root 'value))
        (s (string-append "stack-" "root")))
    (churn 200)
    (gc-collect)
    (and (equal? x '(stack root value))
         (equal? s "stack-root"))))

(define (capture-root)
  (let ((a (list 9 8))
        (b (string-append "cap" "-ture")))
    (lambda ()
      (gc-collect)
      (and (equal? a '(9 8))
           (equal? b "cap-ture")))))

(define (handler-root v)
  (catch-result
    'gc-tag
    (lambda ()
      (churn 200)
      (gc-collect)
      (throw 'gc-tag v))))

; Fresh runtime starts with no completed collections or reported live bytes.
(check (= (gc-count) 0) 10)
(check (= (heap-live) 0) 11)

; Globals, persistent dispatch cells, nested lists, floats and symbols survive.
(churn 200)
(float-churn 200)
(gc-collect)
(check (= (gc-count) 1) 12)
(check (= (gc-collect) (heap-live)) 13)
(check (= (gc-count) 2) 14)
(check (> (heap-live) 0) 15)
(check (>= (heap-used) (heap-live)) 16)
(check (equal? keep-list '(1 2 "three" (4 5))) 17)
(check (string? (nth 2 keep-list)) 18)
(check (equal? keep-string "hello-world") 19)
(check (equal? keep-symbol (string->symbol "gc-symbol")) 20)
(check (= keep-float 3.5) 26)
(check (equal? keep-global '(global root)) 21)
(check (equal? (dispatch-ref (dispatch-find "keep-persistent")) '(7 8)) 22)
(check (eq? keep-id keep-id) 23)
(check (= (bump-box) 1) 24)
(check (= (bump-box) 2) 25)

; Mutable captured box stays reachable through its closure and keeps updating.
(check (= (counter) 41) 30)
(gc-collect)
(check (= (counter) 42) 31)
(check (= (counter) 43) 32)

; Stack and argument roots survive a collection inside the active frame.
(check (arg-root (list 1 2 3)) 40)
(check (stack-root) 41)
(check ((capture-root)) 42)
(let ((v (list 'from 'handler)))
  (let ((r (handler-root v)))
    (check (eq? (car r) #f) 50)
    (check (eq? (car (cdr r)) v) 51)
    (check (equal? (cdr (cdr r)) '()) 52)))

; Deep pair chain root marking and traversal after collection.
(gc-collect)
(check (= (length big-list) 1000) 60)
(check (= (sum-list big-list 0) 500500) 61)
(check (= (car big-list) 1) 62)
(check (= (car (cdr big-list)) 2) 63)

; Repeated allocate/collect cycles must reuse the free list rather than grow
; the bump high-water without bound.
(churn 2000)
(float-churn 500)
(gc-collect)
(churn 2000)
(float-churn 500)
(gc-collect)
(define warm-used (heap-used))
(define warm-live (heap-live))
(define warm-count (gc-count))

(define (stress n max-used)
  (if (= n 0)
      max-used
      (begin
        (churn 2000)
        (float-churn 500)
        (gc-collect)
        (stress (- n 1)
                (if (> (heap-used) max-used)
                    (heap-used)
                    max-used)))))

(define max-used (stress 40 warm-used))
(check (<= max-used (+ warm-used 1024)) 70)
(check (>= (gc-count) (+ warm-count 40)) 71)
(check (<= (heap-live) (+ warm-live 1024)) 72)
(check (equal? keep-list '(1 2 "three" (4 5))) 73)
(check (= (counter) 44) 74)
(check (equal? (dispatch-ref (dispatch-find "keep-persistent")) '(7 8)) 75)
(check (= (sum-list big-list 0) 500500) 76)
(check (= keep-float 3.5) 77)

(if (= failures 0)
    (print "GC-OK")
    (exit 1))
EOF

compile_program "$dir/gc.real" gc
"$dir/gc" >"$dir/gc.out"
grep -q '^"GC-OK"$' "$dir/gc.out"
test "$(wc -l < "$dir/gc.out")" -eq 1

echo "rsfrg gc native test passed"
