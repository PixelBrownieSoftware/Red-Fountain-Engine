#!/bin/sh
# Verify the grey-box platform host artifact and its CMake metadata manifest.
set -eu
host=$1
meta=$2
version=$3
target=$4
wine=${5:-}
backend=${6:-}

dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-host-test.XXXXXX")
trap 'rm -rf "$dir"' EXIT
run_host() {
    if [ -n "$wine" ]; then
        timeout 60 env WINEPREFIX="$dir/wineprefix" WINEDEBUG=-all "$wine" "$host" "$@"
    else
        "$host" "$@"
    fi
}
info=$(run_host --host-info | tr -d '\r')
printf '%s\n' "$info" | grep -q '^id=red-fountain-platform-host$'
printf '%s\n' "$info" | grep -q "^version=$version$"
printf '%s\n' "$info" | grep -q "^target=$target$"
if [ -n "$backend" ]; then
    printf '%s\n' "$info" | grep -q "^backend=$backend$"
fi
printf '%s\n' "$info" | grep -q '^abi=1$'
printf '%s\n' "$info" | grep -q '^capabilities=63$'

test -f "$meta"
grep -q '(id "red-fountain-platform-host")' "$meta"
grep -q "(version \"$version\")" "$meta"
grep -q "(target \"$target\")" "$meta"
if [ -n "$backend" ]; then
    grep -q "(backend \"$backend\")" "$meta"
fi
grep -q '(abi 1)' "$meta"
grep -q '(capabilities 63)' "$meta"
grep -q '(file "bin/platform-host")' "$meta"
sha=$(cmake -E sha256sum "$host" | awk '{print $1}')
grep -q "(sha256 \"$sha\")" "$meta"
echo "Platform host artifact test passed"
