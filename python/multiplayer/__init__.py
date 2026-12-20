"""Official Python SDK for the Michitai Multiplayer API (api.michitai.com).

Quick start::

    from multiplayer import Client

    client = Client("YOUR_API_TOKEN", "YOUR_PRIVATE_TOKEN")

    reg = client.players.register("PlayerOne", {"level": 1})
    player_token = reg.private_key

    room = client.rooms.create(player_token, "Lobby 1", max_players=4)
    print(room.room_id)
"""

from .analytics import Analytics, AnalyticsFlushResult, CapabilitiesResponse, FlushStatus, TrackResult
from .api_response import ApiResponse, BanInfo, SuccessResponse
from .client import Client
from .errors import (
    CommonError,
    ConsoleLogger,
    Logger,
    convert_to_enum,
    get_error_message,
)
from .games import Games
from .leaderboard import Leaderboard
from .liveops import LiveOps
from .growth import Growth
from .matchmaking import Matchmaking, MatchmakingRequests
from .moderation import Moderation
from .operations import OPERATION_ID_LENGTH, generate_operation_id
from .players import BanTime, Players, is_banned
from .regions import (
    DiscoverResponse, GameNodeResponse, RealtimeEndpoint, Regions, RouteCandidate,
    RoutingDecision, RouteRefresh, RouteRefreshResponse, ServiceNode, resolution_capabilities, supports_route_capability,
)
from .rooms import Rooms, RoomTargetPlayers
from .rooms.actions import Actions, RoomActionStatus, RoomCompleteActionStatus
from .rooms.realtime import (
    Realtime,
    RealtimeRecovery,
    RealtimeRecoveryContext,
    RealtimeRecoveryError,
    RoomTargetPlayer,
    realtime_server_url,
)
from .rooms.updates import Updates
from .saves import PlayerSaveResponse, Saves
from .time import Time

__version__ = "1.4.0a1"

__all__ = [
    "Client",
    "Analytics",
    "AnalyticsFlushResult",
    "CapabilitiesResponse",
    "FlushStatus",
    "TrackResult",
    "ApiResponse",
    "BanInfo",
    "SuccessResponse",
    "TokenBudget",
    "CommonError",
    "ConsoleLogger",
    "Logger",
    "convert_to_enum",
    "get_error_message",
    "Games",
    "Leaderboard",
    "LiveOps",
    "Growth",
    "Matchmaking",
    "MatchmakingRequests",
    "Moderation",
    "OPERATION_ID_LENGTH",
    "generate_operation_id",
    "Players",
    "BanTime",
    "is_banned",
    "Rooms",
    "RoomTargetPlayers",
    "Actions",
    "RoomActionStatus",
    "RoomCompleteActionStatus",
    "Realtime",
    "RealtimeRecovery",
    "RealtimeRecoveryContext",
    "RealtimeRecoveryError",
    "RoomTargetPlayer",
    "realtime_server_url",
    "Updates",
    "PlayerSaveResponse",
    "Saves",
    "Time",
    "Regions",
    "DiscoverResponse",
    "GameNodeResponse",
    "ServiceNode",
    "RealtimeEndpoint",
    "RouteCandidate",
    "RoutingDecision", "RouteRefresh", "RouteRefreshResponse",
    "resolution_capabilities",
    "supports_route_capability",
    "__version__",
]
from .token_budget import TokenBudget
