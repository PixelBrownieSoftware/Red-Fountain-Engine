#!/usr/bin/env python3
"""Serve a built browser game locally, then open it in the default browser."""

import functools
import errno
import http.server
from pathlib import Path
import socketserver
import sys
import threading
import webbrowser


def open_browser(url):
    try:
        opened = webbrowser.open(url)
    except (webbrowser.Error, OSError) as exc:
        print(f"Browser launch failed: {exc}", file=sys.stderr)
        opened = False
    if not opened:
        print(f"Could not open a browser automatically; open {url} yourself.", flush=True)


def main():
    root = Path(__file__).resolve().parent.parent
    if len(sys.argv) > 1:
        candidates = [Path(sys.argv[1]).resolve()]
    else:
        candidates = [root / "build" / "web", root / "build-web"]
    build = next((path for path in candidates if (path / "index.html").is_file()), None)
    if build is None:
        build = candidates[0]
        print(f"Browser build not found at {build / 'index.html'}. Build it first; see README.md.", file=sys.stderr)
        return 1
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(build))
    try:
        try:
            server = socketserver.TCPServer(("127.0.0.1", 8000), handler)
        except OSError as exc:
            if exc.errno != errno.EADDRINUSE:
                raise
            print("Port 8000 is in use; choosing an available local port.", flush=True)
            server = socketserver.TCPServer(("127.0.0.1", 0), handler)
        with server:
            url = f"http://127.0.0.1:{server.server_address[1]}/index.html"
            print(f"Serving {url} -- press Ctrl+C to stop.", flush=True)
            threading.Thread(target=open_browser, args=(url,), daemon=True).start()
            try:
                server.serve_forever()
            except KeyboardInterrupt:
                print("\nServer stopped.")
    except OSError as exc:
        print(f"Could not start browser server on 127.0.0.1: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
