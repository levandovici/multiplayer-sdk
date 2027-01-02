"""Backend Logic gameplay client (API 5.08 / 5.11)."""

from __future__ import annotations

from typing import Any, Dict, Optional

from ...client import Client
from ...operations import resolve_operation_id
from .models import LogicResponse, PlatformDvsStatusResponse


class Logic:
    """Typed client for ``core/capabilities.php``, ``logic.php`` and DVS ``platform_status``.

    Never transmits ``X-Api-Private-Token`` or runner credentials even when the
    parent :class:`Client` holds an owner token.
    """

    def __init__(self, client: Client) -> None:
        self._client = client

    def capabilities(self) -> Dict[str, Any]:
        """Probe ``GET /api/core/capabilities.php`` and normalize ``features.logic``."""
        raw = self._client.capabilities()
        status = int(getattr(raw, "http_status", 0) or 0)
        payload = raw.data if isinstance(raw.data, dict) else {}
        features = payload.get("features") if isinstance(payload.get("features"), dict) else {}
        logic_feat = features.get("logic") if status == 200 and payload.get("schema") == 1 else None
        if not isinstance(logic_feat, dict):
            logic_feat = None
        available = bool(
            logic_feat
            and logic_feat.get("schema") == 1
            and logic_feat.get("available") is True
            and isinstance(logic_feat.get("contract"), int)
            and logic_feat["contract"] > 0
        )
        return {
            "success": bool(raw.success),
            "http_status": status,
            "error": raw.error,
            "available": available,
            "access_mode": str(logic_feat.get("access_mode") or "direct") if logic_feat else "direct",
            "contract": int(logic_feat.get("contract") or 0) if logic_feat else 0,
            "status": str(logic_feat.get("status") or "absent") if logic_feat else "absent",
            "fallback_to_direct": status == 404 or logic_feat is None or logic_feat.get("access_mode") == "direct",
        }

    def query(
        self,
        player_token: str,
        name: str,
        contract: int,
        input_data: Optional[Dict[str, Any]] = None,
    ) -> LogicResponse:
        return self._client.send(
            "POST",
            self._client.url("/api/module/logic/query"),
            {"name": name, "contract": contract, "input": input_data if input_data is not None else {}},
            LogicResponse,
            player_token=player_token,
        )

    def command(
        self,
        player_token: str,
        name: str,
        contract: int,
        *,
        operation_id: Optional[str] = None,
        expected: Optional[Dict[str, int]] = None,
        input_data: Optional[Dict[str, Any]] = None,
    ) -> LogicResponse:
        body: Dict[str, Any] = {
            "name": name,
            "contract": contract,
            "operation_id": resolve_operation_id(operation_id),
            "input": input_data if input_data is not None else {},
        }
        if expected is not None:
            body["expected"] = expected
        return self._client.send(
            "POST",
            self._client.url("/api/module/logic/command"),
            body,
            LogicResponse,
            player_token=player_token,
        )

    def status(self, player_token: str, operation_id: str) -> LogicResponse:
        return self._client.send(
            "POST",
            self._client.url("/api/module/logic/status"),
            {"operation_id": operation_id},
            LogicResponse,
            player_token=player_token,
        )

    def platform_dvs_status(
        self,
        player_token: str,
        match_id: str,
        *,
        environment: str = "production",
    ) -> PlatformDvsStatusResponse:
        return self._client.send(
            "POST",
            self._client.url("/api/module/dvs"),
            {"action": "platform_status", "match_id": match_id, "environment": environment},
            PlatformDvsStatusResponse,
            player_token=player_token,
        )
