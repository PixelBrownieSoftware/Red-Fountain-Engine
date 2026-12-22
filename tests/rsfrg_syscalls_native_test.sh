#!/bin/sh
# Native rsfrg syscall/runtime verification:
#   REAL source -> rsfrg x86-64 asm -> REAL-native assembler/ELF -> execute
# Covers file/CLI syscalls, stage-2 runtime helpers, floats, filter/callable?,
# UTF-8 helpers, unwind invariants, string->number edge cases, and symbol/
# handler table guards without C/libc, without GNU as/ld, and without host C
# changes.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"

if [ ! -x "$game" ]; then
    echo "rsfrg syscall test: game binary not executable: $game" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-rsfrg-syscalls.XXXXXX")
trap 'rm -rf "$dir"' EXIT

printf 'alpha from fixture\nbeta line\n' >"$dir/input.txt"
printf 'stale output that must be truncated completely\n' >"$dir/output.txt"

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

cat >"$dir/program.real" <<'EOF'
(load-file "examples/lib/bnumber.real")
(define (check condition code) (if condition #t (exit code)))
(check (equal? (append '(1 2) '(3 4)) '(1 2 3 4)) 9)
(check (equal? (reverse '(1 2 3)) '(3 2 1)) 10)
(check (equal? (map (lambda (x) (+ x 1)) '(1 2 3)) '(2 3 4)) 11)
(check (equal? (write-to-string -45) "-45") 12)
(check (= (string->number "123") 123) 13)
(check (equal? (nth 1 (catch-result 'x (lambda () (throw 'x 7)))) 7) 14)
(check (equal? (nth 1 (catch-result 'x (lambda () 5))) 5) 15)
(check (= (car (catch-result 'x (lambda () 5))) #t) 16)
(check (>= (heap-used) 1) 17)
(check (>= (heap-allocated) (heap-used)) 18)
(define g 10)
(define (bump-g) (set! g (+ g 1)) g)
(set! g 20)
(check (= (bump-g) 21) 7)
(define (mut-test x y)
  (set! x (+ x 1))
  (let ((z (lambda () (set! y (+ y x)) y)))
    (set! y (+ y 1))
    (z)))
(check (= (mut-test 1 2) 5) 6)
(define (id x) x)
(define (tail-id x) (id x))
(define (tail-loop n)
  (if (= n 0) 0 (tail-loop (tail-id (- n 1)))))
(check (= (tail-loop 10) 0) 8)

; Native runtime helpers added for stage-2 self-hosting.
(check (equal? (write-to-string '(1 2 3)) "(1 2 3)") 20)
(check (equal? (write-to-string '(1 . 2)) "(1 . 2)") 21)
(check (equal? (write-to-string '(1 (2 3))) "(1 (2 3))") 22)
(check (= (floor 7) 7) 23)
(check (= (floor -3) -3) 24)
(check (equal? (string-split-lines "") '("")) 25)
(let ((l (string-split-lines "a\nb\n")))
  (check (= (length l) 3) 26)
  (check (equal? (nth 0 l) "a") 27)
  (check (equal? (nth 1 l) "b") 28)
  (check (equal? (nth 2 l) "") 29))
(let ((l (string-split-lines "\n\n")))
  (check (= (length l) 3) 30)
  (check (equal? (nth 0 l) "") 31)
  (check (equal? (nth 1 l) "") 32)
  (check (equal? (nth 2 l) "") 33))
(define g1 (gensym))
(define g2 (gensym "pre_"))
(define g3 (gensym))
(check (symbol? g1) 34)
(check (symbol? g2) 35)
(check (symbol? g3) 36)
(check (not (equal? g1 g3)) 37)
(check (not (equal? g1 g2)) 38)
(check (equal? (string-byte-take (write-to-string g1) 1) "g") 39)
(check (equal? (string-byte-take (write-to-string g2) 4) "pre_") 40)
(define gsc-before (symbol-count))
(define g4 (gensym "uninterned_"))
(define g5 (gensym "uninterned_"))
(check (= (symbol-count) gsc-before) 181)
(check (symbol? g4) 182)
(check (not (equal? g4 g5)) 183)
(check (= (apply (lambda (x y) (+ x y)) '(20 22)) 42) 41)
(let ((k 10))
  (check (= (apply (lambda (a b) (+ a b k)) '(1 2)) 13) 42))

; Native string->number + floating-point behavior.
(check (= (string->number "-45") -45) 43)
(check (= (string->number "+12") 12) 44)
(check (= (string->number " 12") 12) 45)
(check (= (string->number "00012") 12) 46)
(check (null? (string->number "12 ")) 47)
(check (null? (string->number "")) 48)
(check (= (string->number "1.5") 1.5) 49)
(check (= (string->number "1e3") 1000) 50)
(check (null? (string->number ".")) 51)
(check (null? (string->number "+")) 52)
(check (null? (string->number "--1")) 53)
(check (number? (string->number "999999999999999999999")) 54)
(check (equal? (write-to-string (string->number "1152921504606846975"))
               "1152921504606846975") 55)
(check (equal? (write-to-string (string->number "-1152921504606846976"))
               "-1152921504606846976") 56)
(check (number? (string->number "1152921504606846976")) 57)

; Native floating-point values, arithmetic, comparisons, floor, formatting.
(check (equal? (write-to-string 1.5) "1.5") 80)
(check (equal? (write-to-string -2.25) "-2.25") 81)
(check (equal? (write-to-string 0.25) "0.25") 82)
(check (= (+ 1 2.5) 3.5) 83)
(check (= (- 5 2.5) 2.5) 84)
(check (= (* 2 3.5) 7) 85)
(check (= (/ 5 2) 2.5) 86)
(check (= (/ 4 2) 2) 87)
(check (= (/ 5.0 2) 2.5) 88)
(check (< 1 1.5) 89)
(check (= 1 1.0) 90)
(check (> 2.0 1) 91)
(check (<= 1.0 1) 92)
(check (>= 2 2.0) 93)
(check (= (floor 3.7) 3) 94)
(check (= (floor -3.7) -4) 95)
(check (= (floor -1.0) -1) 96)
(check (integer? 3.0) 97)
(check (not (integer? 3.5)) 98)
(check (number? 3.5) 99)
(check (equal? 1 1.0) 100)
(check (equal? 1.5 1.5) 101)
(check (equal? (write-to-string (list 1 2.5 "x")) "(1 2.5 \"x\")") 102)
(check (equal? (car '(2.5)) 2.5) 103)
(check (= (sqrt 9) 3) 104)
(check (= (sqrt 2.25) 1.5) 105)
(check (= (string->number "3.") 3) 106)
(check (= (string->number ".5") 0.5) 107)
(check (= (string->number "1e-3") 0.001) 108)
(check (= (string->number "-2.5e-2") -0.025) 109)
(check (null? (string->number "1e400")) 110)
(check (null? (string->number "1.2.3")) 111)

; Actual project float library (examples/lib/bnumber.real) compiles and runs.
(check (= (bn-band 0.75) 9) 112)
(check (= (bn-blend 0.0 1.0 0.5) 0.75) 113)
(check (equal? (write-to-string (bn-blend 0.0 1.0 0.5)) "0.75") 114)

; filter: empty lists, ordering, truthiness, and builtin predicates.
(check (null? (filter (lambda (x) #t) '())) 120)
(check (equal? (filter (lambda (x) (> x 1)) '(1 2 3 4)) '(2 3 4)) 121)
(check (equal? (filter (lambda (x) #f) '(1 2 3)) '()) 122)
(check (equal? (filter (lambda (x) (if (= x 2) 'keep #f)) '(1 2 3))
               '(2)) 123)
(check (equal? (filter (lambda (x) 0) '(1 2)) '(1 2)) 124)
(check (equal? (filter null? (list '() 1 '() 2)) (list '() '())) 125)

; callable?: closures, aliases, native externals vs ordinary values.
(define (callable-helper x) x)
(check (callable? (lambda (x) x)) 126)
(check (callable? callable-helper) 127)
(check (callable? +) 128)
(check (callable? filter) 129)
(check (callable? map) 130)
(check (not (callable? 42)) 131)
(check (not (callable? 1.5)) 132)
(check (not (callable? "x")) 133)
(check (not (callable? 'x)) 134)
(check (not (callable? #t)) 135)
(check (not (callable? #f)) 136)
(check (not (callable? '())) 137)
(check (not (callable? (list 1))) 138)
(check (= (apply + '(1 2 3)) 6) 156)

; UTF-8 codepoint decoding and last-codepoint removal.
(check (null? (string-utf8-codepoints "")) 139)
(check (equal? (string-utf8-codepoints "ABC") '(65 66 67)) 140)
(check (equal? (string-utf8-codepoints "é") '(233)) 141)
(check (equal? (string-utf8-codepoints "€") '(8364)) 142)
(check (equal? (string-utf8-codepoints "😀") '(128512)) 143)
(check (equal? (string-utf8-codepoints "aé€😀") '(97 233 8364 128512)) 144)
(check (equal? (string-utf8-pop "") "") 145)
(check (equal? (string-utf8-pop "a") "") 146)
(check (equal? (string-utf8-pop "abc") "ab") 147)
(check (equal? (string-utf8-pop "é") "") 148)
(check (equal? (string-utf8-pop "aé") "a") 149)
(check (equal? (string-utf8-pop "aé€") "aé") 150)
(check (equal? (string-utf8-pop "😀") "") 151)
(check (equal? (string-utf8-pop "x😀y") "x😀") 152)
(check (equal? (string-utf8-pop "aé€😀") "aé€") 153)
(check (= (string-byte-length (string-utf8-pop "aé")) 1) 154)
(check (= (string-byte-length (string-utf8-pop "aé€")) 3) 155)
(check (equal? (string-utf8-rest "abc") "bc") 157)
(check (equal? (string-utf8-rest "a") "") 158)
(check (equal? (string-utf8-rest "é") "") 159)
(check (equal? (string-utf8-rest "éa") "a") 160)
(check (equal? (string-utf8-rest "€a") "a") 161)
(check (equal? (string-utf8-rest "😀a") "a") 162)
(check (equal? (string-utf8-rest "aé€😀") "é€😀") 163)
(check (= (string-byte-length (string-utf8-rest "aé")) 2) 164)

; UTF-8 length/first/take/drop and deterministic random-u32.
(check (= (string-utf8-length "") 0) 184)
(check (= (string-utf8-length "abc") 3) 185)
(check (= (string-utf8-length "aé中😀") 4) 186)
(check (equal? (string-utf8-first-char "") "") 187)
(check (equal? (string-utf8-first-char "abc") "a") 188)
(check (equal? (string-utf8-first-char "éx") "é") 189)
(check (equal? (string-utf8-first-char "😀x") "😀") 190)
(check (equal? (string-utf8-take "aé中" 2) "aé") 191)
(check (equal? (string-utf8-take "aé中" 0) "") 192)
(check (equal? (string-utf8-take "aé中" 99) "aé中") 193)
(check (equal? (string-utf8-take "" 99) "") 194)
(check (equal? (string-utf8-drop "aé中" 1) "é中") 195)
(check (equal? (string-utf8-drop "aé中" 99) "") 196)
(check (equal? (string-utf8-drop "aé中" 0) "aé中") 197)
(check (= (random-u32) 1015568748) 198)
(check (= (random-u32) 1586005467) 199)
(check (= (random-u32) 2165703038) 200)
(check (= (random-u32) 3027450565) 201)

; Symbol intern high-water reporting.
(define sc0 (symbol-count))
(define sy1 (string->symbol "native-sym-one"))
(define sc1 (symbol-count))
(define sy2 (string->symbol "native-sym-one"))
(define sc2 (symbol-count))
(check (= (- sc1 sc0) 1) 58)
(check (= sc2 sc1) 59)
(check (equal? sy1 sy2) 60)

; file-write-bytes byte-exact output.
(define cli (args))
(define in-path (nth 1 cli))
(define out-path (nth 2 cli))
(define bytes-path (string-append in-path ".bytes"))
(check (file-write-bytes bytes-path (list 0 1 2 65 255)) 61)
(let ((raw (file-read bytes-path)))
  (check (not (null? raw)) 62)
  (check (= (string-byte-length raw) 5) 63)
  (check (= (string-byte-code raw 0) 0) 64)
  (check (= (string-byte-code raw 1) 1) 65)
  (check (= (string-byte-code raw 2) 2) 66)
  (check (= (string-byte-code raw 3) 65) 67)
  (check (= (string-byte-code raw 4) 255) 68))

; Unwind invariants: nesting, captured closures, let/closure frames, tail calls.
(check (equal? (catch-result 'inner (lambda () (throw 'inner 12)))
               '(#f 12)) 69)
(let ((r (catch-result 'outer
           (lambda ()
             (catch-result 'inner (lambda () (throw 'outer 13)))))))
  (check (equal? r '(#f 13)) 70))
(let ((r (catch-result 'outer
           (lambda ()
             (catch-result 'inner (lambda () (throw 'inner 14)))))))
  (check (= (car r) #t) 71)
  (check (equal? (nth 1 r) '(#f 14)) 72))
(define (make-thrower v) (lambda () (throw 'cap v)))
(let ((r (catch-result 'cap (make-thrower 42))))
  (check (equal? r '(#f 42)) 73))
(define (frame-throw n)
  (if (= n 0)
      (throw 'frames 77)
      (let ((v (+ n 1)))
        (let ((f (lambda () (+ v (frame-throw (- n 1))))))
          (f)))))
(let ((r (catch-result 'frames (lambda () (frame-throw 5)))))
  (check (equal? r '(#f 77)) 74))
(define (tail-throw n)
  (if (= n 0) (throw 'tail 88) (tail-throw (- n 1))))
(let ((r (catch-result 'tail (lambda () (tail-throw 50)))))
  (check (equal? r '(#f 88)) 75))
(define (nest-other n)
  (if (= n 0)
      (throw 'deep 99)
      (catch-result 'other (lambda () (nest-other (- n 1))))))
(let ((r (catch-result 'deep (lambda () (nest-other 200)))))
  (check (equal? r '(#f 99)) 76))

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

compile_program "$dir/program.real" program

"$dir/program" "$dir/input.txt" "$dir/output.txt"
cmp "$dir/input.txt" "$dir/output.txt"
printf '\000\001\002A\377' >"$dir/expected.bytes"
cmp "$dir/expected.bytes" "$dir/input.txt.bytes"

if "$dir/program" "$dir/missing.txt" "$dir/missing-out.txt"; then
    echo "rsfrg syscall test: missing input unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    if [ "$status" -ne 2 ]; then
        echo "rsfrg syscall test: missing input exit status $status (expected 2)" >&2
        exit 1
    fi
fi

if "$dir/program" "$dir/input.txt" "$dir/no-such-dir/out.txt"; then
    echo "rsfrg syscall test: bad output path unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    if [ "$status" -ne 4 ]; then
        echo "rsfrg syscall test: bad output exit status $status (expected 4)" >&2
        exit 1
    fi
fi

if "$dir/program" "$dir/only-one-arg"; then
    echo "rsfrg syscall test: wrong argc unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    if [ "$status" -ne 5 ]; then
        echo "rsfrg syscall test: wrong argc exit status $status (expected 5)" >&2
        exit 1
    fi
fi

# error exits immediately (not catchable by catch-result) with message on stderr.
cat >"$dir/error_fixture.real" <<'EOF'
(print "before-error")
(catch-result 'x (lambda () (error "boom-message")))
(print "after-error")
EOF
compile_program "$dir/error_fixture.real" error_fixture
if "$dir/error_fixture" >"$dir/error.out" 2>"$dir/error.err"; then
    echo "rsfrg syscall test: error unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    test "$status" -eq 1
fi
grep -q "before-error" "$dir/error.out"
if grep -q "after-error" "$dir/error.out"; then
    echo "rsfrg syscall test: error was caught" >&2
    exit 1
fi
grep -q "boom-message" "$dir/error.err"

# Non-number floor is a runtime type error.
cat >"$dir/floor_fixture.real" <<'EOF'
(print (floor "x"))
EOF
compile_program "$dir/floor_fixture.real" floor_fixture
if "$dir/floor_fixture" >"$dir/floor.out" 2>"$dir/floor.err"; then
    echo "rsfrg syscall test: floor type error unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    test "$status" -eq 1
fi
grep -q "Runtime type error" "$dir/floor.err"

# Symbol intern table overflow aborts cleanly instead of overwriting .bss.
cat >"$dir/symbol_overflow.real" <<'EOF'
(define (fill n)
  (if (= n 0)
      #t
      (let ((s (string-append "sym-" (write-to-string n))))
        (string->symbol s)
        (fill (- n 1)))))
(fill 65536)
(print (symbol-count))
(string->symbol "overflow")
(print "unexpected")
EOF
compile_program "$dir/symbol_overflow.real" symbol_overflow
if "$dir/symbol_overflow" >"$dir/symbol.out" 2>"$dir/symbol.err"; then
    echo "rsfrg syscall test: symbol overflow unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    test "$status" -eq 1
fi
grep -q "^65536$" "$dir/symbol.out"
if grep -q "unexpected" "$dir/symbol.out"; then
    echo "rsfrg syscall test: execution continued after symbol overflow" >&2
    exit 1
fi
grep -q "Symbol table full" "$dir/symbol.err"

# Handler stack overflow (depth > 256) aborts cleanly.
cat >"$dir/handler_overflow.real" <<'EOF'
(define (nest n)
  (if (= n 0)
      1
      (catch-result 'x (lambda () (nest (- n 1))))))
(print (nest 257))
EOF
compile_program "$dir/handler_overflow.real" handler_overflow
if "$dir/handler_overflow" >"$dir/handler.out" 2>"$dir/handler.err"; then
    echo "rsfrg syscall test: handler overflow unexpectedly succeeded" >&2
    exit 1
else
    status=$?
    test "$status" -eq 1
fi
grep -q "Handler stack overflow" "$dir/handler.err"

echo "rsfrg syscall native test passed"
