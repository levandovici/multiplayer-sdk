"""LiveOps remote configuration, campaigns and reward helpers."""

from __future__ import annotations

import copy
import dataclasses
import time
from typing import Any, Dict, Mapping, Optional, Tuple, Type

from ..._serialization import from_dict
from ...api_response import ApiResponse
from ...client import Client
from .models import (
    CampaignTriggerResponse,
    LiveOpsCampaignListResponse,
    LiveOpsCampaignWriteResponse,
    LiveOpsConfigResponse,
    LiveOpsConfigWriteResponse,
    LiveOpsEventsResponse,
    LiveOpsOutcomeResponse,
    LiveOpsRewardWriteResponse,
    LiveOpsRewardListResponse,
    PlayerCampaignsResponse,
    RewardClaimResponse,
)

LIVEOPS = "/api/module/liveops"


def _environment(environment: str) -> str:
    return environment or "production"


class LiveOps:
    """Typed LiveOps API surface.

    ``get_config`` and ``get_events`` keep an in-memory validator cache.
    ``export_cache`` returns JSON-safe data the game can persist with its own
    platform storage and later pass to ``import_cache`` for offline startup.
    """

    def __init__(self, client: Client) -> None:
        self._client = client
        self._cache: Dict[Tuple[str, str], Dict[str, Any]] = {}

    @staticmethod
    def _key(resource: str, environment: str) -> Tuple[str, str]:
        return resource, _environment(environment)

    def _store(self, resource: str, environment: str, response: ApiResponse) -> None:
        if not response.success or not isinstance(getattr(response, "revision", 0), int):
            return
        payload_key = "config" if resource == "config" else "events"
        if not hasattr(response, payload_key):
            return
        payload = dataclasses.asdict(response)
        etag = payload.pop("etag", None)
        for transient in ("http_status", "token_budget", "cache_hit", "offline_fallback", "cache_error", "ban_info"):
            payload.pop(transient, None)
        self._cache[self._key(resource, environment)] = {
            "resource": resource,
            "environment": _environment(environment),
            "response": copy.deepcopy(payload),
            "etag": etag if isinstance(etag, str) else None,
            "cached_at_ms": int(time.time() * 1000),
        }

    def _cached_response(self, entry: Dict[str, Any], response_cls: Type[Any], offline_error: Optional[str], http_status: int):
        cached = from_dict(response_cls, copy.deepcopy(entry["response"]))
        cached.success = True
        cached.cache_hit = True
        cached.offline_fallback = offline_error is not None
        cached.cache_error = offline_error
        cached.http_status = http_status
        return cached

    def _cached_get(self, resource: str, environment: str, use_cache: bool):
        env = _environment(environment)
        entry = self._cache.get(self._key(resource, env)) if use_cache else None
        revision = entry["response"].get("revision") if entry else None
        etag = entry.get("etag") if entry else None
        if resource == "config":
            response = self.fetch_config(env, revision=revision, etag=etag)
            response_cls = LiveOpsConfigResponse
        else:
            response = self.fetch_events(env, revision=revision, etag=etag)
            response_cls = LiveOpsEventsResponse
        if response.http_status == 304 and entry:
            return self._cached_response(entry, response_cls, None, 304)
        if response.success:
            self._store(resource, env, response)
            return response
        if entry:
            return self._cached_response(entry, response_cls, response.error or "LiveOps read failed", response.http_status)
        return response

    def fetch_config(self, environment: str = "production", *, revision: Optional[int] = None, etag: Optional[str] = None) -> LiveOpsConfigResponse:
        """Raw published config read; ``etag`` is sent as ``If-None-Match``."""
        query = f"&environment={_environment(environment)}"
        if revision is not None:
            query += f"&revision={int(revision)}"
        headers = {"If-None-Match": etag} if etag else None
        return self._client.send("GET", self._client.url(f"{LIVEOPS}/config", query), None, LiveOpsConfigResponse, extra_headers=headers)

    def fetch_events(self, environment: str = "production", *, revision: Optional[int] = None, etag: Optional[str] = None) -> LiveOpsEventsResponse:
        """Raw event-schedule read; event ETags cover schedule state."""
        query = f"&environment={_environment(environment)}"
        if revision is not None:
            query += f"&revision={int(revision)}"
        headers = {"If-None-Match": etag} if etag else None
        return self._client.send("GET", self._client.url(f"{LIVEOPS}/events", query), None, LiveOpsEventsResponse, extra_headers=headers)

    def get_config(self, environment: str = "production", *, use_cache: bool = True) -> LiveOpsConfigResponse:
        """Cache-aware config read with last-good offline fallback."""
        return self._cached_get("config", environment, use_cache)

    def get_events(self, environment: str = "production", *, use_cache: bool = True) -> LiveOpsEventsResponse:
        """Cache-aware event read with last-good offline fallback."""
        return self._cached_get("events", environment, use_cache)

    def export_cache(self) -> Dict[str, Any]:
        """Export the validator cache as JSON-safe data for platform persistence."""
        return {"schema": 1, "entries": copy.deepcopy(list(self._cache.values()))}

    def import_cache(self, snapshot: Mapping[str, Any]) -> int:
        """Replace the cache from :meth:`export_cache` data. Returns entry count."""
        entries = snapshot.get("entries", []) if isinstance(snapshot, Mapping) else []
        next_cache: Dict[Tuple[str, str], Dict[str, Any]] = {}
        if isinstance(entries, list):
            for entry in entries:
                if not isinstance(entry, Mapping) or entry.get("resource") not in ("config", "events"):
                    continue
                response = entry.get("response")
                if not isinstance(response, Mapping) or not isinstance(response.get("revision"), int):
                    continue
                clean = {
                    "resource": entry["resource"],
                    "environment": _environment(str(entry.get("environment") or "production")),
                    "response": copy.deepcopy(dict(response)),
                    "etag": entry.get("etag") if isinstance(entry.get("etag"), str) else None,
                    "cached_at_ms": int(entry.get("cached_at_ms") or 0),
                }
                next_cache[self._key(clean["resource"], clean["environment"])] = clean
        self._cache = next_cache
        return len(next_cache)

    def invalidate_cache(self, resource: Optional[str] = None, environment: str = "production") -> None:
        if resource is None:
            self._cache.clear()
        else:
            self._cache.pop(self._key(resource, environment), None)

    def player_campaigns(self, player_token: str, environment: str = "production") -> PlayerCampaignsResponse:
        """Fetch eligible active campaigns. This records exposure, so cache the result in game code."""
        return self._client.send(
            "GET", self._client.url(f"{LIVEOPS}/player/campaigns", f"&environment={_environment(environment)}"),
            None, PlayerCampaignsResponse, player_token=player_token,
        )

    def trigger_campaign(self, player_token: str, campaign_id: str, environment: str = "production") -> CampaignTriggerResponse:
        """Report a campaign trigger; replays are deduplicated server-side."""
        return self._client.send(
            "POST", self._client.url(f"{LIVEOPS}/player/campaigns/trigger"),
            {"environment": _environment(environment), "campaign_id": campaign_id}, CampaignTriggerResponse,
            player_token=player_token,
        )

    def set_campaign_opt_out(self, player_token: str, opt_out: bool) -> ApiResponse:
        """Set or clear the player's all-campaign opt-out."""
        return self._client.send(
            "POST", self._client.url(f"{LIVEOPS}/player/campaigns/optout"),
            {"opt_out": bool(opt_out)}, ApiResponse, player_token=player_token,
        )

    def claim_reward(self, player_token: str, reward_id: str, environment: str = "production") -> RewardClaimResponse:
        """Claim a reward; same-period replay never grants twice."""
        return self._client.send(
            "POST", self._client.url(f"{LIVEOPS}/rewards/{reward_id}/claim"),
            {"environment": _environment(environment)}, RewardClaimResponse, player_token=player_token,
        )

    # ----- owner/private-key operations: server-side tooling only -----

    def preview_config(self, document: Mapping[str, Any]) -> LiveOpsConfigWriteResponse:
        """Validate a LiveOps document without storing it. Keys are wire-format snake_case."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/config/preview"), dict(document), LiveOpsConfigWriteResponse, use_private_token=True)

    def draft_config(self, document: Mapping[str, Any]) -> LiveOpsConfigWriteResponse:
        """Store an immutable config draft. Keys are wire-format snake_case."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/config/draft"), dict(document), LiveOpsConfigWriteResponse, use_private_token=True)

    def config_revisions(self, environment: str = "production", limit: int = 10) -> LiveOpsConfigWriteResponse:
        """List bounded immutable revision metadata."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/config/revisions"), {"environment": _environment(environment), "limit": limit}, LiveOpsConfigWriteResponse, use_private_token=True)

    def publish_config(self, revision: int, environment: str = "production", expected_current_revision: Optional[int] = None) -> LiveOpsConfigWriteResponse:
        """Publish a newer revision with optional optimistic concurrency."""
        body: Dict[str, Any] = {"environment": _environment(environment), "revision": revision}
        if expected_current_revision is not None:
            body["expected_current_revision"] = expected_current_revision
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/config/publish"), body, LiveOpsConfigWriteResponse, use_private_token=True)

    def rollback_config(self, revision: int, environment: str = "production", expected_current_revision: Optional[int] = None) -> LiveOpsConfigWriteResponse:
        """Roll back to an older revision with optional optimistic concurrency."""
        body: Dict[str, Any] = {"environment": _environment(environment), "revision": revision}
        if expected_current_revision is not None:
            body["expected_current_revision"] = expected_current_revision
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/config/rollback"), body, LiveOpsConfigWriteResponse, use_private_token=True)

    def create_campaign(self, definition: Mapping[str, Any]) -> LiveOpsCampaignWriteResponse:
        """Create or idempotently inspect a campaign. Keys are wire-format snake_case."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/campaigns"), dict(definition), LiveOpsCampaignWriteResponse, use_private_token=True)

    def update_campaign(self, definition: Mapping[str, Any]) -> LiveOpsCampaignWriteResponse:
        """Update a draft campaign. Keys are wire-format snake_case."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/campaigns/update"), dict(definition), LiveOpsCampaignWriteResponse, use_private_token=True)

    def list_campaigns(self, environment: str = "production", status: Optional[str] = None, limit: int = 20) -> LiveOpsCampaignListResponse:
        """List campaign lifecycle metadata."""
        body: Dict[str, Any] = {"environment": _environment(environment), "limit": limit}
        if status is not None:
            body["status"] = status
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/campaigns/list"), body, LiveOpsCampaignListResponse, use_private_token=True)

    def transition_campaign(self, campaign_id: str, action: str, environment: str = "production") -> LiveOpsCampaignWriteResponse:
        """Transition a campaign: schedule, pause, resume, end or stop."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/campaigns/transition"), {
            "environment": _environment(environment), "campaign_id": campaign_id, "action": action,
        }, LiveOpsCampaignWriteResponse, use_private_token=True)

    def campaign_outcomes(self, campaign_id: str, environment: str = "production") -> LiveOpsOutcomeResponse:
        """Read the hypothesis-labelled treatment/holdout outcome comparison."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/campaigns/outcomes"), {
            "environment": _environment(environment), "campaign_id": campaign_id,
        }, LiveOpsOutcomeResponse, use_private_token=True)

    def create_reward(self, definition: Mapping[str, Any]) -> LiveOpsRewardWriteResponse:
        """Create or idempotently inspect an immutable reward. Keys are wire-format snake_case."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/rewards"), dict(definition), LiveOpsRewardWriteResponse, use_private_token=True)

    def list_rewards(self, environment: str = "production", limit: int = 20) -> LiveOpsRewardListResponse:
        """List reward definitions."""
        return self._client.send("POST", self._client.url(f"{LIVEOPS}/rewards/list"), {
            "environment": _environment(environment), "limit": limit,
        }, LiveOpsRewardListResponse, use_private_token=True)
