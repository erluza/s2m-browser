#!/usr/bin/env python3
"""S2M JS proxy: Chromium executes the page, the PS2 receives the DOM.

The PS2 client treats this as an HTTP forward proxy: it connects here and
sends "GET http://target/... HTTP/1.1". HTML pages are loaded in headless
Chromium (JavaScript runs, DOM is dumped), scripts are stripped, and the
result is returned. Images/CSS are passed through untouched.

Run:  python3 proxy/s2m_proxy.py --port 8080
PS2:  Options -> Proxy = <host>:8080
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

BROWSER = os.environ.get("S2M_BROWSER", "chromium")
ASSET_EXT = (
    ".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".ico", ".svg",
    ".css", ".js", ".woff", ".woff2", ".ttf", ".otf", ".mp3", ".mp4",
    ".webm", ".json", ".xml", ".txt", ".pdf", ".zip",
)


def is_asset(url: str) -> bool:
    path = urllib.parse.urlsplit(url).path.lower()
    return path.endswith(ASSET_EXT)


def render_html(url: str, timeout: int = 25) -> bytes:
    profile = tempfile.mkdtemp(prefix="s2m-hull-")
    cmd = [
        BROWSER, "--headless=new", "--no-sandbox", "--disable-gpu",
        "--disable-dev-shm-usage", "--hide-scrollbars",
        "--virtual-time-budget=5000", "--timeout=20000",
        f"--user-data-dir={profile}", "--dump-dom", url,
    ]
    try:
        p = subprocess.run(cmd, capture_output=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        raise RuntimeError("Chromium timeout")
    if p.returncode != 0 and not p.stdout:
        raise RuntimeError(p.stderr.decode("utf-8", "replace")[-300:])
    html = p.stdout.decode("utf-8", "replace")
    # The client ignores <script>, but stripping keeps the DOM small.
    html = re.sub(r"<script\b[^>]*>.*?</script>", "", html,
                  flags=re.S | re.I)
    html = re.sub(r"<script\b[^>]*/>", "", html, flags=re.I)
    return html.encode("utf-8")


def fetch_asset(url: str, timeout: int = 20):
    req = urllib.request.Request(url, headers={"User-Agent": "S2M/0.6"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.status, r.headers.get("Content-Type", "application/octet-stream"), r.read()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):
        sys.stderr.write("[s2m] %s\n" % (fmt % args))

    def _target(self):
        if self.path.startswith("http://") or self.path.startswith("https://"):
            return self.path
        host = self.headers.get("Host", "")
        if host:
            return "http://" + host + self.path
        return None

    def do_GET(self):
        target = self._target()
        if not target:
            self.send_error(400, "forward proxy needs an absolute URL")
            return
        if target.startswith("https://"):
            self.send_error(501, "HTTPS/CONNECT is not implemented")
            return
        try:
            if is_asset(target):
                status, ctype, body = fetch_asset(target)
            else:
                body = render_html(target)
                status, ctype = 200, "text/html; charset=utf-8"
        except Exception as e:
            self.send_error(502, "proxy error: %s" % e)
            return
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("X-S2M-Proxy", "chromium-dom")
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)

    def do_CONNECT(self):
        self.send_error(501, "CONNECT not implemented")


def selftest():
    import http.server
    import socketserver

    class Page(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def do_GET(self):
            body = (b"<html><body><div id=x>before</div>"
                    b"<script>document.getElementById('x').textContent='JS OK'</script>"
                    b"</body></html>")
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    origin = socketserver.TCPServer(("127.0.0.1", 0), Page)
    threading.Thread(target=origin.serve_forever, daemon=True).start()
    port = origin.server_address[1]
    prox = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=prox.serve_forever, daemon=True).start()
    pport = prox.server_address[1]
    proxy = urllib.request.ProxyHandler({
        "http": "http://127.0.0.1:%d" % pport
    })
    opener = urllib.request.build_opener(proxy)
    with opener.open("http://127.0.0.1:%d/" % port, timeout=40) as r:
        text = r.read().decode("utf-8", "replace")
    origin.shutdown()
    prox.shutdown()
    if "JS OK" not in text:
        print("selftest FAILED:", text[:200])
        return 1
    print("selftest OK: Chromium executed JS")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()
    if args.selftest:
        return selftest()
    srv = ThreadingHTTPServer(("0.0.0.0", args.port), Handler)
    print("S2M proxy on 0.0.0.0:%d (Chromium=%s)" % (args.port, CHROME))
    srv.serve_forever()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
