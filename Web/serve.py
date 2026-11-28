#!/usr/bin/env python3
"""Local dev server for the Web build.

The wasm module uses threads (SharedArrayBuffer), which browsers only allow on
cross-origin isolated pages, so every response carries COOP/COEP headers.
`python3 -m http.server` does not send them.

Usage: python3 serve.py [--port 8000] [--dir Build/web-release] [--report-dir DIR]
Then open http://localhost:8000/  (localhost counts as a secure context for WebGPU).

--report-dir enables POST /__report (used by index.html?report=1): each report is
saved as <api>-<state>.json, plus <api>.png with the captured frame. Dev only.
"""
import argparse
import base64
import functools
import http.server
import json
import os
import re


class IsolatedHandler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".wasm": "application/wasm",
        ".js": "text/javascript",
        ".data": "application/octet-stream",
    }

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def do_POST(self):
        if self.path != "/__report" or not self.server.report_dir:
            self.send_error(404)
            return
        body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))))
        api = re.sub(r"[^a-z0-9]", "", str(body.get("api", "unknown")).lower()) or "unknown"
        state = re.sub(r"[^a-z]", "", str(body.get("state", "unknown")).lower()) or "unknown"
        image = body.pop("image", None)
        if image and image.startswith("data:image/png;base64,"):
            with open(os.path.join(self.server.report_dir, f"{api}.png"), "wb") as f:
                f.write(base64.b64decode(image.split(",", 1)[1]))
        with open(os.path.join(self.server.report_dir, f"{api}-{state}.json"), "w") as f:
            json.dump(body, f, indent=2)
        print(f"report: api={api} state={state}", flush=True)
        self.send_response(204)
        self.end_headers()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--dir", default=".", help="directory containing index.html")
    parser.add_argument("--report-dir", default=None, help="enable POST /__report, save reports here")
    args = parser.parse_args()

    handler = functools.partial(IsolatedHandler, directory=args.dir)
    with http.server.ThreadingHTTPServer(("127.0.0.1", args.port), handler) as httpd:
        httpd.report_dir = args.report_dir
        if args.report_dir:
            os.makedirs(args.report_dir, exist_ok=True)
        print(f"Serving {args.dir} at http://localhost:{args.port}/", flush=True)
        httpd.serve_forever()


if __name__ == "__main__":
    main()
