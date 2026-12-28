"""Response models for Backend Logic and platform DVS status."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Dict, Optional

from ..api_response import ApiResponse


@dataclass
class LogicResponse(ApiResponse):
    """Response envelope for ``POST /api/logic.php/{query,command,status}``."""

    code: Optional[str] = None
    name: Optional[str] = None
    operation_id: Optional[str] = None
    status: Optional[str] = None
    contract: Optional[int] = None
    generation: Optional[int] = None
    release_id: Optional[str] = None
    versions: Dict[str, int] = field(default_factory=dict)
    data: Optional[Dict[str, Any]] = None
    replayed: bool = False
    charged: bool = False
    charge_units: int = 0
    charge_period: Optional[str] = None
    retry_after: int = 0
    http_status: int = 0

    @property
    def is_stale_contract(self) -> bool:
        return self.http_status == 409 and (self.code == "stale_contract" or self.error == "stale_contract")

    @property
    def is_version_conflict(self) -> bool:
        return self.http_status == 409 and (self.code == "version_conflict" or self.error == "version_conflict")

    @property
    def is_direct_access_disabled(self) -> bool:
        return self.http_status == 403 and (
            self.code == "direct_access_disabled" or self.error == "direct_access_disabled"
        )

    @property
    def is_wrong_home(self) -> bool:
        return self.http_status == 421 or self.code == "wrong_home" or self.error == "wrong_home"

    @property
    def should_backoff(self) -> bool:
        return self.http_status in (429, 503)


@dataclass
class PlatformDvsStatusResponse(ApiResponse):
    """Minimal participant-scoped status for ``POST /api/dvs.php action=platform_status``."""

    code: Optional[str] = None
    match_id: Optional[str] = None
    status: Optional[str] = None
    reason: Optional[str] = None
    decided_ms: Optional[int] = None
    dispatch_state: Optional[str] = None
    effect_state: Optional[str] = None
    protected_writes: int = 0
    http_status: int = 0
