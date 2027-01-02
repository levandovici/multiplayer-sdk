"""Room actions: submit, poll completed, list pending, complete (host)."""

from __future__ import annotations

import dataclasses
from typing import Any, Optional, Type, TypeVar

from ...._serialization import from_dict
from ....client import Client
from ....operations import resolve_operation_id
from ..enums import RoomTargetPlayers
from .enums import RoomCompleteActionStatus
from .models import (
    ActionCompleteResponse,
    ActionPendingResponse,
    ActionPollResponse,
    ActionSubmitResponse,
)

T = TypeVar("T")

# Endpoints
GAME_ROOM_ACTIONS = "core/game_room.php/actions"
GAME_ROOM_ACTIONS_POLL = "core/game_room.php/actions/poll"
GAME_ROOM_ACTIONS_PENDING = "core/game_room.php/actions/pending"
GAME_ROOM_ACTION_COMPLETE = "core/game_room.php/actions/{action_id}/complete"


class Actions:
    """Manage room actions between players and the host."""

    def __init__(self, client: Client) -> None:
        self._client = client

    def submit(
        self,
        player_token: str,
        action_type: str,
        request_data: Any = None,
        target_players: RoomTargetPlayers = RoomTargetPlayers.ALL,
        target_players_ids: Optional[list] = None,
        operation_id: Optional[str] = None,
    ) -> ActionSubmitResponse:
        """Submit an action to target players in the room.

        :param operation_id: Exactly-once operation key — reuse one stable ID
            across your own retries and the server replays the committed
            submission instead of queueing a duplicate. A fresh random ID is
            generated per call when omitted.
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_ACTIONS),
            {
                "target_players": target_players.value,
                "target_players_ids": target_players_ids,
                "action_type": action_type,
                "request_data": request_data,
                "operation_id": resolve_operation_id(operation_id),
            },
            ActionSubmitResponse,
            player_token=player_token
        )

    def poll(
        self,
        player_token: str,
        data_cls: Optional[Type[T]] = None,
    ) -> ActionPollResponse:
        """Poll completed actions that were targeted to the current player.

        :param data_cls: Optional dataclass type for each action's ``response_data``.
        """
        response = self._client.send(
            "GET",
            self._client.url(GAME_ROOM_ACTIONS_POLL),
            None,
            ActionPollResponse,
            player_token=player_token
        )
        _apply_type(response.actions, "response_data", data_cls)
        return response

    def get_pending(
        self,
        player_token: str,
        data_cls: Optional[Type[T]] = None,
    ) -> ActionPendingResponse:
        """Get pending actions to complete (host only).

        :param data_cls: Optional dataclass type for each action's ``request_data``.
        """
        response = self._client.send(
            "GET",
            self._client.url(GAME_ROOM_ACTIONS_PENDING),
            None,
            ActionPendingResponse,
            player_token=player_token
        )
        _apply_type(response.actions, "request_data", data_cls)
        return response

    def complete(
        self,
        player_token: str,
        action_id: str,
        status: RoomCompleteActionStatus = RoomCompleteActionStatus.COMPLETED,
        response_data: Any = None,
        operation_id: Optional[str] = None,
    ) -> ActionCompleteResponse:
        """Mark an action as complete with an optional response (host only).

        :param operation_id: Exactly-once operation key — replay after the
            action was already processed returns the original outcome.
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_ACTION_COMPLETE.format(action_id=action_id)),
            {"status": status.value, "response_data": response_data, "operation_id": resolve_operation_id(operation_id)},
            ActionCompleteResponse,
            player_token=player_token
        )


def _apply_type(items: Any, attr: str, cls: Optional[Type[T]]) -> None:
    if cls is None:
        return
    for item in items:
        value = getattr(item, attr)
        if dataclasses.is_dataclass(cls) and isinstance(value, dict):
            setattr(item, attr, from_dict(cls, value))
