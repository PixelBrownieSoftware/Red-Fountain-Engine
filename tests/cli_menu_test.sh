#!/bin/sh
# Arbiter Reden Command inverse-parser menu integration checks.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
game=${1:-"$root/build/linux-headless-release/game"}
cd "$root"

if [ ! -x "$game" ]; then
    echo "cli menu test: game binary not executable: $game" >&2
    exit 1
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-cli-menu.XXXXXX")
trap 'rm -rf "$dir"' EXIT

# Generic numbered menu: help, invalid number re-prompt, case-insensitive prefix.
cat >"$dir/generic.real" <<'EOF'
(load-file "arbiter/real/cli_menu.real")
(define options
  (list (list "alpha" "Alpha" "a")
        (list "beta" "Beta")
        (list "gamma" "Gamma")))
(define (console-main)
  (let ((choice
          (cli-menu-select-config options
            (list (list 'case-insensitive #t)
                  (list 'help "HELP-TEXT")))))
    (console-write
      (string-append "PICK:"
        (if (null? choice) "EOF" choice)
        "\n"))))
EOF

printf '?\n99\nAL\n' | "$game" --cli "$dir/generic.real" \
    >"$dir/generic.out" 2>"$dir/generic.err"
cat >"$dir/generic.expected" <<'EOF'
1. Alpha
2. Beta
3. Gamma
> HELP-TEXT
1. Alpha
2. Beta
3. Gamma
> Choose a number from 1 to 3.
1. Alpha
2. Beta
3. Gamma
> PICK:alpha
EOF
cmp "$dir/generic.out" "$dir/generic.expected"
if grep -q '\[GAME\]\|\[ARC\]\|\[RELOAD\]' "$dir/generic.out"; then
    echo "engine diagnostics leaked into generic menu stdout" >&2
    exit 1
fi

# Stale-option refresh: provider changes after the first prompt.
cat >"$dir/refresh.real" <<'EOF'
(load-file "arbiter/real/cli_menu.real")
(define first #t)
(define (provider)
  (if first
      (begin
        (set! first #f)
        (list (list "old" "Old option")))
      (list (list "new" "New option"))))
(define (console-main)
  (let ((choice (cli-menu-select-refresh-config provider nil)))
    (console-write
      (string-append "PICK:"
        (if (null? choice) "EOF" choice)
        "\n"))))
EOF

printf 'old\nnew\n' | "$game" --cli "$dir/refresh.real" \
    >"$dir/refresh.out" 2>"$dir/refresh.err"
cat >"$dir/refresh.expected" <<'EOF'
1. Old option
> Options changed; refreshing.
1. New option
> PICK:new
EOF
cmp "$dir/refresh.out" "$dir/refresh.expected"

# Interactive-fiction controller: multi-slot completion, back, execute,
# stale options after state change, validation re-prompt and cancellation.
mkdir -p "$dir/world"
cat >"$dir/world/manifest.real" <<'EOF'
(project
  (id "arc-menu-fixture")
  (title "ARC Menu Fixture")
  (version "0.1.0")
  (entry "main.real")
  (files ("main.real"))
  (save (schema 1)))
EOF
cat >"$dir/world/main.real" <<'EOF'
(load-file "arbiter/real/cli_menu.real")
(define world (entity-create "story"))
(define actions
  (list
    (list "look" "Look around" 0
          (lambda (state target) #t)
          (lambda (state target)
            (entity-set state "looked" #t)
            "You look around."))
    (list "take" "Take item" 1
          (lambda (state target)
            (and (equal? target "key")
                 (not (entity-get state "taken"))))
          (lambda (state target)
            (entity-set state "taken" #t)
            "You take the brass key."))))
(define targets (list (list "key" "Brass key")))
(define controller (if-controller world actions targets))
(define (console-main)
  (cli-menu-controller-config controller (list (list 'prompt "> ")))
  (console-write "MENU-DONE\n"))
EOF

printf '?\nbad\n99\nLO\nback\ntake\nbr\ndo\ntake\n@cancel\n' | \
    "$game" --cli --project "$dir/world" \
    >"$dir/world.out" 2>"$dir/world.err"
cat >"$dir/world.expected" <<'EOF'
Command: Choose an action
1. Look around
2. Take item
> Enter a number, option ID, or prefix. '?' shows help; '@back' goes back; '@execute' commits; '@cancel' stops.
Command: Choose an action
1. Look around
2. Take item
> Unknown option: bad
Command: Choose an action
1. Look around
2. Take item
> Choose a number from 1 to 2.
Command: Choose an action
1. Look around
2. Take item
> Command: Look around
1. Do it
2. Back
> Command: Choose an action
1. Look around
2. Take item
> Command: Take item
1. Brass key
2. Back
> Command: Take item Brass key
1. Do it
2. Back
> You take the brass key.
Command: Choose an action
1. Look around
> Unknown option: take
Command: Choose an action
1. Look around
> MENU-DONE
EOF
cmp "$dir/world.out" "$dir/world.expected"
if grep -q '\[GAME\]\|\[ARC\]\|\[RELOAD\]' "$dir/world.out"; then
    echo "engine diagnostics leaked into controller menu stdout" >&2
    exit 1
fi
grep -q '\[ARC\] Arbiter Reden Command' "$dir/world.err"

echo "Arbiter Reden Command menu tests passed"
