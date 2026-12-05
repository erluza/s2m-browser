#!/usr/bin/env python3
"""Echo server for the host POST check.

Usage:
    python3 tests/post_echo.py [--port 8002]

GET  /...          -> "GET"
POST /cgi-bin/...  -> "POST:<body>"
"""

import argparse
import http.server
import socketserver


class Handler(http.server.BaseHTTPRequestHandler):
    def _reply(self, body: bytes) -> None:
        msg = b"<html><body><p>" + body + b"</p></body></html>"
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(msg)))
        self.end_headers()
        self.wfile.write(msg)

    def do_GET(self) -> None:
        self._reply(b"GET")

    def do_POST(self) -> None:
        length = int(self.headers.get("Content-Length", "0"))
        self._reply(b"POST:" + self.rfile.read(length))

    def log_message(self, *args) -> None:
        pass


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8002)
    args = ap.parse_args()
    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.TCPServer(("127.0.0.1", args.port), Handler) as srv:
        print(f"post echo on http://127.0.0.1:{args.port}")
        srv.serve_forever()


if __name__ == "__main__":
    main()
