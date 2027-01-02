"""Conditional player-save helpers."""

from __future__ import annotations

import json
from typing import Any, Mapping, Optional, Union

from ..._serialization import to_jsonable
from ...client import Client
from .models import PlayerSaveResponse

SAVES = "/api/module/saves"
MIN_SLOT = 0
MAX_SLOT = 7

SavePayload = Union[Mapping[str, Any], str]


class Saves:
    """Typed access to the eight per-player save slots.

    Writes are deliberately split into ``create`` and ``update`` so a game
    cannot overwrite another device accidentally. ``update`` requires the
    complete quoted ETag returned by the read or write that established the
    revision being replaced. A rejected write is returned as a normal response
    with ``is_version_conflict`` set; read again and reconcile before retrying.
    """

    def __init__(self, client: Client) -> None:
        self._client = client

    @staticmethod
    def _slot(slot: int) -> int:
        if isinstance(slot, bool) or not isinstance(slot, int) or not MIN_SLOT <= slot <= MAX_SLOT:
            raise ValueError("save slot must be an integer from 0 through 7")
        return slot

    @staticmethod
    def _document(payload: SavePayload) -> str:
        if isinstance(payload, str):
            try:
                parsed = json.loads(payload)
            except json.JSONDecodeError as exc:
                raise ValueError("save payload must be one valid JSON object") from exc
            if not isinstance(parsed, dict):
                raise ValueError("save payload must be one valid JSON object")
            return payload
        if not isinstance(payload, Mapping):
            raise ValueError("save payload must be one JSON object")
        return json.dumps(to_jsonable(dict(payload)), ensure_ascii=False, separators=(",", ":"))

    @staticmethod
    def _etag(etag: str) -> str:
        if not isinstance(etag, str) or len(etag) < 2 or not etag.startswith('"') or not etag.endswith('"'):
            raise ValueError("update requires the complete quoted ETag returned by the server")
        return etag

    def get(self, player_token: str, slot: int) -> PlayerSaveResponse:
        """Read one slot. An absent save is HTTP 404, not an exception."""
        return self._client.send(
            "GET",
            self._client.url(f"{SAVES}/{self._slot(slot)}"),
            None,
            PlayerSaveResponse,
            player_token=player_token,
        )

    def create(self, player_token: str, slot: int, payload: SavePayload) -> PlayerSaveResponse:
        """Create a slot only when it is still absent (``If-None-Match: *``).

        ``payload`` may be a mapping or an exact JSON object string. Supplying
        the string form preserves integer representation in runtimes whose
        native JSON numbers are narrower than the document.
        """
        return self._write(player_token, slot, payload, {"If-None-Match": "*"})

    def update(self, player_token: str, slot: int, payload: SavePayload, etag: str) -> PlayerSaveResponse:
        """Replace a slot only when ``etag`` is still current (``If-Match``).

        Pass the complete quoted header value unchanged. HTTP 412 means another
        writer won; inspect ``version`` and ``etag`` on the response, read the
        current document and reconcile rather than retrying blindly.
        """
        return self._write(player_token, slot, payload, {"If-Match": self._etag(etag)})

    def _write(self, player_token: str, slot: int, payload: SavePayload, precondition: dict) -> PlayerSaveResponse:
        document = self._document(payload)
        return self._client.send(
            "PUT",
            self._client.url(f"{SAVES}/{self._slot(slot)}"),
            None,
            PlayerSaveResponse,
            player_token=player_token,
            extra_headers=precondition,
            raw_json=document,
        )
