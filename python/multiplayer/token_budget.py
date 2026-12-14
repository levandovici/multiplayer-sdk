"""Local token-budget mirror parsed from API response headers.

The server remains authoritative. The helper only gives games a live local
counter for UI/telemetry without extra API calls.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Mapping, Optional


@dataclass
class TokenBudget:
    """Best-effort mirror of developer and per-player token budget headers."""

    remaining: Optional[int] = None
    reset: Optional[int] = None
    player_daily_remaining: Optional[int] = None
    player_monthly_remaining: Optional[int] = None
    player_reset: Optional[int] = None

    @staticmethod
    def _int_header(headers: Mapping[str, str], name: str) -> Optional[int]:
        value = None
        for key, candidate in headers.items():
            if key.lower() == name:
                value = candidate
                break
        if value in (None, ""):
            return None
        try:
            return int(value)
        except (TypeError, ValueError):
            return None

    @classmethod
    def from_headers(cls, headers: Mapping[str, str]) -> "TokenBudget":
        return cls(
            remaining=cls._int_header(headers, "x-token-remaining"),
            reset=cls._int_header(headers, "x-token-reset"),
            player_daily_remaining=cls._int_header(headers, "x-player-token-daily-remaining"),
            player_monthly_remaining=cls._int_header(headers, "x-player-token-monthly-remaining"),
            player_reset=cls._int_header(headers, "x-player-token-reset"),
        )

    def update_from_headers(self, headers: Mapping[str, str]) -> "TokenBudget":
        parsed = self.from_headers(headers)
        for field in ("remaining", "reset", "player_daily_remaining", "player_monthly_remaining", "player_reset"):
            value = getattr(parsed, field)
            if value is not None:
                setattr(self, field, value)
        return self

    def record(self, cost: int = 1) -> "TokenBudget":
        """Optimistically record local cost; response headers overwrite it."""
        amount = max(0, int(cost))
        for field in ("remaining", "player_daily_remaining", "player_monthly_remaining"):
            value = getattr(self, field)
            if value is not None:
                setattr(self, field, max(0, value - amount))
        return self

    def snapshot(self) -> dict:
        return {
            "remaining": self.remaining,
            "reset": self.reset,
            "player_daily_remaining": self.player_daily_remaining,
            "player_monthly_remaining": self.player_monthly_remaining,
            "player_reset": self.player_reset,
        }
