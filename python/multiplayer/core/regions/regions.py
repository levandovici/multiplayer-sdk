"""Region discovery & game resolution.

``client.regions.list()`` returns every enabled service node plus the
server's geo guess. A game is pinned to exactly one node — chosen when the
API key is created; ``client.regions.resolve_game(api_key)`` asks the
directory which node hosts the game. Player accounts live on that node
only and never roam — pin the client's base URL to it.
"""

from __future__ import annotations

import re
from typing import Iterable, List, Optional
from urllib.parse import quote

from ...client import Client
from .models import DiscoverResponse, GameNodeResponse, RouteRefreshResponse

DISCOVER = "core/discover.php"
ROUTE = "core/route.php"
DISCOVERY_V2_CAPABILITIES = ("discovery_v2", "route_refresh")


def normalize_capabilities(capabilities: Iterable[str]) -> List[str]:
    """Normalize the bounded declarative capability list."""
    if isinstance(capabilities, str):
        capabilities = [capabilities]
    normalized = []
    seen = set()
    for raw in list(capabilities)[:16]:
        if not isinstance(raw, str):
            continue
        capability = raw.strip().lower()
        if re.fullmatch(r"[a-z0-9_]{1,40}", capability) is None:
            continue
        if capability not in seen:
            seen.add(capability)
            normalized.append(capability)
    return normalized


def resolution_capabilities(resolution: GameNodeResponse) -> List[str]:
    """Return normalized capabilities echoed by the central authority."""
    return normalize_capabilities(getattr(resolution, "capabilities", []) or [])


def supports_route_capability(resolution: GameNodeResponse, capability: str) -> bool:
    """Whether the central authority enabled a capability for this resolution."""
    return capability.strip().lower() in resolution_capabilities(resolution)


class Regions:
    """Discover service nodes and resolve a game's pinned node."""

    def __init__(self, client: Client) -> None:
        self._client = client

    def list(self) -> DiscoverResponse:
        """Fetch the enabled service-node directory."""
        return self._client.send("GET", self._client.url(DISCOVER), None, DiscoverResponse)

    def resolve_game(
        self,
        api_key: str,
        *,
        route_version: Optional[int] = None,
        capabilities: Optional[Iterable[str]] = None,
    ) -> GameNodeResponse:
        """Resolve which node hosts a game.

        Point every subsequent REST and realtime call at the returned
        node's ``api_url``: the game's players, rooms and leaderboards
        exist only there, and other nodes answer 421 with a
        ``home_api_url`` hint for the same resolution.

        :param api_key: the game's public api_key.
        :return: :class:`GameNodeResponse` — region code plus pinned node.
        Set ``route_version=2`` for additive typed routing and capability detection.
        """
        # The client attaches X-Api-Token on every request — POST with no
        # query string; the key never travels in a URL. Preserve the legacy
        # scalar body unless typed routing is explicitly requested.
        body = api_key
        if route_version == 2:
            body = {
                "route_version": 2,
                "capabilities": normalize_capabilities(
                    capabilities if capabilities is not None else DISCOVERY_V2_CAPABILITIES
                ),
            }
        response = self._client.send("POST", self._client.url(DISCOVER), body, GameNodeResponse)
        if response.routing is not None:
            response.capabilities = normalize_capabilities(response.routing.capabilities)
        return response


    def refresh_route(
        self,
        api_key: str,
        *,
        allocation_revision: Optional[int] = None,
        routing: Optional[object] = None,
        capabilities: Optional[Iterable[str]] = None,
    ) -> RouteRefreshResponse:
        """Refresh a discovery-v2 compatibility route generation."""
        if allocation_revision is None:
            allocation_revision = getattr(routing, "allocation_revision", None)
        if not isinstance(allocation_revision, int) or allocation_revision < 0:
            raise ValueError("allocation_revision is required")
        body = {
            "route_version": 2,
            "allocation_revision": allocation_revision,
            "capabilities": normalize_capabilities(
                capabilities if capabilities is not None else DISCOVERY_V2_CAPABILITIES
            ),
        }
        response = self._client.send("POST", self._client.url(ROUTE), body, RouteRefreshResponse)
        if response.routing is not None:
            response.capabilities = normalize_capabilities(response.routing.capabilities)
        return response
