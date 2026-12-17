#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if ! command -v python3 >/dev/null 2>&1; then
    echo "Python 3 is required to serve the browser build." >&2
    exit 1
fi
exec python3 "$root/tools/serve_web.py"
