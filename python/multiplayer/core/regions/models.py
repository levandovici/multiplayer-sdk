"""Models for the region discovery API (``core/discover.php``)."""

from __future__ import annotations

import enum
from dataclasses import dataclass, field
from typing import ClassVar, List, Optional, Type

from ...api_response import ApiResponse
from ...errors.enums import CommonError


@dataclass
class RealtimeEndpoint:
    """Realtime (WS/UDP) endpoint advertised by a service node."""

    host: str = ""
    port: int = 443
    protocol: str = "wss"
    udp_port: Optional[int] = None


@dataclass
class ServiceNode:
    """One enabled API region from the discovery directory."""

    region: str = ""
    label: str = ""
    api_url: str = ""
    realtime: Optional[RealtimeEndpoint] = None


@dataclass
class DiscoverResponse(ApiResponse):
    """Enabled service nodes plus the server's geo suggestion."""

    error_enum: ClassVar[Type[enum.Enum]] = CommonError

    nodes: List[ServiceNode] = field(default_factory=list)
    suggested_region: Optional[str] = None


@dataclass
class RouteCandidate:
    """One typed routing candidate. Compatibility mode emits only the home."""

    type: str = ""
    region: str = ""
    api_url: Optional[str] = None
    realtime: Optional[RealtimeEndpoint] = None
    eligible: bool = False
    reason: str = ""


@dataclass
class RoutingDecision:
    """Additive discovery-v2 typed routing decision."""

    version: int = 0
    project_id: int = 0
    allocation_revision: Optional[int] = None
    expires_at: str = ""
    mode: str = ""
    primary: Optional[RouteCandidate] = None
    candidates: List[RouteCandidate] = field(default_factory=list)
    capabilities: List[str] = field(default_factory=list)


@dataclass
class GameNodeResponse(ApiResponse):
    """Result of ``POST core/discover.php`` with ``X-Api-Token`` — the node a game is pinned to."""

    error_enum: ClassVar[Type[enum.Enum]] = CommonError

    region: Optional[str] = None
    node: Optional[ServiceNode] = None
    routing: Optional[RoutingDecision] = None
    capabilities: List[str] = field(default_factory=list)

@dataclass
class RouteRefresh:
    """Server acknowledgement for a presented allocation generation."""

    presented_allocation_revision: int = 0
    status: str = ""


@dataclass
class RouteRefreshResponse(ApiResponse):
    """Result of the central compatibility route refresh resolver."""

    error_enum: ClassVar[Type[enum.Enum]] = CommonError

    routing: Optional[RoutingDecision] = None
    refresh: Optional[RouteRefresh] = None
    capabilities: List[str] = field(default_factory=list)
