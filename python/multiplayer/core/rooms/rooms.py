"""Game room management: create, join, leave, players, heartbeat, admin ops."""

from __future__ import annotations

import dataclasses
from typing import Any, Optional, Type, TypeVar

from ..._serialization import from_dict
from ...client import Client
from ...operations import resolve_operation_id
from .models import (
    CurrentRoomResponse,
    HeartbeatResponse,
    RoomCreateResponse,
    RoomJoinResponse,
    RoomKickResponse,
    RoomLeaveResponse,
    RoomListResponse,
    RoomPasswordResponse,
    RoomPlayersResponse,
    RoomStopResponse,
)

T = TypeVar("T")

# Endpoints
GAME_ROOM_CREATE = "core/game_room.php/create"
GAME_ROOM_LIST = "core/game_room.php/list"
GAME_ROOM_JOIN = "core/game_room.php/{room_id}/join"
GAME_ROOM_LEAVE = "core/game_room.php/leave"
GAME_ROOM_PLAYERS = "core/game_room.php/players"
GAME_ROOM_HEARTBEAT = "core/game_room.php/heartbeat"
GAME_ROOM_CURRENT = "core/game_room.php/current"
GAME_ROOM_STOP = "core/game_room.php/stop"
GAME_ROOM_KICK = "core/game_room.php/kick"
GAME_ROOM_PASSWORD = "core/game_room.php/password"


class Rooms:
    """Game room lifecycle and player management."""

    def __init__(self, client: Client) -> None:
        self._client = client

    def create(
        self,
        player_token: str,
        room_name: str,
        max_players: int = 4,
        password: Optional[str] = None,
        host_switch: bool = False,
        realtime: bool = False,
        player_data: Any = None,
        rules: Any = None,
        operation_id: Optional[str] = None,
    ) -> RoomCreateResponse:
        """Create a new game room.

        :param player_token: The host's player token.
        :param room_name: Name of the game room.
        :param max_players: Maximum players allowed (default 4).
        :param password: Optional room password.
        :param host_switch: Whether host switching is allowed.
        :param realtime: Whether the room supports realtime communication.
        :param player_data: Optional player data for the host.
        :param rules: Optional game rules for the room.
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_CREATE),
            {
                "room_name": room_name,
                "max_players": max_players,
                "password": password,
                "host_switch": host_switch,
                "realtime": realtime,
                "player_data": player_data,
                "rules": rules,
                "operation_id": resolve_operation_id(operation_id),
            },
            RoomCreateResponse,
            player_token=player_token
        )

    def list(
        self,
        search: Optional[str] = None,
        limit: Optional[int] = None,
        rules_cls: Optional[Type[T]] = None,
    ) -> RoomListResponse:
        """List available game rooms.

        :param rules_cls: Optional dataclass type for each room's ``rules``.
        """
        response = self._client.send(
            "POST",
            self._client.url(GAME_ROOM_LIST),
            {"search": search, "limit": limit},
            RoomListResponse,
        )
        _apply_type((r for r in response.rooms), "rules", rules_cls)
        return response

    def join(
        self,
        player_token: str,
        room_id: str,
        password: Optional[str] = None,
        player_data: Any = None,
        join_token: Optional[str] = None,
        operation_id: Optional[str] = None,
    ) -> RoomJoinResponse:
        """Join an existing game room.

        :param join_token: Optional invite join token — bypasses the password.
        :param operation_id: Exactly-once operation key — reuse one stable ID
            across your own retries and the server replays the committed join
            instead of failing or duplicating. A fresh random ID is generated
            per call when omitted.
        """
        body = {
            "password": password,
            "player_data": player_data,
            "join_token": join_token,
            "operation_id": resolve_operation_id(operation_id),
        }
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_JOIN.format(room_id=room_id)),
            body,
            RoomJoinResponse,
            player_token=player_token
        )

    def leave(self, player_token: str) -> RoomLeaveResponse:
        """Leave the current game room."""
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_LEAVE),
            None,
            RoomLeaveResponse,
            player_token=player_token
        )

    def get_players(
        self,
        player_token: str,
        data_cls: Optional[Type[T]] = None,
    ) -> RoomPlayersResponse:
        """Get the list of players in the current room.

        :param data_cls: Optional dataclass type for each player's ``player_data``.
        """
        response = self._client.send(
            "GET",
            self._client.url(GAME_ROOM_PLAYERS),
            None,
            RoomPlayersResponse,
            player_token=player_token
        )
        _apply_type((p for p in response.players), "player_data", data_cls)
        return response

    def heartbeat(self, player_token: str) -> HeartbeatResponse:
        """Send a heartbeat to maintain presence in the room."""
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_HEARTBEAT),
            None,
            HeartbeatResponse,
            player_token=player_token
        )

    def get_current(
        self,
        player_token: str,
        rules_cls: Optional[Type[T]] = None,
    ) -> CurrentRoomResponse:
        """Get detailed info about the current room incl. pending items.

        :param rules_cls: Optional dataclass type for the room's ``rules``.
        """
        response = self._client.send(
            "GET",
            self._client.url(GAME_ROOM_CURRENT),
            None,
            CurrentRoomResponse,
            player_token=player_token
        )
        if rules_cls is not None and response.room is not None:
            response.room.rules = _convert(response.room.rules, rules_cls)
        return response

    def stop(self, player_token: str) -> RoomStopResponse:
        """Stop the current game room and remove all its data (host only)."""
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_STOP),
            None,
            RoomStopResponse,
            player_token=player_token
        )

    def kick(self, player_token: str, player_id: int) -> RoomKickResponse:
        """Kick a player from the room (host only). Cannot kick yourself."""
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_KICK),
            {"player_id": player_id},
            RoomKickResponse,
            player_token=player_token
        )

    def update_password(
        self,
        player_token: str,
        password: Optional[str] = None,
    ) -> RoomPasswordResponse:
        """Update the room password (host only). Pass ``None`` to remove it."""
        return self._client.send(
            "POST",
            self._client.url(GAME_ROOM_PASSWORD),
            {"password": password},
            RoomPasswordResponse,
            player_token=player_token
        )

    def get_state_checkpoint_json(self, player_token: str) -> Any:
        """Get the latest durable room-state checkpoint as raw JSON."""
        from ...client import JsonResponse
        return self._client.send("GET", self._client.url("core/game_room.php/state/checkpoint"), None, JsonResponse,
                                 player_token=player_token)

    def save_state_checkpoint_json(self, player_token: str, body: dict) -> Any:
        """Write the latest durable room-state checkpoint as raw JSON."""
        from ...client import JsonResponse
        return self._client.send("POST", self._client.url("core/game_room.php/state/checkpoint"), body, JsonResponse,
                                 player_token=player_token)


def _convert(value: Any, cls: Type[T]) -> Any:
    if dataclasses.is_dataclass(cls) and isinstance(value, dict):
        return from_dict(cls, value)
    return value


def _apply_type(items: Any, attr: str, cls: Optional[Type[T]]) -> None:
    if cls is None:
        return
    for item in items:
        setattr(item, attr, _convert(getattr(item, attr), cls))
