"""Matchmaking join requests: request to join, approve/reject, status."""

from __future__ import annotations

from typing import Any, Optional

from ....client import Client
from ....operations import resolve_operation_id
from ..models import MatchmakingCreateResponse, MatchmakingJoinRequestResponse
from .enums import MatchmakingRequestAction
from .models import (
    MatchmakingPermissionResponse,
    MatchmakingRequestStatusResponse,
)

# Endpoints
MATCHMAKING_CREATE = "core/matchmaking.php/create"
MATCHMAKING_REQUEST = "core/matchmaking.php/{matchmaking_id}/request"
MATCHMAKING_RESPONSE = "core/matchmaking.php/{request_id}/response"
MATCHMAKING_REQUEST_STATUS = "core/matchmaking.php/{request_id}/status"


class MatchmakingRequests:
    """Manage matchmaking lobbies that join by host approval."""

    def __init__(self, client: Client) -> None:
        self._client = client

    def create(
        self,
        player_token: str,
        matchmaking_name: str,
        max_players: int = 4,
        strict_full: bool = False,
        join_by_requests: bool = False,
        host_switch: bool = False,
        can_leave_room: bool = False,
        realtime_room: bool = False,
        password: Optional[str] = None,
        player_data: Any = None,
        rules: Any = None,
        operation_id: Optional[str] = None,
    ) -> MatchmakingCreateResponse:
        """Create a matchmaking lobby, optionally requiring join approval."""
        return self._client.send(
            "POST",
            self._client.url(MATCHMAKING_CREATE),
            {
                "matchmaking_name": matchmaking_name,
                "max_players": max_players,
                "strict_full": strict_full,
                "join_by_requests": join_by_requests,
                "host_switch": host_switch,
                "can_leave_room": can_leave_room,
                "realtime_room": realtime_room,
                "password": password,
                "player_data": player_data,
                "rules": rules,
                "operation_id": resolve_operation_id(operation_id),
            },
            MatchmakingCreateResponse,
            player_token=player_token
        )

    def request_to_join(
        self,
        player_token: str,
        matchmaking_id: str,
        player_data: Any = None,
        password: Optional[str] = None,
        operation_id: Optional[str] = None,
    ) -> MatchmakingJoinRequestResponse:
        """Request to join an existing matchmaking lobby.

        :param operation_id: Exactly-once operation key — reuse one stable ID
            across your own retries and replay returns the original request
            ID even after it was approved or rejected. A fresh random ID is
            generated per call when omitted.
        """
        body = {"operation_id": resolve_operation_id(operation_id)}
        if password is not None:
            body["password"] = password
        if player_data is not None:
            body["player_data"] = player_data
        return self._client.send(
            "POST",
            self._client.url(MATCHMAKING_REQUEST.format(matchmaking_id=matchmaking_id)),
            body or None,
            MatchmakingJoinRequestResponse,
            player_token=player_token
        )

    def respond(
        self,
        player_token: str,
        request_id: str,
        action: MatchmakingRequestAction,
        operation_id: Optional[str] = None,
    ) -> MatchmakingPermissionResponse:
        """Approve or reject a pending join request (host only).

        :param operation_id: Exactly-once operation key — replay after the
            request was already processed returns the original outcome. A
            fresh random ID is generated per call when omitted.
        """
        return self._client.send(
            "POST",
            self._client.url(MATCHMAKING_RESPONSE.format(request_id=request_id)),
            {"action": action.value, "operation_id": resolve_operation_id(operation_id)},
            MatchmakingPermissionResponse,
            player_token=player_token
        )

    def check_status(
        self,
        player_token: str,
        request_id: str,
    ) -> MatchmakingRequestStatusResponse:
        """Check the status of a join request."""
        return self._client.send(
            "GET",
            self._client.url(MATCHMAKING_REQUEST_STATUS.format(request_id=request_id)),
            None,
            MatchmakingRequestStatusResponse,
            player_token=player_token
        )
