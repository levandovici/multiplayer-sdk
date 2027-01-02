"""Typed models for gameplay analytics preview responses."""

from __future__ import annotations

import enum
from dataclasses import dataclass, field
from typing import Any, Dict

from ...api_response import ApiResponse


@dataclass
class CapabilitiesResponse(ApiResponse):
    """Optional features advertised by the authenticated game home."""

    schema: int = 0
    features: Dict[str, Any] = field(default_factory=dict)


@dataclass
class AnalyticsReceiptResponse(ApiResponse):
    """Durable analytics batch receipt or typed refusal."""

    accepted: int = 0
    duplicates: int = 0
    request_id: str = ""
    code: str = ""
    retry_after: int = 0


class TrackResult(str, enum.Enum):
    DISABLED = "disabled"
    PAUSED = "paused"
    INVALID_EVENT = "invalid_event"
    INVALID_SESSION = "invalid_session"
    INVALID_TIME = "invalid_time"
    FULL = "full"
    TOO_LARGE = "too_large"
    QUEUED = "queued"


class FlushStatus(str, enum.Enum):
    DISABLED = "disabled"
    PAUSED = "paused"
    EMPTY = "empty"
    EXPIRED = "expired"
    ACCEPTED = "accepted"
    PLAYER_CAP = "player_cap"
    OWNER_QUOTA = "owner_quota"
    THROTTLED = "throttled"
    REJECTED = "rejected"
    UNAVAILABLE = "unavailable"
    REFRESH_HOME = "refresh_home"


@dataclass
class AnalyticsFlushResult:
    """Outcome of one flush attempt. No automatic retry is performed."""

    status: FlushStatus
    http_status: int = 0
    code: str = ""
    request_id: str = ""
    retry_after: int = 0
    accepted: int = 0
    duplicates: int = 0
