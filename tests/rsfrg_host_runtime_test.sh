#!/bin/sh
# Native headless host-runtime verification for the DP-shaped surface:
# project-file + (load-file (project-file ...)), entity-create/get/set,
# native for-each, closures in records with callable?/map/filter/set!,
# and write-data/read-data-file serialization round-trips.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"
ulimit -s 65536 2>/dev/null || true

if [ ! -x "$game" ]; then
    echo "rsfrg host runtime test: game binary not executable: $game" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-rsfrg-host.XXXXXX")
trap 'rm -rf "$dir"' EXIT

cat >"$dir/manifest.real" <<'EOF'
(project
  (id "rsfrg-host-fixture")
  (title "Forge Host Fixture")
  (version "0.1.0")
  (entry "main.real")
  (files ("lib.real" "main.real"))
  (save (schema 1)))
EOF

cat >"$dir/lib.real" <<'EOF'
(define (lib-double x) (+ x x))
EOF

cat >"$dir/data.real" <<'EOF'
; passive report data with comments, escapes and dotted pairs
("report"
  (1 -2 3.5)
  (("ok" . #t) (sym "line\nnext\"quote"))
  nil #false #true 'quoted ())
EOF

cat >"$dir/main.real" <<'EOF'
(load-file (project-file "lib.real"))
(define failures 0)
(define (check c code)
  (if c #t (begin (print (list 'FAIL code)) (set! failures (+ failures 1)) #f)))

(check (= (lib-double 21) 42) 1)
(check (file-exists? (project-file "data.real")) 2)

; DP-style closure records + callable?/map/filter/set!/for-each.
(define (make-record name fn) (list name fn))
(define record (make-record "inc" (lambda (x) (+ x 1))))
(check (callable? (nth 1 record)) 3)
(check (equal? (map (lambda (x) ((nth 1 record) x)) '(1 2 3)) '(2 3 4)) 4)
(check (equal? (filter (lambda (x) (> x 1)) '(1 2 3)) '(2 3)) 5)
(define total 0)
(for-each (lambda (x) (set! total (+ total x))) '(1 2 3 4))
(check (= total 10) 6)
(for-each (lambda (x) x) '())

; Entity storage, updates, record/list reachability and GC preservation.
(define state (entity-create "state"))
(check (equal? (entity-get state "missing") nil) 7)
(entity-set state "count" 0)
(for-each (lambda (x) (entity-set state "count" (+ (entity-get state "count") x))) '(1 2 3 4))
(check (= (entity-get state "count") 10) 8)
(entity-set state "count" 99)
(check (= (entity-get state "count") 99) 9)
(entity-set state "self-list" (list record state))
(check (equal? (entity-get state "self-list") (list record state)) 10)
(gc-collect)
(check (= (entity-get (car (cdr (entity-get state "self-list"))) "count") 99) 11)
(check (callable? (nth 1 (car (entity-get state "self-list")))) 12)

; read-data-file + write-data serialization/round-trip.
(define data (read-data-file (project-file "data.real")))
(check (equal? (car data) "report") 13)
(check (equal? (car (cdr data)) '(1 -2 3.5)) 14)
(check (equal? (nth 6 data) (list 'quote 'quoted)) 19)
(define report-text (write-data data))
(check (equal? (write-data (list "a\"b\n\t\\" 'sym #t #f nil '(1 . 2)))
               "(\"a\\\"b\\n\\t\\\\\" sym #t #f nil (1 . 2))") 15)
(define out-path (project-file "report.real"))
(check (file-write out-path report-text) 16)
(check (equal? (read-data-file out-path) data) 17)
(check (equal? (write-data (read-data-file out-path)) report-text) 18)

(if (= failures 0)
    (print "HOST-OK")
    (exit 1))
EOF

RSFRG_SRC="$dir/main.real" RSFRG_ASM="$dir/main.s" \
    "$game" --headless --ticks 1 tests/rsfrg_stage1_compile_asm.real \
    >"$dir/compile.log" 2>&1
test -s "$dir/main.s"
RSFRG_ASM="$dir/main.s" RSFRG_OUT="$dir/main" \
    "$game" --headless --ticks 1 tests/rsfrg_stage1_assemble_elf.real \
    >"$dir/assemble.log" 2>&1
test -s "$dir/main"
chmod +x "$dir/main"

"$dir/main" >"$dir/out"
grep -q '^"HOST-OK"$' "$dir/out"
test "$(wc -l < "$dir/out")" -eq 1

echo "rsfrg host runtime test passed"
