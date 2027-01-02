"""Raw JSON helpers for the DVS coordinator and manifest administration endpoints."""

from __future__ import annotations

from typing import Any, Dict, Optional

from ...client import Client, JsonResponse


class Dvs:
    """Thin facade for ``/api/module/dvs`` and ``/api/module/dvs/manifest``."""

    def __init__(self, client: Client) -> None:
        self._client = client

    def send(self, body: Dict[str, Any], player_token: Optional[str] = None) -> JsonResponse:
        return self._client.send("POST", self._client.url("/api/module/dvs"), body, JsonResponse,
                                 player_token=player_token)

    def manage_manifest(self, body: Dict[str, Any]) -> JsonResponse:
        """Central only. Never ship the private token in a game."""
        return self._client.send("POST", self._client.url("/api/module/dvs/manifest"), body, JsonResponse,
                                 use_private_token=True)
