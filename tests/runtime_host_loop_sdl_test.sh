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

# The native REAL runtime host loop is the default for interactive desktop runs.
set +e
timeout 15 "$game" tests/runtime_host_loop_probe.real \
    >"$dir/default.log" 2>"$dir/default.err"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "runtime host loop test: default exit $status" >&2
    sed -n '1,40p' "$dir/default.log" >&2 || true
    sed -n '1,40p' "$dir/default.err" >&2 || true
    exit 1
fi
grep -q 'Running native REAL runtime host loop' "$dir/default.log"
grep -q '^"REAL-HOST-LOOP-PROBE"$' "$dir/default.log"

# The legacy C loop remains available as an explicit compatibility option.
set +e
timeout 15 "$game" --c-host-loop tests/runtime_host_loop_probe.real \
    >"$dir/legacy.log" 2>"$dir/legacy.err"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "runtime host loop test: legacy exit $status" >&2
    sed -n '1,40p' "$dir/legacy.log" >&2 || true
    sed -n '1,40p' "$dir/legacy.err" >&2 || true
    exit 1
fi
grep -q 'Running. Press Escape to quit.' "$dir/legacy.log"
grep -q '^"REAL-HOST-LOOP-PROBE"$' "$dir/legacy.log"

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

# Live reload of a compiled project through the REAL host loop. The project
# starts compiled, prints V1 on render, then a source edit triggers engine
# compiled reload and the new artifact prints V2 and quits.
mkdir -p "$dir/compiled/cache"
cat >"$dir/compiled/manifest.real" <<'MANIFEST'
(project
  (id "compiled-host-reload")
  (title "Compiled Host Reload")
  (version "0.1.0")
  (entry "main.real")
  (files ("main.real"))
  (save (schema 1)))
MANIFEST
compiled_main="$dir/compiled/main.real"
compiled_marker="$dir/compiled/started.marker"
cat >"$compiled_main" <<PROJ
(define (update) nil)
(define (render)
  (if (not (file-exists? "$compiled_marker"))
      (file-write "$compiled_marker" "started")
      #t)
  (print "COMPILED-HOST-LOOP-V1"))
PROJ
set +e
REDEN_CACHE_DIR="$dir/compiled/cache"     timeout 60 "$game" --real-host-loop --project "$dir/compiled"     >"$dir/compiled.log" 2>"$dir/compiled.err" &
pid=$!
set -e
i=0
while [ ! -f "$compiled_marker" ] && kill -0 "$pid" 2>/dev/null && [ "$i" -lt 400 ]; do
    sleep 0.05
    i=$((i + 1))
done
if [ ! -f "$compiled_marker" ]; then
    kill "$pid" 2>/dev/null || true
    echo "runtime host loop test: compiled project did not reach first render" >&2
    sed -n '1,80p' "$dir/compiled.log" >&2 || true
    sed -n '1,80p' "$dir/compiled.err" >&2 || true
    wait "$pid" 2>/dev/null || true
    exit 1
fi
cat >"$compiled_main" <<'PROJ'
(define (update) nil)
(define (render)
  (print "COMPILED-HOST-LOOP-V2")
  (request-quit))
PROJ
set +e
wait "$pid"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "runtime host loop test: compiled reload exit $status" >&2
    sed -n '1,80p' "$dir/compiled.log" >&2 || true
    sed -n '1,80p' "$dir/compiled.err" >&2 || true
    exit 1
fi
grep -q 'Running compiled project' "$dir/compiled.log"
grep -q '^"COMPILED-HOST-LOOP-V1"$' "$dir/compiled.log"
grep -q '^"COMPILED-HOST-LOOP-V2"$' "$dir/compiled.log"
echo "REAL host loop SDL probe passed"
