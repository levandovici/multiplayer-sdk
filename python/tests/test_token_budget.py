import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from multiplayer import MultiplayerClient as Client, TokenBudget  # noqa: E402


class FakeResponse:
    text = json.dumps({"success": True})
    status_code = 200
    headers = {
        "X-Token-Remaining": "98",
        "X-Token-Reset": "1200",
        "X-Player-Token-Daily-Remaining": "41",
        "X-Player-Token-Monthly-Remaining": "490",
        "X-Player-Token-Reset": "600",
    }


class FakeSession:
    def request(self, *args, **kwargs):
        return FakeResponse()

    def close(self):
        pass


class TokenBudgetTest(unittest.TestCase):
    def test_client_updates_budget_headers(self):
        client = Client("KEY", session=FakeSession())
        response = client.time.get_server_time()
        self.assertEqual(client.token_budget.remaining, 98)
        self.assertEqual(client.token_budget.player_daily_remaining, 41)
        self.assertEqual(response.token_budget.remaining, 98)
        self.assertEqual(response.token_budget.player_monthly_remaining, 490)

    def test_local_record_is_only_a_best_effort_counter(self):
        budget = TokenBudget(remaining=10, player_daily_remaining=5)
        budget.record(3)
        self.assertEqual(budget.remaining, 7)
        self.assertEqual(budget.player_daily_remaining, 2)
        budget.update_from_headers({"x-token-remaining": "9"})
        self.assertEqual(budget.remaining, 9)


if __name__ == "__main__":
    unittest.main()
