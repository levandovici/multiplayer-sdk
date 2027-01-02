"""Optional module layer for the Michitai Multiplayer Python SDK (``/api/module/*``)."""

from __future__ import annotations

from ..client import Client
from .analytics import Analytics, AnalyticsFlushResult, CapabilitiesResponse, FlushStatus, TrackResult
from .dvs import Dvs
from .growth import Growth
from .liveops import LiveOps
from .logic import Logic
from .moderation import CensorResponse, Moderation
from .realtime import (
    Realtime, RealtimeRecovery, RealtimeRecoveryContext, RealtimeRecoveryError,
    RoomTargetPlayer, realtime_server_url,
)
from .realtime.mre import MreApi
from .saves import PlayerSaveResponse, Saves


class ModuleClient:
    """Optional module facades bound to a :class:`~multiplayer.client.Client`."""

    def __init__(self, client: Client) -> None:
        self.client = client
        self.analytics = Analytics(client)
        self.dvs = Dvs(client)
        self.growth = Growth(client)
        self.liveops = LiveOps(client)
        self.logic = Logic(client)
        self.moderation = Moderation(client)
        self.mre = MreApi(client)
        self.saves = Saves(client)


def attach_modules(client: Client) -> Client:
    """Attach optional module facades directly onto a client instance."""
    client.analytics = Analytics(client)  # type: ignore[attr-defined]
    client.dvs_api = Dvs(client)  # type: ignore[attr-defined]
    client.growth = Growth(client)  # type: ignore[attr-defined]
    client.liveops = LiveOps(client)  # type: ignore[attr-defined]
    client.logic = Logic(client)  # type: ignore[attr-defined]
    client.moderation = Moderation(client)  # type: ignore[attr-defined]
    client.mre = MreApi(client)  # type: ignore[attr-defined]
    client.saves = Saves(client)  # type: ignore[attr-defined]
    return client


__all__ = [
    "ModuleClient", "attach_modules",
    "Analytics", "AnalyticsFlushResult", "CapabilitiesResponse", "FlushStatus", "TrackResult",
    "Dvs", "Growth", "LiveOps", "Logic", "CensorResponse", "Moderation",
    "MreApi", "Realtime", "RealtimeRecovery", "RealtimeRecoveryContext", "RealtimeRecoveryError",
    "RoomTargetPlayer", "realtime_server_url",
    "PlayerSaveResponse", "Saves",
]
