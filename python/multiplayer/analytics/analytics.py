"""Memory-only gameplay analytics batching for schema-1 preview homes."""

from __future__ import annotations

import json
import re
import uuid
from dataclasses import dataclass
from datetime import datetime, timezone
from typing import Callable, List, Optional

from .models import (
    AnalyticsFlushResult,
    AnalyticsReceiptResponse,
    CapabilitiesResponse,
    FlushStatus,
    TrackResult,
)

CAPABILITIES = "core/capabilities.php"
EVENTS_BATCH = "/api/module/analytics/batch"
ANALYTICS_BATCH_MAX_BYTES = 65536
ANALYTICS_BATCH_MAX_EVENTS = 25
ANALYTICS_CLIENT_EVENTS = frozenset({
    "session_started", "session_ended", "tutorial_started", "tutorial_completed",
    "level_started", "level_completed", "room_joined", "room_left",
    "match_started", "match_ended",
})

_UUID_V4 = re.compile(r"\A[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}\Z")
_REQUEST_ID = re.compile(r"\A[0-9a-f]{32}\Z")
_DUMMY_BATCH_ID = "00000000-0000-4000-8000-000000000000"


@dataclass
class _QueuedEvent:
    wire: dict
    timestamp: int


class Analytics:
    """Explicit, memory-only analytics queue for one signed-in player.

    Collection is disabled until :meth:`initialize` succeeds. There is no disk
    persistence, background worker or automatic retry. After an ambiguous flush
    failure the exact batch and event identifiers are retained so the game can
    deliberately replay the same payload.
    """

    def __init__(
        self,
        client,
        *,
        clock: Optional[Callable[[], datetime]] = None,
        id_factory: Optional[Callable[[], uuid.UUID]] = None,
    ) -> None:
        self._client = client
        self._clock = clock or (lambda: datetime.now(timezone.utc))
        self._id_factory = id_factory or uuid.uuid4
        self._events: List[_QueuedEvent] = []
        self._pending: Optional[dict] = None
        self._player_token: Optional[str] = None
        self._capacity = 0
        self._max_bytes = 0
        self._paused = False

    @property
    def enabled(self) -> bool:
        return self._player_token is not None

    @property
    def count(self) -> int:
        return len(self._events)

    def probe_capabilities(self) -> CapabilitiesResponse:
        """Probe optional home features. A missing older route is simply unsuccessful."""
        return self._client.send("GET", self._client.url(CAPABILITIES), None, CapabilitiesResponse)

    def initialize(self, player_token: str, permission: bool) -> bool:
        """Enable collection only after explicit permission and a schema-1 capability."""
        self.shutdown()
        if not permission or not player_token or not player_token.strip():
            return False
        response = self.probe_capabilities()
        features = response.features if response.success and isinstance(response.features, dict) else {}
        feature = features.get("analytics_batch")
        limits = feature.get("limits") if isinstance(feature, dict) else None
        if not isinstance(limits, dict):
            return False
        try:
            schema = int(feature.get("schema", 0))
            max_events = int(limits.get("max_events", 0))
            max_bytes = int(limits.get("max_batch_bytes", 0))
        except (TypeError, ValueError):
            return False
        if response.http_status != 200 or response.schema != 1 or schema != 1 or max_events <= 0 or max_bytes <= 0:
            return False
        self._capacity = min(ANALYTICS_BATCH_MAX_EVENTS, max_events)
        self._max_bytes = min(ANALYTICS_BATCH_MAX_BYTES, max_bytes)
        self._player_token = player_token
        return True

    def track(self, name: str, session_id: Optional[str] = None, occurred_at: Optional[datetime] = None) -> TrackResult:
        """Queue one allowlisted gameplay event with the fixed schema-1 desktop properties."""
        if not self.enabled:
            return TrackResult.DISABLED
        if self._paused:
            return TrackResult.PAUSED
        if len(self._events) >= self._capacity:
            return TrackResult.FULL
        if name not in ANALYTICS_CLIENT_EVENTS:
            return TrackResult.INVALID_EVENT

        session = str(self._id_factory()) if session_id is None else session_id
        if not _UUID_V4.fullmatch(session):
            return TrackResult.INVALID_SESSION

        moment = occurred_at or self._clock()
        if not isinstance(moment, datetime):
            return TrackResult.INVALID_TIME
        if moment.tzinfo is None:
            moment = moment.replace(tzinfo=timezone.utc)
        moment = moment.astimezone(timezone.utc)
        timestamp = int(moment.timestamp())
        wire = {
            "event_id": str(self._id_factory()),
            "session_id": session,
            "name": name,
            "occurred_at": moment.strftime("%Y-%m-%dT%H:%M:%SZ"),
            "properties": {"platform": "desktop"},
        }
        if not _UUID_V4.fullmatch(wire["event_id"]):
            return TrackResult.INVALID_EVENT

        self._events.append(_QueuedEvent(wire, timestamp))
        probe = {
            "schema": 1,
            "batch_id": _DUMMY_BATCH_ID,
            "events": [item.wire for item in self._events],
        }
        if len(json.dumps(probe).encode("utf-8")) <= self._max_bytes:
            return TrackResult.QUEUED
        self._events.pop()
        return TrackResult.TOO_LARGE

    def track_session_started(self, session_id: Optional[str] = None, occurred_at: Optional[datetime] = None) -> TrackResult:
        """Queue the canonical session-start event."""
        return self.track("session_started", session_id, occurred_at)

    def _remove_batch(self) -> None:
        if self._pending is not None:
            del self._events[:len(self._pending["events"])]
            self._pending = None

    def _now_seconds(self) -> int:
        moment = self._clock()
        if moment.tzinfo is None:
            moment = moment.replace(tzinfo=timezone.utc)
        return int(moment.timestamp())

    @staticmethod
    def _expired(item: _QueuedEvent, now: int) -> bool:
        return item.timestamp < now - 86400 or item.timestamp > now + 300

    def flush(self) -> AnalyticsFlushResult:
        """Attempt one batch. Ambiguous failures retain identical contents and IDs."""
        if not self.enabled:
            return AnalyticsFlushResult(FlushStatus.DISABLED)
        if self._paused:
            return AnalyticsFlushResult(FlushStatus.PAUSED)
        if not self._events:
            return AnalyticsFlushResult(FlushStatus.EMPTY)

        now = self._now_seconds()
        if self._pending is not None:
            pending_count = len(self._pending["events"])
            if any(self._expired(item, now) for item in self._events[:pending_count]):
                self._remove_batch()
                return AnalyticsFlushResult(FlushStatus.EXPIRED)
        else:
            before = len(self._events)
            self._events = [item for item in self._events if not self._expired(item, now)]
            if len(self._events) != before:
                return AnalyticsFlushResult(FlushStatus.EXPIRED)
            if not self._events:
                return AnalyticsFlushResult(FlushStatus.EMPTY)
            self._pending = {
                "schema": 1,
                "batch_id": str(self._id_factory()),
                "events": [item.wire for item in self._events],
            }
            if not _UUID_V4.fullmatch(self._pending["batch_id"]):
                self._pending = None
                return AnalyticsFlushResult(FlushStatus.UNAVAILABLE)

        response = self._client.send(
            "POST",
            self._client.url(EVENTS_BATCH),
            self._pending,
            AnalyticsReceiptResponse,
            player_token=self._player_token,
        )
        return self._handle(response)

    def _handle(self, response: AnalyticsReceiptResponse) -> AnalyticsFlushResult:
        status = FlushStatus.UNAVAILABLE
        if response.http_status == 202:
            counts_valid = (isinstance(response.accepted, int) and not isinstance(response.accepted, bool)
                            and isinstance(response.duplicates, int) and not isinstance(response.duplicates, bool))
            if (response.success and counts_valid and response.accepted >= 0 and response.duplicates >= 0
                    and response.accepted + response.duplicates == len(self._pending["events"])
                    and _REQUEST_ID.fullmatch(response.request_id or "")):
                accepted = response.accepted
                duplicates = response.duplicates
                request_id = response.request_id
                self._remove_batch()
                return AnalyticsFlushResult(
                    FlushStatus.ACCEPTED,
                    http_status=response.http_status,
                    request_id=request_id,
                    accepted=accepted,
                    duplicates=duplicates,
                )
        elif response.http_status == 429:
            if response.code == "player_token_cap":
                status = FlushStatus.PLAYER_CAP
            elif response.code == "token_quota_exceeded":
                status = FlushStatus.OWNER_QUOTA
            else:
                status = FlushStatus.THROTTLED
        elif response.http_status in (401, 421, 403, 404):
            status = FlushStatus.REFRESH_HOME if response.http_status in (401, 421) else FlushStatus.DISABLED
            self.shutdown()
        elif response.http_status in (400, 413, 422) or (
            response.http_status == 409 and response.code in ("batch_conflict", "event_conflict")
        ):
            self._remove_batch()
            status = FlushStatus.REJECTED

        return AnalyticsFlushResult(
            status,
            http_status=response.http_status,
            code=response.code or "",
            request_id=response.request_id or "",
            retry_after=max(0, response.retry_after or 0),
        )

    def pause(self) -> None:
        """Pause local collection and flushing. Synchronous transport has no cancellable in-flight call."""
        self._paused = True

    def resume(self) -> None:
        self._paused = False

    def shutdown(self) -> None:
        """Forget the identity and queued data immediately."""
        self._events.clear()
        self._pending = None
        self._player_token = None
        self._paused = False
