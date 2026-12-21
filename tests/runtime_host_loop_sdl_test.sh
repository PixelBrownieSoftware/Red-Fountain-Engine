#!/bin/sh
# Exercise the REAL-owned interactive host loop through a real platform/render
# backend (SDL dummy video driver): initial render/quit plus live project reload.
set -eu
if [ "$#" -lt 1 ]; then
    echo "usage: runtime_host_loop_sdl_test.sh GAME" >&2
    exit 2
fi
game=$1
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"
dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-real-host-loop.XXXXXX")
trap 'rm -rf "$dir"' EXIT

set +e
timeout 15 "$game" --real-host-loop tests/runtime_host_loop_probe.real \
    >"$dir/out.log" 2>"$dir/err.log"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "runtime host loop test: probe exit $status" >&2
    sed -n '1,40p' "$dir/out.log" >&2 || true
    sed -n '1,40p' "$dir/err.log" >&2 || true
    exit 1
fi
grep -q 'Running REAL host loop' "$dir/out.log"
grep -q '^"REAL-HOST-LOOP-PROBE"$' "$dir/out.log"
grep -q 'Goodbye!' "$dir/out.log"

# Live project reload through the REAL host loop and file watcher.
mkdir -p "$dir/reload"
project="$dir/reload/project.real"
marker="$dir/reload/started.marker"
cat >"$project" <<PROJ
(define (update) nil)
(define (render)
  (if (not (file-exists? "$marker"))
      (file-write "$marker" "started")
      #t)
  (print "HOST-LOOP-RELOAD-V1"))
PROJ
set +e
timeout 15 "$game" --real-host-loop "$project" \
    >"$dir/reload.log" 2>"$dir/reload.err" &
pid=$!
set -e
i=0
while [ ! -f "$marker" ] && kill -0 "$pid" 2>/dev/null && [ "$i" -lt 150 ]; do
    sleep 0.05
    i=$((i + 1))
done
if [ ! -f "$marker" ]; then
    kill "$pid" 2>/dev/null || true
    echo "runtime host loop test: project did not reach first render" >&2
    sed -n '1,40p' "$dir/reload.log" >&2 || true
    sed -n '1,40p' "$dir/reload.err" >&2 || true
    wait "$pid" 2>/dev/null || true
    exit 1
fi
cat >"$project" <<'PROJ'
(define (update) nil)
(define (render)
  (print "HOST-LOOP-RELOAD-V2")
  (request-quit))
PROJ
set +e
wait "$pid"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "runtime host loop test: reload exit $status" >&2
    sed -n '1,60p' "$dir/reload.log" >&2 || true
    sed -n '1,60p' "$dir/reload.err" >&2 || true
    exit 1
fi
grep -q '^"HOST-LOOP-RELOAD-V1"$' "$dir/reload.log"
grep -q '^"HOST-LOOP-RELOAD-V2"$' "$dir/reload.log"
echo "REAL host loop SDL probe passed"
