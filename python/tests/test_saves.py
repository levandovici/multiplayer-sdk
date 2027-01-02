import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from multiplayer import MultiplayerClient as Client  # noqa: E402


class FakeResponse:
    def __init__(self, body=None, status=200, headers=None):
        self.status_code = status
        self.headers = headers or {}
        self.text = json.dumps(body or {})


class QueueSession:
    def __init__(self, responses):
        self.responses = list(responses)
        self.calls = []

    def request(self, method, url, headers=None, timeout=None, **kwargs):
        self.calls.append({"method": method, "url": url, "headers": headers or {}, "kwargs": kwargs})
        item = self.responses.pop(0)
        if isinstance(item, Exception):
            raise item
        return item


class SavesTest(unittest.TestCase):
    def test_create_sends_exact_raw_document_and_precondition(self):
        raw = '{"chapter":1,"large":123456789012345678901234567890}'
        session = QueueSession([
            FakeResponse({"success": True, "version": 1}, status=201, headers={"ETag": '"1-abc"'}),
        ])
        client = Client("KEY", session=session)
        response = client.saves.create("PT", 0, raw)
        call = session.calls[0]
        self.assertTrue(response.success)
        self.assertEqual(response.version, 1)
        self.assertEqual(response.etag, '"1-abc"')
        self.assertEqual(call["method"], "PUT")
        self.assertIn("/api/module/saves/0", call["url"])
        self.assertEqual(call["kwargs"]["data"], raw)
        self.assertNotIn("json", call["kwargs"])
        self.assertEqual(call["headers"]["If-None-Match"], "*")
        self.assertEqual(call["headers"]["X-Game-Player-Token"], "PT")
        self.assertEqual(call["headers"]["Content-Type"], "application/json")

    def test_update_requires_exact_quoted_etag_and_marks_conflict(self):
        session = QueueSession([
            FakeResponse(
                {"success": False, "error": "save_version_conflict", "code": "save_version_conflict", "version": 2},
                status=412,
                headers={"ETag": '"2-def"'},
            ),
        ])
        client = Client("KEY", session=session)
        response = client.saves.update("PT", 3, {"chapter": 2}, '"1-abc"')
        call = session.calls[0]
        self.assertFalse(response.success)
        self.assertTrue(response.is_version_conflict)
        self.assertEqual(response.version, 2)
        self.assertEqual(response.etag, '"2-def"')
        self.assertEqual(call["headers"]["If-Match"], '"1-abc"')
        self.assertEqual(call["kwargs"]["data"], '{"chapter":2}')

    def test_get_preserves_large_integer_payload_values(self):
        large = 123456789012345678901234567890
        session = QueueSession([
            FakeResponse({"success": True, "version": 2, "payload": {"large": large}}, headers={"ETag": '"2-def"'}),
        ])
        client = Client("KEY", session=session)
        response = client.saves.get("PT", 7)
        self.assertEqual(response.payload["large"], large)
        self.assertEqual(session.calls[0]["method"], "GET")

    def test_client_side_validation_prevents_unconditional_writes(self):
        client = Client("KEY", session=QueueSession([]))
        with self.assertRaises(ValueError):
            client.saves.create("PT", 8, {})
        with self.assertRaises(ValueError):
            client.saves.update("PT", 0, {}, "1-abc")
        with self.assertRaises(ValueError):
            client.saves.create("PT", 0, [])
        with self.assertRaises(ValueError):
            client.saves.create("PT", 0, "{broken")


if __name__ == "__main__":
    unittest.main()
