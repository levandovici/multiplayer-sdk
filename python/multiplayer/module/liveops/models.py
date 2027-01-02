"""Typed models for LiveOps and growth responses."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional

from ...api_response import ApiResponse


@dataclass
class LiveOpsConfigResponse(ApiResponse):
    """Published remote-config document, or a cache-served copy."""

    environment: str = ""
    revision: int = 0
    revision_hash: Optional[str] = None
    default: bool = False
    client_revision: Optional[int] = None
    stale: bool = False
    config: Dict[str, Any] = field(default_factory=dict)
    cache_hit: bool = False
    offline_fallback: bool = False
    cache_error: Optional[str] = None


@dataclass
class LiveOpsEventState:
    id: str = ""
    name: str = ""
    starts_at: str = ""
    ends_at: str = ""
    starts_ms: int = 0
    ends_ms: int = 0
    state: str = ""
    payload: Dict[str, Any] = field(default_factory=dict)


@dataclass
class LiveOpsEventsResponse(ApiResponse):
    """Scheduled and active LiveOps event states, or a cache-served copy."""

    environment: str = ""
    revision: int = 0
    revision_hash: Optional[str] = None
    default: bool = False
    client_revision: Optional[int] = None
    stale: bool = False
    events: List[LiveOpsEventState] = field(default_factory=list)
    cache_hit: bool = False
    offline_fallback: bool = False
    cache_error: Optional[str] = None


@dataclass
class PlayerCampaign:
    campaign_id: str = ""
    name: str = ""
    payload: Dict[str, Any] = field(default_factory=dict)
    trigger_event: Optional[str] = None
    starts_at: str = ""
    ends_at: str = ""


@dataclass
class PlayerCampaignsResponse(ApiResponse):
    environment: str = ""
    campaigns: List[PlayerCampaign] = field(default_factory=list)
    opted_out: bool = False


@dataclass
class CampaignTriggerResponse(ApiResponse):
    environment: str = ""
    campaign_id: str = ""
    trigger_event: Optional[str] = None
    recorded: bool = False
    first_triggered_at: Optional[str] = None


@dataclass
class RewardClaimResponse(ApiResponse):
    environment: str = ""
    reward_id: str = ""
    period_index: int = 0
    items: Dict[str, Any] = field(default_factory=dict)
    already_claimed: bool = False
    claimed_at: str = ""


@dataclass
class LiveOpsConfigWriteResponse(ApiResponse):
    """Response shared by config preview, draft, publish, rollback and revision reads."""

    environment: str = ""
    valid: bool = False
    document: Dict[str, Any] = field(default_factory=dict)
    document_hash: Optional[str] = None
    event_count: int = 0
    revision: int = 0
    current_revision: int = 0
    action: str = ""
    already_current: bool = False
    published_at: str = ""
    published_by: str = ""
    existing: bool = False
    created_at: str = ""
    revisions: List[Dict[str, Any]] = field(default_factory=list)
    current: Optional[Dict[str, Any]] = None


@dataclass
class LiveOpsCampaignWriteResponse(ApiResponse):
    existing: bool = False
    updated: bool = False
    campaign: Dict[str, Any] = field(default_factory=dict)
    already_in_state: bool = False


@dataclass
class LiveOpsCampaignListResponse(ApiResponse):
    environment: str = ""
    campaigns: List[Dict[str, Any]] = field(default_factory=list)


@dataclass
class LiveOpsOutcomeResponse(ApiResponse):
    environment: str = ""
    campaign_id: str = ""
    status: str = ""
    comparison: Dict[str, Any] = field(default_factory=dict)


@dataclass
class LiveOpsRewardWriteResponse(ApiResponse):
    existing: bool = False
    reward: Dict[str, Any] = field(default_factory=dict)


@dataclass
class LiveOpsRewardListResponse(ApiResponse):
    rewards: List[Dict[str, Any]] = field(default_factory=list)
