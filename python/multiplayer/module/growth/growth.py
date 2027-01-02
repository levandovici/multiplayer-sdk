"""Growth referral program helpers."""

from __future__ import annotations

from typing import Any, Mapping

from ...client import Client
from .models import (
    GrowthProgramListResponse,
    GrowthProgramWriteResponse,
    ReferralClaimResponse,
    ReferralCodeResponse,
)

GROWTH = "/api/module/growth"


def _environment(environment: str) -> str:
    return environment or "production"


class Growth:
    """Typed growth referral API surface."""

    def __init__(self, client: Client) -> None:
        self._client = client

    def mint_code(self, player_token: str, program_id: str, environment: str = "production") -> ReferralCodeResponse:
        """Mint or return the player's stable referral code for a program."""
        return self._client.send(
            "POST", self._client.url(f"{GROWTH}/codes"),
            {"environment": _environment(environment), "program_id": program_id}, ReferralCodeResponse,
            player_token=player_token,
        )

    def claim_referral(self, player_token: str, code: str, environment: str = "production") -> ReferralClaimResponse:
        """Record one referral attribution. Replays preserve the original attribution."""
        return self._client.send(
            "POST", self._client.url(f"{GROWTH}/referrals"),
            {"environment": _environment(environment), "code": code}, ReferralClaimResponse,
            player_token=player_token,
        )

    def create_program(self, definition: Mapping[str, Any]) -> GrowthProgramWriteResponse:
        """Create or inspect a referral program. Keys are wire-format snake_case. Server-side tooling only."""
        return self._client.send(
            "POST", self._client.url(f"{GROWTH}/programs"), dict(definition), GrowthProgramWriteResponse,
            use_private_token=True,
        )

    def list_programs(self, environment: str = "production", limit: int = 20) -> GrowthProgramListResponse:
        """List referral programs. Server-side tooling only."""
        return self._client.send(
            "POST", self._client.url(f"{GROWTH}/programs/list"),
            {"environment": _environment(environment), "limit": limit}, GrowthProgramListResponse,
            use_private_token=True,
        )
