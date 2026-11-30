"""A local capture endpoint for error reports, for tests on this computer.

Usage: sentry_sink.py <port> <folder>

It listens on 127.0.0.1 only and answers each Sentry envelope with 200. It keeps one line for each event in
<folder>/events.jsonl: the message, the level, the fingerprint, the tags (the role, the release, the environment), the
names of the extras and the names of the attachments. A page of another origin may post to it (the headers for CORS
are in each answer). No report leaves this computer.

A test gives the game a DSN that points here, such as http://0123456789abcdef0123456789abcdef@127.0.0.1:<port>/1, and
reads the file when the run ends.
"""
import gzip
import json
import os
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer


def items_of(body):
    """The (header, payload) pairs of the items of an envelope body (bytes). The first line is the envelope header.
    An item has a header line, and a payload of the length in the header, or up to the end of the line."""
    items = []
    position = body.find(b"\n")
    if position < 0:
        return items
    position += 1
    while position < len(body):
        end = body.find(b"\n", position)
        if end < 0:
            break
        try:
            header = json.loads(body[position:end])
        except ValueError:
            break
        position = end + 1
        length = header.get("length") if isinstance(header, dict) else None
        if isinstance(length, int):
            payload = body[position:position + length]
            position += length + 1
        else:
            end = body.find(b"\n", position)
            end = len(body) if end < 0 else end
            payload = body[position:end]
            position = end + 1
        items.append((header, payload))
    return items


def event_line(payload):
    """The kept fields of one event payload (bytes), or None when it is not JSON"""
    try:
        event = json.loads(payload)
    except ValueError:
        return None
    if not isinstance(event, dict):
        return None
    extra = event.get("extra") or {}
    return {
        "message": event.get("message") or (event.get("logentry") or {}).get("formatted"),
        "level": event.get("level"),
        "fingerprint": event.get("fingerprint"),
        "tags": event.get("tags"),
        "release": event.get("release"),
        "environment": event.get("environment"),
        "extra": extra,
        "has_user": bool(event.get("user")),
        "platform": event.get("platform"),
    }


class Handler(BaseHTTPRequestHandler):
    folder = "."

    def cors(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Headers", "*")
        self.send_header("Access-Control-Allow-Methods", "POST, OPTIONS")

    def do_OPTIONS(self):
        self.send_response(200)
        self.cors()
        self.end_headers()

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        if self.headers.get("Content-Encoding") == "gzip":
            body = gzip.decompress(body)
        lines = []
        for header, payload in items_of(body):
            kind = header.get("type") if isinstance(header, dict) else None
            if kind == "event":
                line = event_line(payload)
                if line is not None:
                    line["type"] = "event"
                    lines.append(line)
            elif kind == "attachment":
                lines.append({"type": "attachment", "filename": header.get("filename"), "bytes": len(payload)})
            elif kind:
                lines.append({"type": kind})
        with open(os.path.join(self.folder, "events.jsonl"), "a", encoding="utf-8", newline="\n") as file:
            for line in lines:
                line["path"] = self.path.split("?", 1)[0]
                file.write(json.dumps(line) + "\n")
        self.send_response(200)
        self.cors()
        self.end_headers()
        self.wfile.write(b"{}")

    def log_message(self, *arguments):
        pass


def main():
    port, folder = int(sys.argv[1]), sys.argv[2]
    os.makedirs(folder, exist_ok=True)
    Handler.folder = folder
    print(f"sentry_sink: pid {os.getpid()} on 127.0.0.1:{port} for {folder}", flush=True)
    HTTPServer(("127.0.0.1", port), Handler).serve_forever()


if __name__ == "__main__":
    main()
