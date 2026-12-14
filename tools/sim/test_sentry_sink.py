#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the local capture endpoint for error reports and of the summary that net_check makes from it"""

import gzip
import http.client
import io
import json
import os
import sys
import tempfile
import threading
import unittest
import urllib.request
from http.server import HTTPServer

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import sentry_sink  # noqa: E402

try:
    import net_check  # noqa: E402
except ModuleNotFoundError:
    # net_check needs the cryptography package for the test tickets; the tests of its helpers wait for it
    net_check = None


def envelope(event, with_attachment=False):
    """The bytes of an envelope with one event and, as the game sends, an attachment with its length"""
    payload = json.dumps(event).encode()
    parts = [
        json.dumps({"event_id": "1"}).encode(),
        json.dumps({"type": "event", "length": len(payload)}).encode(),
        payload,
    ]
    if with_attachment:
        log = b"line one\nline two"
        parts += [json.dumps({"type": "attachment", "length": len(log), "filename": "openblack.log"}).encode(), log]
    return b"\n".join(parts) + b"\n"


BOUNDARY = "---MultipartBoundary-0123456789abcdef---"


def minidump_form(with_minidump=True):
    """The bytes of a multipart form as crashpad_handler sends it: the fields, the event of Sentry and the minidump"""
    parts = [
        (b'Content-Disposition: form-data; name="guid"', b"0123"),
        (
            b'Content-Disposition: form-data; name="__sentry-event"; filename="__sentry-event"\r\n'
            b"Content-Type: application/octet-stream",
            b"\x81\xa5level\xa5fatal",
        ),
    ]
    if with_minidump:
        parts.append(
            (
                b'Content-Disposition: form-data; name="upload_file_minidump"; filename="a.dmp"\r\n'
                b"Content-Type: application/octet-stream",
                b"MDMP\x93\xa7\x00\x00\r\nmore",
            )
        )
    body = b""
    for head, payload in parts:
        body += b"--" + BOUNDARY.encode() + b"\r\n" + head + b"\r\n\r\n" + payload + b"\r\n"
    return body + b"--" + BOUNDARY.encode() + b"--\r\n"


def chunks_of(body, size=7):
    """The body in chunks of the size, as Transfer-Encoding: chunked sends it"""
    out = b""
    for start in range(0, len(body), size):
        piece = body[start : start + size]
        out += f"{len(piece):x}".encode() + b"\r\n" + piece + b"\r\n"
    return out + b"0\r\n\r\n"


class Items(unittest.TestCase):
    def test_reads_the_event_and_the_attachment(self):
        items = sentry_sink.items_of(envelope({"message": "Desync: Animal"}, with_attachment=True))
        self.assertEqual([header["type"] for header, _ in items], ["event", "attachment"])
        self.assertEqual(items[1][1], b"line one\nline two")

    def test_reads_an_item_with_no_length(self):
        body = b'{"a":1}\n{"type":"event"}\n{"message":"m"}\n'
        items = sentry_sink.items_of(body)
        self.assertEqual(sentry_sink.event_line(items[0][1])["message"], "m")

    def test_a_broken_envelope_gives_no_items(self):
        self.assertEqual(sentry_sink.items_of(b"no newline"), [])
        self.assertIsNone(sentry_sink.event_line(b"not json"))


class Endpoint(unittest.TestCase):
    def test_keeps_an_event_and_answers_for_cors(self):
        with tempfile.TemporaryDirectory() as folder:
            sentry_sink.Handler.folder = folder
            server = HTTPServer(("127.0.0.1", 0), sentry_sink.Handler)
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                url = f"http://127.0.0.1:{server.server_port}/api/1/envelope/?sentry_key=k"
                event = {
                    "message": "Desync: Animal",
                    "level": "error",
                    "fingerprint": ["desync", "Animal"],
                    "tags": {"role": "client"},
                    "platform": "javascript",
                }
                request = urllib.request.Request(url, data=envelope(event, True), method="POST")
                with urllib.request.urlopen(request) as answer:
                    self.assertEqual(answer.headers["Access-Control-Allow-Origin"], "*")
                with open(os.path.join(folder, "events.jsonl"), encoding="utf-8") as file:
                    lines = [json.loads(text) for text in file]
            finally:
                server.shutdown()
                server.server_close()
        self.assertEqual([line["type"] for line in lines], ["event", "attachment"])
        self.assertEqual(lines[0]["fingerprint"], ["desync", "Animal"])
        self.assertEqual(lines[1]["filename"], "openblack.log")
        self.assertEqual(lines[0]["path"], "/api/1/envelope/")


class Minidump(unittest.TestCase):
    def test_reads_a_body_in_chunks(self):
        body = b"a body of more than one chunk"
        stream = io.BytesIO(chunks_of(body) + b"next")
        self.assertEqual(sentry_sink.read_chunked(stream), body)
        self.assertEqual(stream.read(), b"next")

    def test_reads_the_boundary_with_or_without_quotes(self):
        self.assertEqual(sentry_sink.boundary_of(f"multipart/form-data; boundary={BOUNDARY}"), BOUNDARY)
        self.assertEqual(sentry_sink.boundary_of('multipart/form-data; boundary="b1"'), "b1")
        self.assertIsNone(sentry_sink.boundary_of("application/x-sentry-envelope"))
        self.assertIsNone(sentry_sink.boundary_of(None))

    def test_keeps_the_parts_and_the_minidump(self):
        parts = sentry_sink.multipart_parts(minidump_form(), BOUNDARY)
        self.assertEqual(len(parts), 3)
        self.assertEqual(parts[2][1], b"MDMP\x93\xa7\x00\x00\r\nmore")
        line = sentry_sink.minidump_line(parts)
        self.assertEqual(line["type"], "minidump")
        self.assertTrue(line["minidump_signature"])
        self.assertEqual(line["minidump_bytes"], 14)
        self.assertEqual([part["name"] for part in line["parts"]], ["guid", "__sentry-event", "upload_file_minidump"])
        self.assertEqual(line["parts"][1]["filename"], "__sentry-event")

    def test_a_form_with_no_minidump_gives_a_form_line(self):
        lines = sentry_sink.lines_of(minidump_form(with_minidump=False), f"multipart/form-data; boundary={BOUNDARY}")
        self.assertEqual(lines, [{"type": "form"}])

    def test_keeps_a_minidump_sent_in_chunks_with_gzip(self):
        with tempfile.TemporaryDirectory() as folder:
            sentry_sink.Handler.folder = folder
            server = HTTPServer(("127.0.0.1", 0), sentry_sink.Handler)
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                connection = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=10)
                connection.putrequest("POST", "/api/1/minidump/?sentry_key=k")
                connection.putheader("Content-Type", f"multipart/form-data; boundary={BOUNDARY}")
                connection.putheader("Content-Encoding", "gzip")
                connection.putheader("Transfer-Encoding", "chunked")
                connection.endheaders()
                connection.send(chunks_of(gzip.compress(minidump_form()), size=16))
                self.assertEqual(connection.getresponse().status, 200)
                connection.close()
                with open(os.path.join(folder, "events.jsonl"), encoding="utf-8") as file:
                    lines = [json.loads(text) for text in file]
            finally:
                server.shutdown()
                server.server_close()
        self.assertEqual(len(lines), 1)
        self.assertEqual(lines[0]["type"], "minidump")
        self.assertTrue(lines[0]["minidump_signature"])
        self.assertEqual(lines[0]["path"], "/api/1/minidump/")


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class Summary(unittest.TestCase):
    def test_splits_the_events_of_the_browser_from_the_others(self):
        lines = [
            {
                "type": "event",
                "message": "Desync: Animal",
                "platform": "javascript",
                "tags": {"role": "client"},
                "fingerprint": ["desync", "Animal"],
            },
            {"type": "attachment", "filename": "openblack.log"},
            {"type": "event", "message": "Desync: Animal", "platform": "native", "tags": [["role", "server"]]},
        ]
        result = net_check.sentry_summary(lines)
        self.assertEqual(len(result["web"]), 1)
        self.assertEqual(result["web"][0]["role"], "client")
        self.assertEqual(result["other"][0]["role"], "server")
        self.assertEqual(result["attachments"], 1)

    def test_no_file_gives_no_events(self):
        self.assertEqual(net_check.sentry_events_in(os.path.join(tempfile.gettempdir(), "no-such-events.jsonl")), [])

    def test_the_dsn_points_to_this_computer(self):
        self.assertEqual(net_check.sentry_sink_dsn(18432), f"http://{net_check.SENTRY_SINK_KEY}@127.0.0.1:18432/1")

    def test_the_profile_turns_the_reports_on(self):
        with tempfile.TemporaryDirectory() as folder:
            net_check.write_reports_on_profile(folder)
            with open(os.path.join(folder, "Profiles.txt"), encoding="utf-8") as file:
                self.assertIn("setting\tPlayer\tcrash_reports\t1", file.read())


if __name__ == "__main__":
    unittest.main()
