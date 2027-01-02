"""Core layer for the Michitai Multiplayer Python SDK (``/api/core/*``)."""

from __future__ import annotations

from typing import Any, Optional

from ..client import Client
from ..errors.logger import Logger
from .friends import Friends
from .games import Games
from .leaderboard import Leaderboard
from .matchmaking import Matchmaking, MatchmakingRequests
from .moderation import NameRules, text_filter, validate_name
from .players import BanTime, Players, is_banned
from .regions import (
    DiscoverResponse, GameNodeResponse, RealtimeEndpoint, Regions, RouteCandidate,
    RoutingDecision, RouteRefresh, RouteRefreshResponse, ServiceNode,
    resolution_capabilities, supports_route_capability,
)
from .rooms import Rooms, RoomTargetPlayers
from .rooms.actions import Actions, RoomActionStatus, RoomCompleteActionStatus
from .rooms.updates import Updates
from .time import Time


class CoreClient(Client):
    """HTTP client wired with Core (``/api/core/*``) service facades only."""

    def __init__(
        self,
        api_token: str,
        api_private_token: str = "",
        base_url: str = "https://api.michitai.com/api",
        logger: Optional[Logger] = None,
        timeout: float = 30.0,
        session: Optional[Any] = None,
        debug_logging: bool = False,
    ) -> None:
        super().__init__(
            api_token,
            api_private_token=api_private_token,
            base_url=base_url,
            logger=logger,
            timeout=timeout,
            session=session,
            debug_logging=debug_logging,
        )
        self.players = Players(self)
        self.rooms = Rooms(self)
        self.actions = Actions(self)
        self.updates = Updates(self)
        self.matchmaking = Matchmaking(self)
        self.matchmaking_requests = MatchmakingRequests(self)
        self.leaderboard = Leaderboard(self)
        self.games = Games(self)
        self.friends = Friends(self)
        self.time = Time(self)
        self.regions = Regions(self)


__all__ = [
    "CoreClient",
    "Friends", "Games", "Leaderboard", "Matchmaking", "MatchmakingRequests",
    "NameRules", "validate_name", "text_filter",
    "BanTime", "Players", "is_banned",
    "DiscoverResponse", "GameNodeResponse", "RealtimeEndpoint", "Regions", "RouteCandidate",
    "RoutingDecision", "RouteRefresh", "RouteRefreshResponse", "ServiceNode",
    "resolution_capabilities", "supports_route_capability",
    "Rooms", "RoomTargetPlayers", "Actions", "RoomActionStatus", "RoomCompleteActionStatus",
    "Updates", "Time",
]
