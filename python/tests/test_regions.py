"""Hermetic region-resolution tests; no network or credentials."""

import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from multiplayer import MultiplayerClient as Client, resolution_capabilities, supports_route_capability  # noqa: E402


class FakeResponse:
    def __init__(self, payload):
        self.text = json.dumps(payload)


class FakeSession:
    def __init__(self, payload):
        self.payload = payload
        self.calls = []

    def request(self, method, url, json=None, headers=None, timeout=None):
        self.calls.append({"method": method, "url": url, "json": json, "headers": headers, "timeout": timeout})
        return FakeResponse(self.payload)

    def close(self):
        pass


def payload(routing=None):
    data = {
        "success": True,
        "region": "eu",
        "node": {"region": "eu", "label": "Europe", "api_url": "https://eu.example/api", "realtime": None},
    }
    if routing is not None:
        data["routing"] = routing
    return data


class RegionsTest(unittest.TestCase):
    def test_legacy_resolution_preserves_scalar_body(self):
        session = FakeSession(payload())
        client = Client("KEY", session=session)
        result = client.regions.resolve_game("KEY")

        self.assertEqual(session.calls[0]["json"], "KEY")
        self.assertEqual(session.calls[0]["headers"]["X-Api-Token"], "KEY")
        self.assertEqual(result.region, "eu")
        self.assertIsNone(result.routing)
        self.assertEqual(result.capabilities, [])
        self.assertFalse(supports_route_capability(result, "discovery_v2"))

    def test_v2_sends_bounded_capabilities_and_parses_typed_routing(self):
        routing = {
            "version": 2,
            "project_id": 42,
            "allocation_revision": 7,
            "expires_at": "2026-12-09T21:00:00Z",
            "mode": "compatibility",
            "primary": {"type": "home", "region": "eu", "api_url": "https://eu.example/api", "realtime": None, "eligible": True},
            "candidates": [{"type": "home", "region": "eu", "api_url": "https://eu.example/api", "realtime": None, "eligible": True}],
            "capabilities": ["discovery_v2"],
        }
        session = FakeSession(payload(routing))
        client = Client("KEY", session=session)
        result = client.regions.resolve_game(
            "KEY", route_version=2, capabilities=["TYPED_ERRORS", "discovery_v2", "discovery_v2", "bad chars"]
        )

        self.assertEqual(session.calls[0]["json"], {"route_version": 2, "capabilities": ["typed_errors", "discovery_v2"]})
        self.assertEqual(result.routing.version, 2)
        self.assertEqual(result.routing.primary.type, "home")
        self.assertEqual(result.routing.candidates[0].region, "eu")
        self.assertEqual(result.capabilities, ["discovery_v2"])
        self.assertEqual(resolution_capabilities(result), ["discovery_v2"])
        self.assertTrue(supports_route_capability(result, "DISCOVERY_V2"))
        self.assertFalse(supports_route_capability(result, "typed_errors"))

    def test_v2_defaults_to_sdk_capability_set(self):
        session = FakeSession(payload())
        client = Client("KEY", session=session)
        result = client.regions.resolve_game("KEY", route_version=2)

        self.assertEqual(session.calls[0]["json"], {"route_version": 2, "capabilities": ["discovery_v2", "route_refresh"]})
        self.assertIsNone(result.routing)
        self.assertEqual(result.capabilities, [])

    def test_refresh_route_posts_generation_and_parses_status(self):
        routing = {
            "version": 2,
            "project_id": 42,
            "allocation_revision": 7,
            "expires_at": "2026-12-09T21:00:00Z",
            "mode": "compatibility",
            "primary": {"type": "home", "region": "eu", "api_url": "https://eu.example/api", "realtime": None, "eligible": True},
            "candidates": [],
            "capabilities": ["discovery_v2", "route_refresh"],
        }
        data = payload(routing)
        data["refresh"] = {"presented_allocation_revision": 7, "status": "current"}
        session = FakeSession(data)
        client = Client("KEY", session=session)
        result = client.regions.refresh_route("KEY", allocation_revision=7)

        self.assertTrue(session.calls[0]["url"].endswith("/core/route.php"))
        self.assertEqual(session.calls[0]["json"]["allocation_revision"], 7)
        self.assertEqual(session.calls[0]["json"]["capabilities"], ["discovery_v2", "route_refresh"])
        self.assertEqual(result.refresh.status, "current")
        self.assertEqual(result.capabilities, ["discovery_v2", "route_refresh"])


if __name__ == "__main__":
    unittest.main()
