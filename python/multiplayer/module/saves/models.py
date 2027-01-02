"""Typed models for player-save responses."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Dict, Optional

from ...api_response import ApiResponse


@dataclass
class PlayerSaveResponse(ApiResponse):
    """One conditional player-save read or write result.

    ``etag`` is the complete quoted validator returned by the server. Pass it
    unchanged to :meth:`Saves.update`. ``payload`` is populated only by reads.
    ``is_version_conflict`` identifies a rejected create or stale update.
    """

    version: int = 0
    payload: Dict[str, Any] = field(default_factory=dict)
    code: Optional[str] = None
    request_id: Optional[str] = None

    @property
    def is_version_conflict(self) -> bool:
        """True when the server rejected the precondition with HTTP 412."""
        return self.http_status == 412 or self.error == "save_version_conflict"
