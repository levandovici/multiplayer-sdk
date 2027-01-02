"""Main HTTP client for the Michitai Multiplayer API."""

from __future__ import annotations

import json
from typing import Any, Dict, Optional, Type, TypeVar

import requests

from ._serialization import from_dict, to_jsonable
from .api_response import ApiResponse
from .errors.logger import Logger
from .token_budget import TokenBudget

T = TypeVar("T", bound=ApiResponse)

DEFAULT_BASE_URL = "https://api.michitai.com/api"


class JsonResponse(ApiResponse):
    """The complete response object is available as data, including error details."""

    data: Optional[Dict[str, Any]] = None


class Client:
    """HTTP client for communicating with the Michitai Multiplayer API.

    Handles authentication, JSON serialization and error handling.

    :param api_token: Public API token for game identification.
    :param api_private_token: Private API token for admin operations (optional —
        omit it in shipped/game clients; admin calls then raise ``ValueError``).
    :param base_url: Base URL of the API (default ``https://api.michitai.com/api``).
    :param logger: Optional logger (see :class:`~.errors.ConsoleLogger`).
    :param timeout: Request timeout in seconds (default 30).
    :param session: Optional custom :class:`requests.Session`.
    :param debug_logging: Log full request/response bodies (default ``False`` —
        responses can contain credentials; keep off in production).
    """

    def __init__(
        self,
        api_token: str,
        api_private_token: str = "",
        base_url: str = DEFAULT_BASE_URL,
        logger: Optional[Logger] = None,
        timeout: float = 30.0,
        session: Optional[requests.Session] = None,
        debug_logging: bool = False,
    ) -> None:
        if api_token is None:
            raise ValueError("api_token is required")

        self._api_token = api_token
        self._api_private_token = api_private_token or ""
        self._base_url = base_url if base_url.endswith("/") else base_url + "/"
        self._logger = logger
        self._timeout = timeout
        self._session = session or requests.Session()
        self._debug_logging = debug_logging
        self.token_budget = TokenBudget()

        # Service facades (imported lazily to avoid circular imports)
        from .games.games import Games
        from .leaderboard.leaderboard import Leaderboard
        from .matchmaking.matchmaking import Matchmaking
        from .matchmaking.requests.requests import MatchmakingRequests
        from .moderation.moderation import Moderation
        from .players.players import Players
        from .rooms.actions.actions import Actions
        from .regions.regions import Regions
        from .rooms.rooms import Rooms
        from .rooms.updates.updates import Updates
        from .time.time import Time
        from .liveops.liveops import LiveOps
        from .saves.saves import Saves
        from .growth.growth import Growth
        from .analytics.analytics import Analytics
        from .logic.logic import Logic

        self.players = Players(self)
        self.rooms = Rooms(self)
        self.actions = Actions(self)
        self.updates = Updates(self)
        self.matchmaking = Matchmaking(self)
        self.matchmaking_requests = MatchmakingRequests(self)
        self.leaderboard = Leaderboard(self)
        self.games = Games(self)
        self.time = Time(self)
        self.moderation = Moderation(self)
        self.regions = Regions(self)
        self.liveops = LiveOps(self)
        self.saves = Saves(self)
        self.growth = Growth(self)
        self.analytics = Analytics(self)
        self.logic = Logic(self)

    @property
    def api_token(self) -> str:
        return self._api_token

    def url(self, endpoint: str, extra: str = "") -> str:
        """Build a URL for an API endpoint.

        Credentials are never placed in the URL — they are sent as headers
        by :meth:`send`. ``extra`` may start with ``?`` or ``&``.
        """
        if endpoint.startswith("/"):
            base = self._base_url[:-5] if self._base_url.endswith("/api/") else self._base_url.rstrip("/")
            target = f"{base}{endpoint}"
        else:
            target = f"{self._base_url}{endpoint}"
        normalized = extra.lstrip("?&")
        if normalized:
            return f"{target}?{normalized}"
        return target

    # Game home. Omit the player token only for lookup_manifest.
    def dvs(self, body: Dict[str, Any], player_token: Optional[str] = None) -> JsonResponse:
        return self.send("POST", self.url("/api/module/dvs"), body, JsonResponse,
                         player_token=player_token)

    def capabilities(self) -> JsonResponse:
        """Probe optional features advertised by the authenticated game home. Older homes may return 404."""
        return self.send("GET", self.url("core/capabilities.php"), None, JsonResponse)

    def get_room_state_checkpoint(self, player_token: str) -> JsonResponse:
        return self.send("GET", self.url("core/game_room.php/state/checkpoint"), None, JsonResponse,
                         player_token=player_token)

    def save_room_state_checkpoint(self, player_token: str, body: Dict[str, Any]) -> JsonResponse:
        return self.send("POST", self.url("core/game_room.php/state/checkpoint"), body, JsonResponse,
                         player_token=player_token)

    def create_mre_room(self, player_token: str, body: Dict[str, Any]) -> JsonResponse:
        return self.send("POST", self.url("module/net.php/create"), body, JsonResponse,
                         player_token=player_token)

    def join_mre_room(self, player_token: str, body: Dict[str, Any]) -> JsonResponse:
        return self.send("POST", self.url("module/net.php/join"), body, JsonResponse,
                         player_token=player_token)

    def issue_mre_connect_ticket(self, player_token: str, body: Dict[str, Any]) -> JsonResponse:
        return self.send("POST", self.url("module/net.php/ticket"), body, JsonResponse,
                         player_token=player_token)

    # Central only. Never ship the private token in a game.
    def manage_dvs_manifest(self, body: Dict[str, Any]) -> JsonResponse:
        return self.send("POST", self.url("/api/module/dvs/manifest"), body, JsonResponse,
                         use_private_token=True)

    def send(
        self,
        method: str,
        url: str,
        body: Any = None,
        response_cls: Type[T] = ApiResponse,  # type: ignore[assignment]
        *,
        player_token: Optional[str] = None,
        use_private_token: bool = False,
        extra_headers: Optional[Dict[str, str]] = None,
        raw_json: Optional[str] = None,
    ) -> T:
        """Send an HTTP request and deserialize the JSON response.

        Never raises for API-level failures — check ``response.success`` and
        ``response.error``/``response.error_type`` instead.

        :param player_token: Player token, sent as ``X-Game-Player-Token``.
        :param use_private_token: Send the admin ``X-Api-Private-Token`` header.
        :param extra_headers: Additional endpoint-specific headers. Credentials
            must use headers rather than URL parameters.
        :param raw_json: Exact JSON document to send instead of serializing
            ``body``. Used by APIs whose payload must preserve representation,
            such as player saves.
        """
        payload = to_jsonable(body) if body is not None else None
        headers: Dict[str, str] = {"X-Api-Token": self._api_token}
        if player_token is not None:
            headers["X-Game-Player-Token"] = player_token
        if use_private_token:
            if not self._api_private_token:
                raise ValueError(
                    "Admin operations require api_private_token — construct "
                    "Client with the private key (server-side tooling only)"
                )
            headers["X-Api-Private-Token"] = self._api_private_token
        if extra_headers:
            headers.update(extra_headers)
        if raw_json is not None and not any(k.lower() == "content-type" for k in headers):
            headers["Content-Type"] = "application/json"

        request_kwargs: Dict[str, Any] = {
            "headers": headers,
            "timeout": self._timeout,
        }
        if raw_json is not None:
            request_kwargs["data"] = raw_json
        else:
            request_kwargs["json"] = payload

        try:
            res = self._session.request(method.upper(), url, **request_kwargs)
            text = res.text
        except requests.RequestException as exc:
            if self._logger:
                self._logger.error(f"HTTP request failed: {exc}")
            return self._error_response(response_cls, f"Request failed: {exc}")

        if self._logger and self._debug_logging:
            self._logger.log(f"API Response: {text}")

        try:
            data = json.loads(text) if text else {}
        except (json.JSONDecodeError, ValueError) as exc:
            if self._logger:
                self._logger.warn(
                    f"JSON deserialization error. Raw: {text}. Exception: {exc}"
                    if self._debug_logging
                    else f"JSON deserialization error. Exception: {exc}"
                )
            return self._error_response(response_cls, "Failed to deserialize response")

        if not isinstance(data, dict):
            data = {"data": data}

        self.token_budget.update_from_headers(getattr(res, "headers", {}) or {})
        response = from_dict(response_cls, data)
        if isinstance(response, JsonResponse):
            response.data = data
        response.token_budget = TokenBudget(**self.token_budget.snapshot())
        if hasattr(response, "http_status"):
            response.http_status = int(getattr(res, "status_code", 0) or 0)
        if hasattr(response, "etag"):
            response.etag = (getattr(res, "headers", {}) or {}).get("ETag")

        if not response.success and text and self._logger:
            self._logger.error(f"API Error: {response.error or 'Unknown error'}")

        return response

    @staticmethod
    def _error_response(response_cls: Type[T], message: str) -> T:
        try:
            response = from_dict(response_cls, {})
        except TypeError:
            response = response_cls()  # type: ignore[call-arg]
        response.success = False
        response.error = message
        return response

    def close(self) -> None:
        """Close the underlying HTTP session."""
        self._session.close()

    def __enter__(self) -> "Client":
        return self

    def __exit__(self, *exc_info: Any) -> None:
        self.close()
