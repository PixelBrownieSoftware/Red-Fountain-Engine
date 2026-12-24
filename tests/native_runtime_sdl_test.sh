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
# Switching projects keeps the active project across hot reload: editing a
# project launched from another project must reload that project, not the
# previous launcher/driver project.
mkdir -p "$dir/switch"
switch_target="$dir/switch/target.real"
switch_driver="$dir/switch/driver.real"
switch_marker="$dir/switch/started.marker"
cat >"$switch_target" <<PROJ
(define (update) nil)
(define (render) (print "NATIVE-SWITCH-V1"))
PROJ
cat >"$switch_driver" <<PROJ
(define switched #f)
(define (update) nil)
(define (render)
  (if (not switched)
      (begin
        (set! switched #t)
        (launch-project "$switch_target")
        (if (not (file-exists? "$switch_marker"))
            (file-write "$switch_marker" "switched")
            #t))
      nil))
PROJ
set +e
timeout 30 "$game" --native-runtime "$switch_driver" \
    >"$dir/switch.log" 2>"$dir/switch.err" &
pid=$!
set -e
i=0
while [ ! -f "$switch_marker" ] && kill -0 "$pid" 2>/dev/null && [ "$i" -lt 400 ]; do
    sleep 0.05
    i=$((i + 1))
done
if [ ! -f "$switch_marker" ]; then
    kill "$pid" 2>/dev/null || true
    echo "native runtime test: switched project did not reach first render" >&2
    sed -n '1,100p' "$dir/switch.log" >&2 || true
    sed -n '1,100p' "$dir/switch.err" >&2 || true
    wait "$pid" 2>/dev/null || true
    exit 1
fi
cat >"$switch_target" <<'PROJ'
(define (update) nil)
(define (render)
  (print "NATIVE-SWITCH-V2")
  (request-quit))
PROJ
set +e
wait "$pid"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "native runtime test: switched project reload exit $status" >&2
    sed -n '1,100p' "$dir/switch.log" >&2 || true
    sed -n '1,100p' "$dir/switch.err" >&2 || true
    exit 1
fi
grep -q '^"NATIVE-SWITCH-V2"$' "$dir/switch.log"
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
# Manifest project context: project-id/project-file, encrypted vessel saves,
# and palette texture loading through the native host bridge.
mkdir -p "$dir/vessel-world" "$dir/saves"
cat >"$dir/vessel-world/manifest.real" <<'MANIFEST'
(project
  (id "native-vessel-world")
  (title "Native Vessel")
  (version "0.1.0")
  (entry "main.real")
  (files ("main.real"))
  (save (schema 2)))
MANIFEST
cat >"$dir/vessel-world/main.real" <<'PROJ'
(define (update) nil)
(define slot "native-slot")
(define payload (write-to-string (list "v" 123)))
(if (vessel-exists? slot) (vessel-delete slot) nil)
(if (not (equal? (vessel-load slot) nil)) (error "missing vessel should be nil"))
(if (not (equal? (project-id) "native-vessel-world")) (error "project id mismatch"))
(if (not (string? (vessel-directory))) (error "directory missing"))
(if (not (string? (project-file "main.real"))) (error "project-file missing"))
(if (not (vessel-save slot payload)) (error "save failed"))
(if (not (equal? (vessel-load slot) payload)) (error "load mismatch"))
(let ((path (vessel-path slot)))
  (if (not (string? path)) (error "path missing"))
  (file-write path "plain text")
  (let ((result (try-eval (list 'vessel-load slot))))
    (if (nth 0 result) (error "tampered vessel accepted"))))
(if (not (vessel-delete slot)) (error "delete failed"))
(let ((path (project-file "append-test.txt")))
  (if (file-exists? path) (file-delete path) nil)
  (if (not (file-write path "a\n")) (error "append seed failed"))
  (if (not (file-append path "b\n")) (error "file-append failed"))
  (if (not (equal? (file-read path) "a\nb\n"))
      (error "file-append mismatch"))
  (file-delete path))
(let ((texture (display-load-palette-texture
                  "character-editor/assets/legs.png"
                  (list (list 0 0 0 255 0 0)))))
  (if (not texture) (error "palette texture failed"))
  (display-free-texture texture))
(print "NATIVE-VESSEL-PALETTE-OK")
(define (render)
  (request-quit))
PROJ
set +e
REDEN_SAVE_DIR="$dir/saves" timeout 40 "$game" --native-runtime     --project "$dir/vessel-world" >"$dir/vessel.log" 2>"$dir/vessel.err"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "native runtime test: vessel/palette exit $status" >&2
    sed -n '1,100p' "$dir/vessel.log" >&2 || true
    sed -n '1,100p' "$dir/vessel.err" >&2 || true
    exit 1
fi
grep -q '^"NATIVE-VESSEL-PALETTE-OK"$' "$dir/vessel.log"

# The character editor exercises the broad renderer/input/texture surface.
set +e
timeout 60 "$game" --native-runtime character-editor/render-test.real \
    >"$dir/char.log" 2>"$dir/char.err"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "native runtime test: character editor exit $status" >&2
    sed -n '1,100p' "$dir/char.log" >&2 || true
    sed -n '1,100p' "$dir/char.err" >&2 || true
    exit 1
fi
grep -q 'Running native REAL runtime host loop' "$dir/char.log"
grep -q 'Goodbye!' "$dir/char.log"
if grep -q 'REAL engine-render failed' "$dir/char.log"; then
    echo "native runtime test: character editor render hook failed" >&2
    exit 1
fi
# Compiled RVM project/engine-world hooks on the native runtime: compile a
# small manifest project through the native evaluator and run its bytecode
# engine-update/engine-render labels in the native VM.
mkdir -p "$dir/compiled-world" "$dir/compiled-cache"
cat >"$dir/compiled-world/manifest.real" <<'MANIFEST'
(project
  (id "native-compiled-engine")
  (title "Native Compiled Engine")
  (version "0.1.0")
  (entry "main.real")
  (files ("main.real"))
  (save (schema 1)))
MANIFEST
cat >"$dir/compiled-world/main.real" <<'PROJ'
(define (engine-update)
  (print "COMPILED-ENGINE-UPDATE"))
(define (engine-render)
  (print "COMPILED-ENGINE-RENDER")
  (request-quit))
PROJ
set +e
REDEN_FORCE_PROJECT_COMPILE=1 REDEN_CACHE_DIR="$dir/compiled-cache" \
    timeout 60 "$game" --native-runtime --project "$dir/compiled-world" \
    >"$dir/compiled.log" 2>"$dir/compiled.err"
status=$?
set -e
if [ "$status" -ne 0 ]; then
    echo "native runtime test: compiled engine exit $status" >&2
    sed -n '1,120p' "$dir/compiled.log" >&2 || true
    sed -n '1,120p' "$dir/compiled.err" >&2 || true
    exit 1
fi
grep -q 'Running native REAL runtime host loop' "$dir/compiled.log"
grep -q 'Running compiled project' "$dir/compiled.log"
grep -q '^"COMPILED-ENGINE-RENDER"$' "$dir/compiled.log"
echo "Native REAL runtime SDL probe passed"
