"""Build the "Looks waiting on you" review page for openblack visual changes.

Each visual lane writes one look file, <looks>/<branch>.json. The looks folder is paths.looks in
.claude/openblack.local.json (or OB_LOOKS):

{
  "branch": "creature-dispenser-vials",
  "game": "base",
  "title": "Creature dispenser vials",
  "meta": "d6d64aa3c · vanilla-bugs row 26 (Kept) · no deviations",
  "summary": "What vanilla does and what changed, in plain English.",
  "bullets": ["optional", "extra points"],
  "check": "What the user should look for.",
  "deviations": ["optional: row 47 PENDING - text the user must sign off"],
  "media": [
    {"path": "<screenshots>/.../x.gif", "caption": "Before | after | vanilla"}
  ],
  "grid": false,
  "status": "waiting"
}

"game" is the id of the game, "base" or "creature-isle" (.claude/obconfig.py). A file with no game is of the base game.
An unknown game is a bad look file: the page leaves the look out, prints its name and gives exit code 2.

Media may be .gif/.png/.jpg (img) or .mp4/.webm (looping video). status is "waiting" until the user answers, then
"approved" or "rejected" (with "answer": "the user's words").

Usage:
  python looks.py                      # every waiting look -> page, opened in the browser
  python looks.py BRANCH [BRANCH...]   # just these lanes
  python looks.py --all                # include answered ones
  python looks.py --out PATH --no-open
  python looks.py --serve              # a web server on the local network, for another computer
  python looks.py --serve --port 8790 --bind 192.168.0.10 BRANCH

--serve makes the page again for each request, so a reload shows the looks of that moment. The server gives only the
page and the media files that the looks on the page name. It answers only computers of the local network.
"""

import argparse
import html
import ipaddress
import json
import mimetypes
import os
import re
import shutil
import socket
import subprocess
import sys
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit


def _openblack_config(dotted: str, default: str = "") -> str:
    """One value of the developer's openblack skill settings (.claude/openblack.local.json), or the default."""
    reader = Path(__file__).resolve().parents[2] / "obconfig.py"
    try:
        out = subprocess.run([sys.executable, str(reader), "get", dotted], capture_output=True, text=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return default
    return out.stdout.strip() or default


def game_names() -> dict[str, str]:
    """The text of each game on a card, by the id of the game."""
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    import obconfig

    games = json.loads(obconfig.EXAMPLE.read_text(encoding="utf-8"))["games"]
    return {name: f"{game['name']} ({game['label']})" for name, game in games.items()}


GAMES = game_names()
BASE_GAME = "base"

LOOKS = Path(os.environ.get("OB_LOOKS") or _openblack_config("paths.looks", "looks"))
DEFAULT_OUT = LOOKS / "looks.html"
VIDEO = {".mp4", ".webm"}
MEDIA = VIDEO | {".gif", ".png", ".jpg", ".jpeg"}
DEFAULT_PORT = 8790

STYLE = """
:root { --bg:#f6f5f2; --card:#fff; --fg:#1d1d1b; --muted:#666; --line:#ddd; --accent:#8a5a00; --warn:#b3261e; }
@media (prefers-color-scheme: dark) { :root { --bg:#151514; --card:#1f1f1d; --fg:#ecebe6; --muted:#a3a29c; --line:#333; --accent:#e0b04a; --warn:#f2867c; } }
body { background:var(--bg); color:var(--fg); font:15px/1.5 system-ui, sans-serif; margin:0; padding:24px 16px 64px; }
main { max-width:1200px; margin:0 auto; }
h1 { font-size:22px; margin:0 0 4px; }
.lede { color:var(--muted); margin:0 0 24px; }
nav a { color:var(--accent); margin-right:14px; }
section { background:var(--card); border:1px solid var(--line); border-radius:8px; padding:18px 20px; margin:20px 0; }
h2 { font-size:18px; margin:0 0 2px; }
.meta { color:var(--muted); font-size:13px; margin-bottom:10px; }
ul { margin:6px 0 10px; padding-left:20px; }
.check { border-left:3px solid var(--accent); padding:4px 10px; margin:10px 0; }
.dev { border-left:3px solid var(--warn); padding:4px 10px; margin:10px 0; }
.answer { color:var(--muted); font-style:italic; }
figure { margin:12px 0; }
figure img, figure video { max-width:100%; border:1px solid var(--line); border-radius:4px; display:block; }
figcaption { color:var(--muted); font-size:13px; margin-top:4px; word-break:break-all; }
.grid { display:grid; grid-template-columns:repeat(auto-fit, minmax(420px, 1fr)); gap:12px; }
@media (max-width:480px) { .grid { grid-template-columns:1fr; } }
"""


def esc(text):
    return html.escape(str(text))


def file_url(path):
    return Path(path).resolve().as_uri()


def size_note(path):
    try:
        mb = os.path.getsize(path) / 1e6
    except OSError:
        return " (MISSING)"
    return f" ({mb:.0f} MB)" if mb >= 15 else ""


def served_url(path):
    """The address of a media file on the server. The path in it is only a key: the server looks it up in the looks."""
    return "/media/" + quote(str(path), safe="")


def media_html(item, media_url=file_url):
    path = item["path"]
    caption = esc(item.get("caption", Path(path).name)) + size_note(path)
    url = esc(media_url(path))
    if Path(path).suffix.lower() in VIDEO:
        body = f'<video src="{url}" autoplay loop muted playsinline controls></video>'
    else:
        body = f'<img loading="lazy" src="{url}">'
    return f"<figure>{body}<figcaption>{caption}</figcaption></figure>"


def section_html(index, look, media_url=file_url):
    anchor = esc(look["branch"])
    parts = [f'<section id="{anchor}">', f"<h2>{index}. {esc(look['title'])}</h2>"]
    parts.append(
        f'<div class="meta">Game: {esc(GAMES[look.get("game", BASE_GAME)])} · Branch {esc(look["branch"])}'
        + (f" · {esc(look['meta'])}" if look.get("meta") else "")
        + "</div>"
    )
    if look.get("summary"):
        parts.append(f"<p>{esc(look['summary'])}</p>")
    if look.get("bullets"):
        parts.append("<ul>" + "".join(f"<li>{esc(b)}</li>" for b in look["bullets"]) + "</ul>")
    for dev in look.get("deviations", []):
        parts.append(f'<div class="dev">Deviation for your sign-off: {esc(dev)}</div>')
    if look.get("check"):
        parts.append(f'<div class="check">Check: {esc(look["check"])}</div>')
    if look.get("status", "waiting") != "waiting":
        parts.append(f'<p class="answer">{esc(look["status"])}: {esc(look.get("answer", ""))}</p>')
    media = "".join(media_html(m, media_url) for m in look.get("media", []))
    parts.append(f'<div class="grid">{media}</div>' if look.get("grid") else media)
    parts.append("</section>")
    return "\n".join(parts)


def build(looks, media_url=file_url):
    nav = "".join(f'<a href="#{esc(l["branch"])}">{i} {esc(l["title"])}</a>' for i, l in enumerate(looks, 1))
    sections = "\n".join(section_html(i, l, media_url) for i, l in enumerate(looks, 1))
    count = len(looks)
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Looks Waiting</title>
<style>{STYLE}</style>
</head>
<body>
<main>
<h1>Looks waiting on you</h1>
<p class="lede">{count} lane{'s' if count != 1 else ''} held until you've seen them move. Reply with approve / reject (and why) per lane. Large GIFs may take a moment to load.</p>
<nav>{nav}</nav>
{sections}
</main>
</body>
</html>
"""


def build_empty():
    """Builds the page for the case when no look waits, so an old page never stays."""
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Looks Waiting</title>
<style>{STYLE}</style>
</head>
<body>
<main>
<h1>Looks waiting on you</h1>
<p class="lede">No looks waiting.</p>
</main>
</body>
</html>
"""


def load_look(path):
    """Reads one look file. A bad file prints a message naming it and gives None, so the page still builds."""
    try:
        look = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        print(f"BAD look file, skipped: {path}: {type(error).__name__}: {error}", file=sys.stderr)
        return None
    if not isinstance(look, dict):
        print(f"BAD look file, skipped: {path}: the top level is not an object", file=sys.stderr)
        return None
    if look.get("game", BASE_GAME) not in GAMES:
        print(f"BAD look file, skipped: {path}: unknown game {look['game']!r}: use {', '.join(GAMES)}", file=sys.stderr)
        return None
    return look


def select_looks(looks_dir, branches, every):
    """The looks of the page, and the look files that do not read."""
    files = [looks_dir / f"{b}.json" for b in branches] if branches else sorted(looks_dir.glob("*.json"))
    looks = []
    bad = []
    for f in files:
        look = load_look(f)
        if look is None:
            bad.append(f)
        elif branches or every or look.get("status", "waiting") == "waiting":
            looks.append(look)
    return looks, bad


def served_media(looks):
    """The media files that the server may give: the pictures and videos that the looks on the page name."""
    paths = {str(m["path"]) for look in looks for m in look.get("media", [])}
    return {path for path in paths if Path(path).suffix.lower() in MEDIA}


def byte_range(header, size):
    """The first and the last byte that a Range header asks for.

    None means the whole file: no header, or one that this server does not know. An empty tuple means that the file has
    no such bytes. Safari plays a video only from a server that answers these requests.
    """
    match = re.fullmatch(r"bytes=(\d*)-(\d*)", (header or "").strip())
    if match is None or match.groups() == ("", ""):
        return None
    first, last = match.groups()
    if first == "":
        start, end = max(size - int(last), 0), size - 1
        return (start, end) if int(last) > 0 and size > 0 else ()
    start = int(first)
    if last != "" and int(last) < start:
        return None
    end = min(int(last), size - 1) if last != "" else size - 1
    return (start, end) if start < size else ()


# Tailscale gives each device an address in these networks. Python does not count them as private.
TAILSCALE_NETWORKS = (ipaddress.ip_network("100.64.0.0/10"), ipaddress.ip_network("fd7a:115c:a1e0::/48"))


def is_local_client(address):
    """Whether the address is of this computer, of a private network or of the Tailscale network."""
    try:
        ip = ipaddress.ip_address(address.split("%")[0])
    except ValueError:
        return False
    ip = getattr(ip, "ipv4_mapped", None) or ip
    in_tailscale = any(ip in network for network in TAILSCALE_NETWORKS if network.version == ip.version)
    return ip.is_loopback or ip.is_private or ip.is_link_local or in_tailscale


def lan_address():
    """The address of this computer on the local network. The socket sends nothing: it only picks the network card."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect(("192.0.2.1", 9))
            return probe.getsockname()[0]
        except OSError:
            return "127.0.0.1"


def make_handler(looks_dir, branches, every):
    """The request handler for one choice of looks."""

    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"
        server_version = "openblack-looks"
        sys_version = ""

        def do_GET(self):
            self.answer(body=True)

        def do_HEAD(self):
            self.answer(body=False)

        def answer(self, body):
            if not is_local_client(self.client_address[0]):
                self.send_error(403)
                return
            path = urlsplit(self.path).path
            looks, _ = select_looks(looks_dir, branches, every)
            if path in ("/", "/looks.html"):
                page = build(looks, served_url) if looks else build_empty()
                self.give_page(page.encode("utf-8"), body)
                return
            media = unquote(path.removeprefix("/media/")) if path.startswith("/media/") else None
            if media is None or media not in served_media(looks):
                self.send_error(404)
                return
            self.give_file(media, body)

        def give_page(self, page, body):
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(page)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            if body:
                self.wfile.write(page)

        def give_file(self, path, body):
            try:
                file = open(path, "rb")
            except OSError:
                self.send_error(404)
                return
            with file:
                size = os.fstat(file.fileno()).st_size
                part = byte_range(self.headers.get("Range"), size)
                if part == ():
                    self.send_response(416)
                    self.send_header("Content-Range", f"bytes */{size}")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                start, end = part or (0, size - 1)
                self.send_response(206 if part else 200)
                self.send_header("Content-Type", mimetypes.guess_type(path)[0] or "application/octet-stream")
                self.send_header("Content-Length", str(end - start + 1))
                self.send_header("Accept-Ranges", "bytes")
                self.send_header("Cache-Control", "no-cache")
                if part:
                    self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
                self.end_headers()
                if body:
                    self.send_bytes(file, start, end - start + 1)

        def send_bytes(self, file, start, count):
            file.seek(start)
            try:
                while count > 0 and (block := file.read(min(count, shutil.COPY_BUFSIZE))):
                    self.wfile.write(block)
                    count -= len(block)
            except (BrokenPipeError, ConnectionResetError):
                # A browser stops a video request when it has the part that it needs
                self.close_connection = True

    return Handler


def serve(looks_dir, branches, every, bind, port):
    """Runs the server until Ctrl+C or a stop of the process."""
    server = ThreadingHTTPServer((bind, port), make_handler(looks_dir, branches, every))
    server.daemon_threads = True
    print(f"Looks on http://{bind}:{server.server_address[1]}/ (Ctrl+C stops the server)", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("branches", nargs="*")
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--no-open", action="store_true")
    parser.add_argument("--looks-dir", default=str(LOOKS), help="folder of look files (default: the shared folder)")
    parser.add_argument("--serve", action="store_true", help="give the page to the local network, and open no browser")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT, help=f"port of --serve (default: {DEFAULT_PORT})")
    parser.add_argument("--bind", help="address of --serve (default: this computer's address on the local network)")
    args = parser.parse_args()

    looks_dir = Path(args.looks_dir)
    looks, bad = select_looks(looks_dir, args.branches, args.all)
    missing = [m["path"] for l in looks for m in l.get("media", []) if not os.path.exists(m["path"])]
    for path in missing:
        print(f"MISSING media: {path}", file=sys.stderr)
    if args.serve:
        serve(looks_dir, args.branches, args.all, args.bind or lan_address(), args.port)
        return 0
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(build(looks) if looks else build_empty(), encoding="utf-8")
    print(f"{out} ({len(looks)} looks)")
    if not args.no_open:
        webbrowser.open(out.resolve().as_uri())
    return 2 if missing or bad else 0


if __name__ == "__main__":
    sys.exit(main())
