"""Hermetic operation-ID tests; no network or credentials."""

import json
import re
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from multiplayer import MultiplayerClient as Client, generate_operation_id, OPERATION_ID_LENGTH  # noqa: E402
from multiplayer.operations import resolve_operation_id  # noqa: E402

OPERATION_ID_RE = re.compile(r"^[A-Za-z0-9_-]{8,64}$")


class FakeResponse:
    def __init__(self, payload):
        self.text = json.dumps(payload)


class FakeSession:
    def __init__(self, payload=None):
        self.payload = payload if payload is not None else {"success": True}
        self.calls = []

    def request(self, method, url, json=None, headers=None, timeout=None):
        self.calls.append({"method": method, "url": url, "json": json, "headers": headers, "timeout": timeout})
        return FakeResponse(self.payload)

    def close(self):
        pass


class GenerateOperationIdTest(unittest.TestCase):
    def test_format_and_uniqueness(self):
        ids = set()
        for _ in range(500):
            op = generate_operation_id()
            self.assertEqual(len(op), OPERATION_ID_LENGTH)
            self.assertEqual(len(op), 48)
            self.assertRegex(op, r"^[A-Za-z0-9_-]{48}$")
            ids.add(op)
        self.assertEqual(len(ids), 500)

    def test_resolve_prefers_explicit(self):
        self.assertEqual(resolve_operation_id("stable-caller-id"), "stable-caller-id")
        self.assertRegex(resolve_operation_id(None), r"^[A-Za-z0-9_-]{48}$")


class OperationIdWireShapeTest(unittest.TestCase):
    def setUp(self):
        self.session = FakeSession()
        self.client = Client("KEY", session=self.session)

    def last_body(self):
        return self.session.calls[-1]["json"]

    def assert_valid_operation_id(self, body):
        self.assertIn("operation_id", body)
        self.assertRegex(body["operation_id"], OPERATION_ID_RE)

    def test_register_sends_generated_operation_id(self):
        self.client.players.register("Alice", {"level": 1})
        self.assert_valid_operation_id(self.last_body())

    def test_register_steam_sends_operation_id(self):
        self.client.players.register_steam("ticket")
        self.assert_valid_operation_id(self.last_body())

    def test_register_google_sends_operation_id(self):
        self.client.players.register_google("code")
        self.assert_valid_operation_id(self.last_body())

    def test_explicit_operation_id_passes_through(self):
        self.client.players.register("Alice", operation_id="caller-stable-registration-id-0001")
        self.assertEqual(self.last_body()["operation_id"], "caller-stable-registration-id-0001")

    def test_room_create_and_join_send_operation_id(self):
        self.client.rooms.create("PT", "Lobby")
        self.assert_valid_operation_id(self.last_body())
        self.client.rooms.join("PT", "42")
        body = self.last_body()
        self.assert_valid_operation_id(body)
        self.assertNotIn("password", body)  # None values are stripped from the wire body

    def test_actions_and_updates_send_operation_id(self):
        self.client.actions.submit("PT", "trade", {"item": 1})
        self.assert_valid_operation_id(self.last_body())
        self.client.actions.complete("PT", "act-1")
        self.assert_valid_operation_id(self.last_body())
        self.client.updates.send("PT", "pos", {"x": 1})
        self.assert_valid_operation_id(self.last_body())

    def test_matchmaking_lifecycle_sends_operation_id(self):
        self.client.matchmaking.create("PT", "Lobby")
        self.assert_valid_operation_id(self.last_body())
        self.client.matchmaking_requests.create("PT", "Lobby", join_by_requests=True)
        self.assert_valid_operation_id(self.last_body())
        self.client.matchmaking.join("PT", "mm-1")
        self.assert_valid_operation_id(self.last_body())
        self.client.matchmaking.start("PT")
        body = self.last_body()
        self.assertIsNotNone(body)
        self.assert_valid_operation_id(body)

    def test_matchmaking_requests_send_operation_id(self):
        self.client.matchmaking_requests.request_to_join("PT", "mm-1")
        self.assert_valid_operation_id(self.last_body())
        from multiplayer.core.matchmaking.requests.enums import MatchmakingRequestAction
        self.client.matchmaking_requests.respond("PT", "req-1", MatchmakingRequestAction.APPROVE)
        self.assert_valid_operation_id(self.last_body())

    def test_realtime_token_claim_sends_operation_id(self):
        from multiplayer.module.realtime.realtime import get_token
        get_token(self.client, "PT")
        body = self.last_body()
        self.assertIsNotNone(body)
        self.assert_valid_operation_id(body)

    def test_distinct_calls_generate_distinct_ids(self):
        self.client.rooms.create("PT", "Lobby")
        first = self.last_body()["operation_id"]
        self.client.rooms.create("PT", "Lobby")
        second = self.last_body()["operation_id"]
        self.assertNotEqual(first, second)


if __name__ == "__main__":
    unittest.main()
