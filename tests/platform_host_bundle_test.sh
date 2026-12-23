#!/bin/sh
# Verify a packaged platform host loads, verifies and executes its RFEP payload.
set -eu
redstone=$1
host=$2
target=$3
wine=${4:-}
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$root"
dir=$(mktemp -d "${TMPDIR:-/tmp}/rfe-host-bundle.XXXXXX")
trap 'rm -rf "$dir"' EXIT
cat >"$dir/program.real" <<'REAL'
(print "HOST-BUNDLE-OK")
REAL
"$redstone" --elf --target "$target" "$dir/program.real" "$dir/payload" >"$dir/compile.out"
grep -Eq '^(ELF|PE)$' "$dir/compile.out"
"$redstone" --package "$target" "$host" "0.1.0-test" \
    "$dir/payload" "$dir/bundle" >"$dir/package.out"
grep -q '^PACKAGED$' "$dir/package.out"
test -x "$dir/bundle/platform-host"
run_host() {
    if [ -n "$wine" ]; then
        (cd "$dir/bundle" && timeout 60 env WINEPREFIX="$dir/wineprefix" WINEDEBUG=-all "$wine" ./platform-host "$@")
    else
        (cd "$dir/bundle" && ./platform-host "$@")
    fi
}
run_host >"$dir/run.out" 2>"$dir/run.err"
grep -q '^"HOST-BUNDLE-OK"$' "$dir/run.out"
# Corrupting the payload must be rejected by the envelope integrity check.
python3 - "$dir/bundle/payload.rfep" <<'PY'
import sys
path = sys.argv[1]
data = bytearray(open(path, 'rb').read())
data[-1] ^= 1
open(path, 'wb').write(data)
PY
if run_host >"$dir/tamper.out" 2>&1; then
    echo "tampered RFEP payload unexpectedly ran" >&2
    exit 1
fi
grep -q 'RFEP payload checksum mismatch' "$dir/tamper.out"
echo "Platform host bundle test passed"
