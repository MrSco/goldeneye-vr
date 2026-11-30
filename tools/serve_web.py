#!/usr/bin/env python3
"""Local development server for the GoldenEye VR Web/Emscripten build.

Serves build-web/ (or a given directory) with the Cross-Origin-Opener-Policy
and Cross-Origin-Embedder-Policy headers required for SharedArrayBuffer and
Emscripten pthreads.

Usage:
    python tools/serve_web.py [dir] [port]
    python tools/serve_web.py build-web 8080
"""
import http.server
import os
import socketserver
import sys


class CoopCoepHandler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".wasm": "application/wasm",
        ".js": "application/javascript",
        ".mjs": "application/javascript",
        ".data": "application/octet-stream",
    }

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()


def main():
    directory = sys.argv[1] if len(sys.argv) > 1 else "build-web"
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8080
    os.chdir(directory)
    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.TCPServer(("127.0.0.1", port), CoopCoepHandler) as httpd:
        print(f"Serving {os.getcwd()} at http://127.0.0.1:{port}/ (COOP+COEP enabled)", flush=True)
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
