import json
import sys
import unittest
import uuid
from datetime import datetime, timezone
from pathlib import Path

import requests

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from multiplayer import Analytics, MultiplayerClient as Client, FlushStatus, TrackResult  # noqa: E402


def capabilities(max_events=25, max_bytes=65536):
    return {
        "success": True,
        "schema": 1,
        "features": {
            "analytics_batch": {
                "schema": 1,
                "limits": {"max_batch_bytes": max_bytes, "max_events": max_events},
            }
        },
    }


def receipt(accepted=1, duplicates=0):
    return {
        "success": True,
        "accepted": accepted,
        "duplicates": duplicates,
        "request_id": "0123456789abcdef0123456789abcdef",
    }


class FakeResponse:
    def __init__(self, body=None, status=200, headers=None, raw_text=None):
        self.status_code = status
        self.headers = headers or {}
        self.text = raw_text if raw_text is not None else json.dumps(body or {})


class QueueSession:
    def __init__(self, responses):
        self.responses = list(responses)
        self.calls = []

    def request(self, method, url, json=None, headers=None, timeout=None):
        self.calls.append({"method": method, "url": url, "json": json, "headers": headers or {}})
        item = self.responses.pop(0)
        if isinstance(item, Exception):
            raise item
        return item


def deterministic_ids():
    value = 0
    while True:
        value += 1
        yield uuid.UUID(f"00000000-0000-4000-8000-{value:012d}")


def fixed_clock():
    return datetime(2026, 12, 16, 10, 0, 1, tzinfo=timezone.utc)


def analytics_client(responses, **kwargs):
    session = QueueSession(responses)
    client = Client("KEY", session=session, **kwargs)
    ids = deterministic_ids()
    client.analytics = Analytics(client, clock=fixed_clock, id_factory=lambda: next(ids))
    return client, session


def initialize(client):
    return client.analytics.initialize("PT", True)


class AnalyticsTest(unittest.TestCase):
    def test_initialize_track_and_flush_wire_contract(self):
        client, session = analytics_client([
            FakeResponse(capabilities()),
            FakeResponse(receipt(), status=202),
        ])
        self.assertTrue(initialize(client))
        result = client.analytics.track_session_started(
            "00000000-0000-4000-8000-0000000000aa",
            datetime(2026, 12, 16, 10, 0, 0, tzinfo=timezone.utc),
        )
        self.assertEqual(result, TrackResult.QUEUED)
        flushed = client.analytics.flush()
        self.assertEqual(flushed.status, FlushStatus.ACCEPTED)
        self.assertEqual(flushed.accepted, 1)
        self.assertEqual(client.analytics.count, 0)

        self.assertEqual(session.calls[0]["method"], "GET")
        self.assertIn("/core/capabilities.php", session.calls[0]["url"])
        self.assertNotIn("X-Game-Player-Token", session.calls[0]["headers"])
        self.assertEqual(session.calls[1]["method"], "POST")
        self.assertIn("/api/module/analytics/batch", session.calls[1]["url"])
        self.assertEqual(session.calls[1]["headers"]["X-Api-Token"], "KEY")
        self.assertEqual(session.calls[1]["headers"]["X-Game-Player-Token"], "PT")
        body = session.calls[1]["json"]
        self.assertEqual(body["schema"], 1)
        self.assertEqual(body["batch_id"], "00000000-0000-4000-8000-000000000002")
        self.assertEqual(len(body["events"]), 1)
        self.assertEqual(body["events"][0], {
            "event_id": "00000000-0000-4000-8000-000000000001",
            "session_id": "00000000-0000-4000-8000-0000000000aa",
            "name": "session_started",
            "occurred_at": "2026-12-16T10:00:00Z",
            "properties": {"platform": "desktop"},
        })

    def test_initialize_requires_permission_and_schema_one_capability(self):
        client, session = analytics_client([])
        self.assertFalse(client.analytics.initialize("PT", False))
        self.assertEqual(session.calls, [])

        client, _ = analytics_client([FakeResponse({"success": True, "schema": 1, "features": {}})])
        self.assertFalse(initialize(client))
        client, _ = analytics_client([FakeResponse({"success": False}, status=404)])
        self.assertFalse(initialize(client))
        client, _ = analytics_client([FakeResponse({
            "success": True,
            "schema": 1,
            "features": {"analytics_batch": {"schema": 2, "limits": {"max_batch_bytes": 65536, "max_events": 25}}},
        })])
        self.assertFalse(initialize(client))

    def test_validation_capacity_and_fixed_event_contract(self):
        client, _ = analytics_client([FakeResponse(capabilities(max_events=1))])
        self.assertTrue(initialize(client))
        self.assertEqual(client.analytics.track("not_allowed"), TrackResult.INVALID_EVENT)
        self.assertEqual(client.analytics.track("session_started", "not-a-uuid"), TrackResult.INVALID_SESSION)
        self.assertEqual(client.analytics.track("session_started", occurred_at="now"), TrackResult.INVALID_TIME)
        self.assertEqual(client.analytics.track("session_started"), TrackResult.QUEUED)
        self.assertEqual(client.analytics.track("session_ended"), TrackResult.FULL)

        client, _ = analytics_client([FakeResponse(capabilities(max_bytes=100))])
        self.assertTrue(initialize(client))
        self.assertEqual(client.analytics.track("session_started"), TrackResult.TOO_LARGE)

    def test_all_schema_one_event_names_are_allowlisted(self):
        client, _ = analytics_client([FakeResponse(capabilities(max_events=10))])
        self.assertTrue(initialize(client))
        for name in [
            "session_started", "session_ended", "tutorial_started", "tutorial_completed",
            "level_started", "level_completed", "room_joined", "room_left",
            "match_started", "match_ended",
        ]:
            self.assertEqual(client.analytics.track(name), TrackResult.QUEUED, name)

    def test_ambiguous_transport_failure_preserves_identical_replay(self):
        client, session = analytics_client([
            FakeResponse(capabilities()),
            requests.ConnectionError("lost reply"),
            FakeResponse(receipt(), status=202),
        ])
        self.assertTrue(initialize(client))
        client.analytics.track_session_started("00000000-0000-4000-8000-0000000000aa")
        first = client.analytics.flush()
        self.assertEqual(first.status, FlushStatus.UNAVAILABLE)
        self.assertEqual(client.analytics.count, 1)
        first_body = session.calls[1]["json"]

        second = client.analytics.flush()
        self.assertEqual(second.status, FlushStatus.ACCEPTED)
        self.assertEqual(session.calls[2]["json"], first_body)

    def test_quota_refusal_retains_batch_for_deliberate_replay(self):
        refusal = {
            "success": False,
            "error": "player_token_cap",
            "code": "player_token_cap",
            "request_id": "0123456789abcdef0123456789abcdef",
            "retry_after": 30,
        }
        client, session = analytics_client([
            FakeResponse(capabilities()),
            FakeResponse(refusal, status=429),
            FakeResponse(receipt(), status=202),
        ])
        self.assertTrue(initialize(client))
        client.analytics.track_session_started("00000000-0000-4000-8000-0000000000aa")
        throttled = client.analytics.flush()
        self.assertEqual(throttled.status, FlushStatus.PLAYER_CAP)
        self.assertEqual(throttled.retry_after, 30)
        self.assertEqual(client.analytics.count, 1)
        body = session.calls[1]["json"]
        self.assertEqual(client.analytics.flush().status, FlushStatus.ACCEPTED)
        self.assertEqual(session.calls[2]["json"], body)

    def test_terminal_responses_drop_or_disable_according_to_contract(self):
        conflict = {"success": False, "error": "conflict", "code": "batch_conflict", "request_id": "0" * 32}
        client, _ = analytics_client([
            FakeResponse(capabilities()),
            FakeResponse(conflict, status=409),
        ])
        self.assertTrue(initialize(client))
        client.analytics.track_session_started("00000000-0000-4000-8000-0000000000aa")
        self.assertEqual(client.analytics.flush().status, FlushStatus.REJECTED)
        self.assertEqual(client.analytics.count, 0)
        self.assertTrue(client.analytics.enabled)

        client, _ = analytics_client([
            FakeResponse(capabilities()),
            FakeResponse({"success": False, "error": "bad token", "code": "invalid_player_token"}, status=401),
        ])
        self.assertTrue(initialize(client))
        client.analytics.track_session_started("00000000-0000-4000-8000-0000000000aa")
        self.assertEqual(client.analytics.flush().status, FlushStatus.REFRESH_HOME)
        self.assertFalse(client.analytics.enabled)
        self.assertEqual(client.analytics.count, 0)

    def test_pause_resume_and_expiry(self):
        client, _ = analytics_client([FakeResponse(capabilities()), FakeResponse(capabilities())])
        self.assertTrue(initialize(client))
        client.analytics.pause()
        self.assertEqual(client.analytics.track_session_started(), TrackResult.PAUSED)
        self.assertEqual(client.analytics.flush().status, FlushStatus.PAUSED)
        client.analytics.resume()
        self.assertEqual(client.analytics.track_session_started(), TrackResult.QUEUED)

        expired = datetime(2026, 12, 14, 10, 0, 0, tzinfo=timezone.utc)
        client.analytics.shutdown()
        self.assertTrue(initialize(client))
        client.analytics.track_session_started(occurred_at=expired)
        self.assertEqual(client.analytics.flush().status, FlushStatus.EXPIRED)
        self.assertEqual(client.analytics.count, 0)


if __name__ == "__main__":
    unittest.main()
