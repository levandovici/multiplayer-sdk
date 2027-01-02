"""Raw JSON helpers for MRE room admission and connect tickets."""

from __future__ import annotations

from typing import Any, Dict

from ...client import Client, JsonResponse


class MreApi:
    def __init__(self, client: Client) -> None:
        self._client = client

    def create_room(self, player_token: str, body: Dict[str, Any]) -> JsonResponse:
        return self._client.send("POST", self._client.url("module/net.php/create"), body, JsonResponse,
                                 player_token=player_token)

    def join_room(self, player_token: str, body: Dict[str, Any]) -> JsonResponse:
        return self._client.send("POST", self._client.url("module/net.php/join"), body, JsonResponse,
                                 player_token=player_token)

    def issue_connect_ticket(self, player_token: str, body: Dict[str, Any]) -> JsonResponse:
        return self._client.send("POST", self._client.url("module/net.php/ticket"), body, JsonResponse,
                                 player_token=player_token)
