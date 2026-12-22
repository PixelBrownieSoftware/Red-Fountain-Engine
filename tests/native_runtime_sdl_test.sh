#!/bin/sh
# Exercise the windowed native REAL runtime host through the SDL dummy
# backend: renderer/input host bindings, REAL-owned loop and live reload.
set -eu
if [ "$#" -lt 1 ]; then
    echo "usage: native_runtime_sdl_test.sh GAME" >&2
    exit 2
fi
game=$1
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"
dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-native-runtime.XXXXXX")
trap 'rm -rf "$dir"' EXIT

set +e
timeout 30 "$game" --native-runtime tests/native_runtime_probe.real \
    >"$dir/probe.log" 2>"$dir/probe.err"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "native runtime test: probe exit $status" >&2
    sed -n '1,80p' "$dir/probe.log" >&2 || true
    sed -n '1,80p' "$dir/probe.err" >&2 || true
    exit 1
fi
grep -q 'Running native REAL runtime host loop' "$dir/probe.log"
grep -q '^"NATIVE-RUNTIME-PROBE"$' "$dir/probe.log"
grep -q 'Goodbye!' "$dir/probe.log"
if grep -q 'Loading REAL bootstrap' "$dir/probe.log"; then
    echo "native runtime test: C interpreter bootstrap path was used" >&2
    exit 1
fi

# Live project reload through the native runtime's REAL host loop and the
# platform file-watch host primitive.
mkdir -p "$dir/reload"
project="$dir/reload/project.real"
marker="$dir/reload/started.marker"
cat >"$project" <<PROJ
(define (update) nil)
(define (render)
  (if (not (file-exists? "$marker"))
      (file-write "$marker" "started")
      #t)
  (print "NATIVE-HOST-RELOAD-V1"))
PROJ
set +e
timeout 30 "$game" --native-runtime "$project" \
    >"$dir/reload.log" 2>"$dir/reload.err" &
pid=$!
set -e
i=0
while [ ! -f "$marker" ] && kill -0 "$pid" 2>/dev/null && [ "$i" -lt 400 ]; do
    sleep 0.05
    i=$((i + 1))
done
if [ ! -f "$marker" ]; then
    kill "$pid" 2>/dev/null || true
    echo "native runtime test: project did not reach first render" >&2
    sed -n '1,80p' "$dir/reload.log" >&2 || true
    sed -n '1,80p' "$dir/reload.err" >&2 || true
    wait "$pid" 2>/dev/null || true
    exit 1
fi
cat >"$project" <<'PROJ'
(define (update) nil)
(define (render)
  (print "NATIVE-HOST-RELOAD-V2")
  (request-quit))
PROJ
set +e
wait "$pid"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "native runtime test: reload exit $status" >&2
    sed -n '1,100p' "$dir/reload.log" >&2 || true
    sed -n '1,100p' "$dir/reload.err" >&2 || true
    exit 1
fi
grep -q '^"NATIVE-HOST-RELOAD-V1"$' "$dir/reload.log"
grep -q '^"NATIVE-HOST-RELOAD-V2"$' "$dir/reload.log"
# Texture/image renderer host bindings through the same native runtime path.
set +e
timeout 30 "$game" --native-runtime examples/game/image_render_test.real \
    >"$dir/image.log" 2>"$dir/image.err"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "native runtime test: image render exit $status" >&2
    sed -n '1,80p' "$dir/image.log" >&2 || true
    sed -n '1,80p' "$dir/image.err" >&2 || true
    exit 1
fi
grep -q 'Running native REAL runtime host loop' "$dir/image.log"
grep -q 'Goodbye!' "$dir/image.log"
echo "Native REAL runtime SDL probe passed"
