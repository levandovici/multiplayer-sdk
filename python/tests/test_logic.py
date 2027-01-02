"""Hermetic unit tests for Python SDK Backend Logic and platform DVS status helpers."""

from __future__ import annotations

import json
import unittest

from multiplayer import MultiplayerClient as Client


class _FakeResponse:
    def __init__(self, body: dict, status_code: int = 200, headers: dict | None = None) -> None:
        self.text = json.dumps(body)
        self.status_code = status_code
        self.headers = headers or {"Content-Type": "application/json"}


class _FakeSession:
    def __init__(self, responses: list[_FakeResponse]) -> None:
        self.responses = list(responses)
        self.requests: list[dict] = []

    def request(self, method: str, url: str, **kwargs):
        self.requests.append({"method": method, "url": url, **kwargs})
        return self.responses.pop(0)

    def close(self) -> None:
        pass


class LogicSdkTest(unittest.TestCase):
    def test_capabilities_200_and_404_fallback_without_private_token(self) -> None:
        session = _FakeSession([
            _FakeResponse({
                "success": True,
                "schema": 1,
                "features": {
                    "logic": {
                        "schema": 1,
                        "version": "php-rules-v1",
                        "access_mode": "logic_only",
                        "contract": 4,
                        "available": True,
                        "status": "active",
                    }
                },
            }),
            _FakeResponse({"success": False, "error": "Not found"}, status_code=404),
        ])
        client = Client("pub-key", api_private_token="secret-never-sent", base_url="https://home.example/api", session=session)
        cap = client.logic.capabilities()
        self.assertTrue(cap["available"])
        self.assertEqual(cap["access_mode"], "logic_only")
        self.assertEqual(cap["contract"], 4)
        self.assertFalse(cap["fallback_to_direct"])
        self.assertNotIn("X-Api-Private-Token", session.requests[0]["headers"])

        old = client.logic.capabilities()
        self.assertFalse(old["available"])
        self.assertTrue(old["fallback_to_direct"])
        self.assertEqual(old["access_mode"], "direct")

    def test_query_command_status_dvs_and_error_classifications(self) -> None:
        session = _FakeSession([
            _FakeResponse({"success": True, "name": "shop.getInventory", "contract": 4, "versions": {"inventory": 2}, "data": {"gold": 20}}),
            _FakeResponse({"success": True, "status": "committed", "operation_id": "op_12345678", "replayed": False, "charged": True, "charge_units": 3}),
            _FakeResponse({"success": False, "code": "stale_contract", "error": "stale_contract"}, status_code=409),
            _FakeResponse({"success": False, "code": "version_conflict", "error": "version_conflict"}, status_code=409),
            _FakeResponse({"success": False, "code": "direct_access_disabled", "error": "direct_access_disabled"}, status_code=403),
            _FakeResponse({"success": False, "code": "wrong_home", "error": "wrong_home"}, status_code=421),
            _FakeResponse({"success": False, "code": "token_quota_exceeded", "error": "token_quota_exceeded", "retry_after": 9}, status_code=429),
            _FakeResponse({"success": True, "status": "committed", "operation_id": "op_12345678", "replayed": True}),
            _FakeResponse({"success": True, "match_id": "m-1", "status": "VERIFIED", "reason": "ok", "dispatch_state": "delivered", "effect_state": "simulated", "protected_writes": 0}),
        ])
        client = Client("pub-key", api_private_token="secret-never-sent", base_url="https://home.example/api", session=session)

        q = client.logic.query("ptok", "shop.getInventory", 4)
        self.assertTrue(q.success)
        self.assertEqual(q.versions["inventory"], 2)

        c = client.logic.command("ptok", "shop.buyPotion", 4, operation_id="op_12345678", expected={"inventory": 2})
        self.assertTrue(c.success)
        self.assertEqual(session.requests[1]["json"]["operation_id"], "op_12345678")
        self.assertEqual(session.requests[1]["json"]["expected"], {"inventory": 2})

        self.assertTrue(client.logic.command("ptok", "shop.buyPotion", 3).is_stale_contract)
        self.assertTrue(client.logic.command("ptok", "shop.buyPotion", 4).is_version_conflict)
        self.assertTrue(client.logic.command("ptok", "shop.buyPotion", 4).is_direct_access_disabled)
        self.assertTrue(client.logic.command("ptok", "shop.buyPotion", 4).is_wrong_home)
        lim = client.logic.command("ptok", "shop.buyPotion", 4)
        self.assertTrue(lim.should_backoff)
        self.assertEqual(lim.retry_after, 9)

        st = client.logic.status("ptok", "op_12345678")
        self.assertTrue(st.replayed)

        dvs = client.logic.platform_dvs_status("ptok", "m-1")
        self.assertEqual(dvs.status, "VERIFIED")
        self.assertEqual(dvs.effect_state, "simulated")
        self.assertEqual(dvs.protected_writes, 0)
        self.assertEqual(session.requests[8]["json"], {"action": "platform_status", "match_id": "m-1", "environment": "production"})

        for req in session.requests:
            self.assertNotIn("X-Api-Private-Token", req["headers"])
            self.assertEqual(req["headers"]["X-Api-Token"], "pub-key")


if __name__ == "__main__":
    unittest.main()
