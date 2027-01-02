"""Official Python SDK for the Michitai Multiplayer API (api.michitai.com).

Three-layer architecture:
    - ``multiplayer``: shared transport (``Client``), errors, token budget, operation IDs.
    - ``multiplayer.core``: ``CoreClient`` and ``/api/core/*`` services.
    - ``multiplayer.module``: ``ModuleClient`` and optional ``/api/module/*`` services.
    - ``MultiplayerClient``: convenience umbrella attaching both core and module facades.
"""

from __future__ import annotations

from typing import Any, Optional

from .api_response import ApiResponse, BanInfo, SuccessResponse
from .client import Client
from .core import (
    Actions,
    BanTime,
    CoreClient,
    DiscoverResponse,
    Friends,
    GameNodeResponse,
    Games,
    Leaderboard,
    Matchmaking,
    MatchmakingRequests,
    NameRules,
    Players,
    RealtimeEndpoint,
    Regions,
    RoomActionStatus,
    RoomCompleteActionStatus,
    RoomTargetPlayers,
    Rooms,
    RouteCandidate,
    RouteRefresh,
    RouteRefreshResponse,
    RoutingDecision,
    ServiceNode,
    Time,
    Updates,
    is_banned,
    resolution_capabilities,
    supports_route_capability,
    text_filter,
    validate_name,
)
from .errors import (
    CommonError,
    ConsoleLogger,
    Logger,
    convert_to_enum,
    get_error_message,
)
from .module import (
    Analytics,
    AnalyticsFlushResult,
    CapabilitiesResponse,
    CensorResponse,
    Dvs,
    FlushStatus,
    Growth,
    LiveOps,
    Logic,
    Moderation,
    ModuleClient,
    MreApi,
    PlayerSaveResponse,
    Realtime,
    RealtimeRecovery,
    RealtimeRecoveryContext,
    RealtimeRecoveryError,
    RoomTargetPlayer,
    Saves,
    TrackResult,
    attach_modules,
    realtime_server_url,
)
from .operations import OPERATION_ID_LENGTH, generate_operation_id
from .token_budget import TokenBudget


class MultiplayerClient(CoreClient):
    """Convenience umbrella client attaching both Core and Module service facades."""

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
        attach_modules(self)


__version__ = "2.2.0"

__all__ = [
    "Client",
    "CoreClient",
    "ModuleClient",
    "MultiplayerClient",
    "attach_modules",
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
    "Dvs",
    "Friends",
    "Games",
    "Leaderboard",
    "LiveOps",
    "Logic",
    "Growth",
    "Matchmaking",
    "MatchmakingRequests",
    "CensorResponse",
    "Moderation",
    "MreApi",
    "NameRules",
    "validate_name",
    "text_filter",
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
    "RoutingDecision",
    "RouteRefresh",
    "RouteRefreshResponse",
    "resolution_capabilities",
    "supports_route_capability",
    "__version__",
]
