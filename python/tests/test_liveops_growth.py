import json
import sys
import unittest
from pathlib import Path
from urllib.parse import urlparse, parse_qs

import requests

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from multiplayer import MultiplayerClient as Client  # noqa: E402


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


class LiveOpsGrowthTest(unittest.TestCase):
    def test_cache_aware_config_sends_validators_and_reuses_304(self):
        etag = '"cfg-r2"'
        session = QueueSession([
            FakeResponse({"success": True, "environment": "production", "revision": 2, "revision_hash": "h", "config": {"x": 1}}, headers={"ETag": etag}),
            FakeResponse({}, status=304, raw_text=""),
        ])
        client = Client("KEY", session=session)
        first = client.liveops.get_config()
        self.assertTrue(first.success)
        self.assertEqual(first.etag, etag)
        second = client.liveops.get_config()
        query = parse_qs(urlparse(session.calls[1]["url"]).query)
        self.assertEqual(query["revision"], ["2"])
        self.assertEqual(session.calls[1]["headers"]["If-None-Match"], etag)
        self.assertTrue(second.cache_hit)
        self.assertFalse(second.offline_fallback)
        self.assertEqual(second.config, {"x": 1})
        self.assertEqual(second.http_status, 304)

    def test_cache_falls_back_to_last_good_snapshot_offline(self):
        session = QueueSession([
            FakeResponse({"success": True, "revision": 1, "events": [{"id": "evt", "state": "active"}]}),
            requests.ConnectionError("offline"),
        ])
        client = Client("KEY", session=session)
        client.liveops.get_events("staging")
        fallback = client.liveops.get_events("staging")
        self.assertTrue(fallback.cache_hit)
        self.assertTrue(fallback.offline_fallback)
        self.assertIn("offline", fallback.cache_error)
        self.assertEqual(fallback.events[0].id, "evt")

    def test_cache_snapshot_export_import(self):
        session = QueueSession([
            FakeResponse({"success": True, "revision": 7, "config": {"enabled": True}}),
        ])
        client = Client("KEY", session=session)
        client.liveops.get_config()
        snapshot = client.liveops.export_cache()
        restored = Client("KEY", session=QueueSession([requests.ConnectionError("offline")]))
        self.assertEqual(restored.liveops.import_cache(snapshot), 1)
        fallback = restored.liveops.get_config()
        self.assertEqual(fallback.revision, 7)
        self.assertTrue(fallback.offline_fallback)

    def test_player_and_owner_endpoints_and_headers(self):
        session = QueueSession([FakeResponse({"success": True}) for _ in range(6)])
        client = Client("KEY", "PRIV", session=session)
        client.liveops.player_campaigns("PT", "staging")
        client.liveops.trigger_campaign("PT", "camp-1", "staging")
        client.liveops.claim_reward("PT", "reward-1", "development")
        client.liveops.create_campaign({"environment": "staging", "campaign_id": "camp-1", "name": "Campaign"})
        client.liveops.transition_campaign("camp-1", "schedule")
        client.liveops.campaign_outcomes("camp-1")
        self.assertIn("/api/module/liveops/player/campaigns", session.calls[0]["url"])
        self.assertEqual(session.calls[0]["headers"]["X-Game-Player-Token"], "PT")
        self.assertEqual(session.calls[1]["json"], {"environment": "staging", "campaign_id": "camp-1"})
        self.assertIn("/api/module/liveops/rewards/reward-1/claim", session.calls[2]["url"])
        self.assertEqual(session.calls[3]["headers"]["X-Api-Private-Token"], "PRIV")
        self.assertEqual(session.calls[4]["json"]["action"], "schedule")
        self.assertEqual(session.calls[5]["json"]["campaign_id"], "camp-1")

    def test_growth_player_and_owner_endpoints(self):
        session = QueueSession([FakeResponse({"success": True}) for _ in range(4)])
        client = Client("KEY", "PRIV", session=session)
        client.growth.mint_code("PT", "prog-1", "staging")
        client.growth.claim_referral("PT", "ABCDEFGH2345", "staging")
        client.growth.create_program({"environment": "staging", "program_id": "prog-1", "name": "Program"})
        client.growth.list_programs(limit=5)
        self.assertIn("/api/module/growth/codes", session.calls[0]["url"])
        self.assertEqual(session.calls[0]["headers"]["X-Game-Player-Token"], "PT")
        self.assertEqual(session.calls[1]["json"], {"environment": "staging", "code": "ABCDEFGH2345"})
        self.assertEqual(session.calls[2]["headers"]["X-Api-Private-Token"], "PRIV")
        self.assertEqual(session.calls[3]["json"], {"environment": "production", "limit": 5})


if __name__ == "__main__":
    unittest.main()
