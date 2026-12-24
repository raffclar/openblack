# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Unit tests of the web server of looks.py, with look files and media files that the test makes.

python -I test_looks.py
"""

import http.client
import io
import json
import os
import sys
import tempfile
import threading
import unittest
from http.server import ThreadingHTTPServer
from pathlib import Path
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import looks  # noqa: E402

VIDEO = bytes(range(256)) * 4


class ByteRange(unittest.TestCase):
    def test_the_whole_file(self):
        for header in (None, "", "bytes=-", "items=0-1", "bytes=5-2", "bytes=0-1,4-5"):
            self.assertIsNone(looks.byte_range(header, 100), header)

    def test_a_part(self):
        self.assertEqual(looks.byte_range("bytes=0-1", 100), (0, 1))
        self.assertEqual(looks.byte_range("bytes=90-", 100), (90, 99))
        self.assertEqual(looks.byte_range("bytes=90-500", 100), (90, 99))
        self.assertEqual(looks.byte_range("bytes=-10", 100), (90, 99))
        self.assertEqual(looks.byte_range("bytes=-500", 100), (0, 99))

    def test_no_such_bytes(self):
        for header, size in (("bytes=100-", 100), ("bytes=-0", 100), ("bytes=0-", 0), ("bytes=-5", 0)):
            self.assertEqual(looks.byte_range(header, size), (), header)


class LocalClient(unittest.TestCase):
    def test_addresses(self):
        for address in (
            "127.0.0.1",
            "192.168.1.20",
            "10.0.0.4",
            "::1",
            "fe80::1%eno1",
            "::ffff:192.168.1.20",
            "100.65.20.72",
            "fd7a:115c:a1e0::1",
        ):
            self.assertTrue(looks.is_local_client(address), address)
        for address in ("8.8.8.8", "100.128.0.1", "2606:4700::1111", "::ffff:8.8.8.8", "no address"):
            self.assertFalse(looks.is_local_client(address), address)


class Game(unittest.TestCase):
    def page_of(self, **fields):
        with tempfile.TemporaryDirectory() as folder:
            look = {"branch": "lane", "title": "A lane", **fields}
            (Path(folder) / "lane.json").write_text(json.dumps(look), encoding="utf-8")
            found, bad = looks.select_looks(Path(folder), [], False)
            return looks.build(found) if found else None, bad

    def test_the_card_shows_the_game(self):
        for fields in ({}, {"game": "base"}):
            self.assertIn("Game: Base game (BW)", self.page_of(**fields)[0])
        self.assertIn("Game: Creature Isle (CI)", self.page_of(game="creature-isle")[0])

    def test_an_unknown_game_is_a_bad_look_file(self):
        for name in ("CI", "creature_isle", ""):
            with mock.patch.object(sys, "stderr", io.StringIO()) as errors:
                page, bad = self.page_of(game=name)
            self.assertIsNone(page)
            self.assertEqual(len(bad), 1)
            self.assertIn("unknown game", errors.getvalue())


class Server(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.video = self.folder / "before & after #1.mp4"
        self.video.write_bytes(VIDEO)
        self.answered = self.folder / "answered.mp4"
        self.answered.write_bytes(VIDEO)
        self.secret = self.folder / "secret.txt"
        self.secret.write_text("secret")
        self.write_look("waits", [self.video, self.secret, self.folder / "gone.mp4"])
        self.write_look("answered", [self.answered], status="approved")

        handler = looks.make_handler(self.folder, [], False)
        self.enterContext(mock.patch.object(handler, "log_message", lambda *_: None))
        server = ThreadingHTTPServer(("127.0.0.1", 0), handler)
        self.addCleanup(server.server_close)
        self.port = server.server_address[1]
        thread = threading.Thread(target=server.serve_forever)
        thread.start()
        self.addCleanup(thread.join)
        self.addCleanup(server.shutdown)

    def write_look(self, branch, media, status="waiting"):
        look = {"branch": branch, "title": branch, "status": status, "media": [{"path": str(m)} for m in media]}
        (self.folder / f"{branch}.json").write_text(json.dumps(look), encoding="utf-8")

    def ask(self, path, method="GET", **headers):
        connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        self.addCleanup(connection.close)
        connection.request(method, path, headers=headers)
        response = connection.getresponse()
        return response, response.read()

    def test_the_page_has_addresses_of_the_server_and_no_file_links(self):
        response, page = self.ask("/")
        self.assertEqual(response.status, 200)
        self.assertIn(looks.served_url(self.video).encode(), page)
        self.assertNotIn(b"file://", page)
        self.assertNotIn(b'id="answered"', page)

    def test_a_new_look_shows_with_no_new_start(self):
        self.write_look("later", [])
        self.assertIn(b'id="later"', self.ask("/")[1])

    def test_a_video_whole_and_in_parts(self):
        url = looks.served_url(self.video)
        response, data = self.ask(url)
        self.assertEqual((response.status, data), (200, VIDEO))
        self.assertEqual(response.getheader("Content-Type"), "video/mp4")
        response, data = self.ask(url, Range="bytes=0-1")
        self.assertEqual((response.status, data), (206, VIDEO[:2]))
        self.assertEqual(response.getheader("Content-Range"), f"bytes 0-1/{len(VIDEO)}")
        self.assertEqual(self.ask(url, Range="bytes=5000-")[0].status, 416)
        response, data = self.ask(url, method="HEAD")
        self.assertEqual((response.getheader("Content-Length"), data), (str(len(VIDEO)), b""))

    def test_no_other_file(self):
        for path in (self.secret, self.answered, self.folder / "gone.mp4", self.folder / "waits.json", "/etc/passwd"):
            self.assertEqual(self.ask(looks.served_url(path))[0].status, 404, path)
        for url in ("/etc/passwd", "/media/", "/media/../waits.json", "/waits.json", "//etc/passwd"):
            self.assertEqual(self.ask(url)[0].status, 404, url)

    def test_an_address_from_outside_gets_nothing(self):
        with mock.patch.object(looks, "is_local_client", return_value=False):
            self.assertEqual(self.ask("/")[0].status, 403)

    def test_no_other_method(self):
        self.assertEqual(self.ask("/", method="POST")[0].status, 501)


if __name__ == "__main__":
    unittest.main()
