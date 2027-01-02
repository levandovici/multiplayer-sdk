"""Typed models for growth referral responses."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional

from ...api_response import ApiResponse


@dataclass
class ReferralCodeResponse(ApiResponse):
    environment: str = ""
    program_id: str = ""
    code: str = ""
    created_at: str = ""
    minted: bool = False


@dataclass
class ReferralClaimResponse(ApiResponse):
    environment: str = ""
    program_id: str = ""
    state: str = ""
    qualified: bool = False
    inviter_player_id: int = 0
    milestone_achievement: Optional[str] = None
    attributed_at: str = ""
    qualified_at: Optional[str] = None


@dataclass
class GrowthProgramWriteResponse(ApiResponse):
    existing: bool = False
    program: Dict[str, Any] = field(default_factory=dict)


@dataclass
class GrowthProgramListResponse(ApiResponse):
    programs: List[Dict[str, Any]] = field(default_factory=list)
