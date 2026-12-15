# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Serves the files of the game folder on 127.0.0.1 only, to the test pages of another local origin.

Usage: game-files-serve.py <game folder> <port>
- GET /list.json gives the files of the game folder (path and size).
- GET /game/<path> gives one file. A path out of the game folder gets 404.

The answers let a page of another origin read them (CORS and a cross-origin resource policy), so that a test page with
the headers of the site (web/scripts/serve.py) can copy the game data (firefox-copy/setup.html). The server writes its
process number first, so that the caller can stop it by that number.
"""

import http.server
import json
import os
import sys
import urllib.parse


class Handler(http.server.SimpleHTTPRequestHandler):
    game = ""

    def end_headers(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Cross-Origin-Resource-Policy", "cross-origin")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def translate_path(self, path):
        clean = urllib.parse.unquote(urllib.parse.urlsplit(path).path)
        if not clean.startswith("/game/"):
            return "/nonexistent"
        relative = os.path.normpath(clean[len("/game/") :])
        if relative.startswith("..") or os.path.isabs(relative):
            return "/nonexistent"
        return os.path.join(self.game, relative)

    def do_GET(self):
        if urllib.parse.urlsplit(self.path).path == "/list.json":
            files = []
            for base, _, names in os.walk(self.game):
                for name in names:
                    full = os.path.join(base, name)
                    files.append(
                        {"path": os.path.relpath(full, self.game).replace(os.sep, "/"), "size": os.path.getsize(full)}
                    )
            body = json.dumps(files).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        super().do_GET()

    def log_message(self, format, *args):
        pass


def main():
    Handler.game = os.path.abspath(sys.argv[1])
    port = int(sys.argv[2])
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler)
    print(f"game-files-serve: pid {os.getpid()} on http://127.0.0.1:{port} for {Handler.game}", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
