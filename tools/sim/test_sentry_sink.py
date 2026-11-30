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
    parts = [json.dumps({"event_id": "1"}).encode(),
             json.dumps({"type": "event", "length": len(payload)}).encode(), payload]
    if with_attachment:
        log = b"line one\nline two"
        parts += [json.dumps({"type": "attachment", "length": len(log), "filename": "openblack.log"}).encode(), log]
    return b"\n".join(parts) + b"\n"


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
                event = {"message": "Desync: Animal", "level": "error", "fingerprint": ["desync", "Animal"],
                         "tags": {"role": "client"}, "platform": "javascript"}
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


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class Summary(unittest.TestCase):
    def test_splits_the_events_of_the_browser_from_the_others(self):
        lines = [
            {"type": "event", "message": "Desync: Animal", "platform": "javascript", "tags": {"role": "client"},
             "fingerprint": ["desync", "Animal"]},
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
