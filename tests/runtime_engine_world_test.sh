#!/bin/sh
# Build and cache a full engine-bootstrap RVM world on the native REAL runtime.
set -eu
if [ "$#" -lt 1 ]; then
    echo "usage: runtime_engine_world_test.sh NATIVE-RUNTIME" >&2
    exit 2
fi
native=$1
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"
if [ ! -x "$native" ]; then
    echo "runtime engine world test: binary not executable: $native" >&2
    exit 1
fi
dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-engine-world.XXXXXX")
trap 'rm -rf "$dir"' EXIT
cache="$dir/cache"
mkdir -p "$cache"
run_check() {
    name=$1
    shift
    if ! timeout 120 env "$@" >"$dir/$name.log" 2>"$dir/$name.err"; then
        echo "runtime engine world test: $name failed" >&2
        sed -n '1,100p' "$dir/$name.log" >&2 || true
        sed -n '1,100p' "$dir/$name.err" >&2 || true
        exit 1
    fi
}
run_check build REDEN_BUILD_ENGINE_WORLD=1 REDEN_CACHE_DIR="$cache" \
    "$native" tests/fixtures/compiler-world/manifest.real
grep -q 'Running compiled engine world: tests/fixtures/compiler-world/manifest.real' \
    "$dir/build.log"
if grep -q 'Running compiled project' "$dir/build.log"; then
    echo "runtime engine world test: fell back to project-only world" >&2
    sed -n '1,100p' "$dir/build.log" >&2 || true
    exit 1
fi
grep -q 'compiled-tick 1' "$dir/build.log"
ls "$cache"/*.rvm >/dev/null
# A later launch without the build flag must reuse the fresh engine-world cache.
run_check cached REDEN_CACHE_DIR="$cache" \
    "$native" tests/fixtures/compiler-world/manifest.real
grep -q 'Running compiled engine world: tests/fixtures/compiler-world/manifest.real' \
    "$dir/cached.log"
if grep -q 'Running compiled project' "$dir/cached.log"; then
    echo "runtime engine world test: cached launch fell back to project-only world" >&2
    sed -n '1,100p' "$dir/cached.log" >&2 || true
    exit 1
fi
grep -q 'compiled-tick 1' "$dir/cached.log"
echo "Native REAL runtime engine-world build passed"
