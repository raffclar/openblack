"""A local capture endpoint for error reports, for tests on this computer.

Usage: sentry_sink.py <port> <folder>

It listens on 127.0.0.1 only and answers each Sentry envelope with 200. It keeps one line for each event in
<folder>/events.jsonl: the message, the level, the fingerprint, the tags (the role, the release, the environment), the
names of the extras and the names of the attachments. It also keeps one line for each minidump that crashpad_handler
sends after a crash (a multipart form, often gzip and in chunks): the names and sizes of the parts, and whether the
minidump starts with the minidump signature. A page of another origin may post to it (the headers for CORS are in each
answer). No report leaves this computer.

A test gives the game a DSN that points here, such as http://0123456789abcdef0123456789abcdef@127.0.0.1:<port>/1, and
reads the file when the run ends.
"""

import gzip
import json
import os
import re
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
            payload = body[position : position + length]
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


MINIDUMP_SIGNATURE = b"MDMP"
MINIDUMP_PART = "upload_file_minidump"


def read_chunked(stream):
    """The body of a request in chunks (Transfer-Encoding: chunked) from a file object. Each chunk has its size in hex
    on a line, then the bytes and a line end. A chunk of size 0 ends the body."""
    body = bytearray()
    while True:
        line = stream.readline()
        if not line:
            break
        size = int(line.split(b";", 1)[0].strip() or b"0", 16)
        if size == 0:
            # The trailer lines end at an empty line
            line = stream.readline()
            while line.strip():
                line = stream.readline()
            break
        body += stream.read(size)
        stream.readline()
    return bytes(body)


def boundary_of(content_type):
    """The boundary of a multipart form from its Content-Type, or None when the type is not multipart/form-data"""
    if not content_type or not content_type.lower().startswith("multipart/form-data"):
        return None
    match = re.search(r'boundary="?([^";]+)"?', content_type)
    return match.group(1) if match else None


def multipart_parts(body, boundary):
    """The (headers, payload) pairs of the parts of a multipart form (bytes). The names of the headers are in lower
    case. The text after the last boundary is not a part."""
    parts = []
    line_end = b"\r\n"
    delimiter = b"--" + boundary.encode()
    for piece in body.split(delimiter)[1:]:
        if piece.startswith(b"--"):
            break
        piece = piece[len(line_end) :] if piece.startswith(line_end) else piece
        head, separator, payload = piece.partition(line_end + line_end)
        if not separator:
            continue
        if payload.endswith(line_end):
            payload = payload[: -len(line_end)]
        headers = {}
        for line in head.split(line_end):
            name, colon, value = line.decode("utf-8", "replace").partition(":")
            if colon:
                headers[name.strip().lower()] = value.strip()
        parts.append((headers, payload))
    return parts


def disposition_of(headers):
    """The name and the file name of a part from its Content-Disposition header"""
    text = headers.get("content-disposition", "")
    name = re.search(r'(?:^|;)\s*name="([^"]*)"', text)
    filename = re.search(r'(?:^|;)\s*filename="([^"]*)"', text)
    return (name.group(1) if name else None), (filename.group(1) if filename else None)


def minidump_line(parts):
    """The kept fields of a minidump upload: the name, file name and size of each part, the size of the minidump and
    whether it starts with the minidump signature. None when the form has no minidump part."""
    kept = []
    minidump = None
    for headers, payload in parts:
        name, filename = disposition_of(headers)
        kept.append({"name": name, "filename": filename, "bytes": len(payload)})
        if name == MINIDUMP_PART:
            minidump = payload
    if minidump is None:
        return None
    return {
        "type": "minidump",
        "parts": kept,
        "minidump_bytes": len(minidump),
        "minidump_signature": minidump.startswith(MINIDUMP_SIGNATURE),
    }


def lines_of(body, content_type):
    """The lines to keep for one request body (bytes, with no gzip): a minidump line for a multipart form, or the lines
    of the items of an envelope"""
    boundary = boundary_of(content_type)
    if boundary is not None:
        line = minidump_line(multipart_parts(body, boundary))
        return [line] if line is not None else [{"type": "form"}]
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
    return lines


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
        if "chunked" in (self.headers.get("Transfer-Encoding") or "").lower():
            body = read_chunked(self.rfile)
        else:
            body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        if self.headers.get("Content-Encoding") == "gzip":
            body = gzip.decompress(body)
        lines = lines_of(body, self.headers.get("Content-Type"))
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
