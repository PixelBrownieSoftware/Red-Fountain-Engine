#!/bin/sh
# Arbiter Reden Command (--cli) terminal frontend checks.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"

if [ ! -x "$game" ]; then
    echo "arbiter reden command test: game binary not executable: $game" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-arc.XXXXXX")
trap 'rm -rf "$dir"' EXIT

cat >"$dir/manifest.real" <<'EOF'
(project
  (id "arc-console-fixture")
  (title "Arbiter Console Fixture")
  (version "0.1.0")
  (entry "main.real")
  (files ("lib.real" "main.real"))
  (save (schema 1)))
EOF

cat >"$dir/lib.real" <<'EOF'
(define (lib-greet name) (string-append "Hello, " name "!"))
EOF

cat >"$dir/main.real" <<'EOF'
(define (console-main)
  (console-write (string-append "PROJECT:" (project-id) "\n"))
  (let ((name (console-read-line "Name? ")))
    (if (null? name)
        (console-write "EOF\n")
        (begin
          (console-write (string-append (lib-greet name) "\n"))
          (let ((line (console-read-line)))
            (if (null? line)
                (console-write "DONE\n")
                (begin
                  (let ((ok (vessel-save "slot"
                                         (write-to-string (list "saved" name)))))
                    (if ok
                        (begin
                          (console-write (vessel-load "slot"))
                          (console-write "\n"))
                        (console-write "SAVE-FAIL\n")))
                  (console-write (string-append "ECHO:" line "\n")))))))))
EOF

printf 'Ada\nsecond\n' | \
    REDEN_SAVE_DIR="$dir/saves" "$game" --cli --project "$dir" \
    >"$dir/out" 2>"$dir/err"
cat >"$dir/expected" <<'EOF'
PROJECT:arc-console-fixture
Name? Hello, Ada!
("saved" "Ada")
ECHO:second
EOF
cmp "$dir/out" "$dir/expected"
if grep -q '\[GAME\]\|\[ARC\]\|\[RELOAD\]' "$dir/out"; then
    echo "engine diagnostics leaked onto console stdout" >&2
    exit 1
fi
grep -q '\[ARC\] Arbiter Reden Command' "$dir/err"

printf '' | "$game" --cli --project "$dir" >"$dir/eof.out" 2>"$dir/eof.err"
printf 'PROJECT:arc-console-fixture\nName? EOF\n' >"$dir/eof.expected"
cmp "$dir/eof.out" "$dir/eof.expected"

cat >"$dir/standalone.real" <<'EOF'
(define (console-main)
  (let ((line (console-read-line)))
    (if (null? line)
        (console-write "EMPTY\n")
        (console-write (string-append "IN:" line "\n")))))
EOF

printf 'hello\r\n' | "$game" --cli "$dir/standalone.real" >"$dir/line.out" 2>"$dir/line.err"
printf 'IN:hello\n' >"$dir/line.expected"
cmp "$dir/line.out" "$dir/line.expected"

printf '' | "$game" --arc "$dir/standalone.real" >"$dir/empty.out" 2>"$dir/empty.err"
printf 'EMPTY\n' >"$dir/empty.expected"
cmp "$dir/empty.out" "$dir/empty.expected"

cat >"$dir/nohook.real" <<'EOF'
(define answer 42)
EOF

if "$game" --cli "$dir/nohook.real" </dev/null >"$dir/nohook.out" 2>"$dir/nohook.err"; then
    echo "missing console-main unexpectedly succeeded" >&2
    exit 1
fi
test ! -s "$dir/nohook.out"
grep -q 'Arbiter Reden Command' "$dir/nohook.err"
grep -q 'console-main' "$dir/nohook.err"

if "$game" --cli --headless --ticks 1 "$dir/standalone.real" \
        </dev/null >"$dir/conflict.out" 2>"$dir/conflict.err"; then
    echo "--cli --headless unexpectedly succeeded" >&2
    exit 1
fi
grep -q 'cannot be combined' "$dir/conflict.err"

printf '(print 42)\n' >"$dir/headless.real"
"$game" --headless --ticks 1 "$dir/headless.real" \
    >"$dir/headless.out" 2>"$dir/headless.err"
grep -q '42' "$dir/headless.out"

echo "Arbiter Reden Command tests passed"
