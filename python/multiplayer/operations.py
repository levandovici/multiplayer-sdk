"""Operation IDs — scoped exactly-once mutation keys.

Receipted mutations (registration, room create/join, matchmaking lifecycle,
join requests, room actions/updates, realtime session claims) accept an
``operation_id``. The server binds it to the canonical request contents and
persists the outcome, so retrying the same logical operation with the same
ID replays the committed result instead of duplicating the mutation.

The SDK generates a fresh cryptographically random ID for every call. To
retry a logical operation across separate calls (after a timeout, process
restart or user retry), pass your own stable ``operation_id`` — reuse means
replay, a new ID means a new logical operation.

Server rules: 8-64 chars from ``[A-Za-z0-9_-]`` for player-scoped operations,
32-64 for registration. Generated IDs are 48 chars, valid for both. Treat
registration operation IDs as replay capabilities: keep them out of logs.
"""

from __future__ import annotations

import secrets
from typing import Optional

OPERATION_ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"
OPERATION_ID_LENGTH = 48


def generate_operation_id() -> str:
    """Generate a cryptographically random operation ID (48 chars, ``[A-Za-z0-9_-]``)."""
    # 256 is a multiple of 64, so byte % 64 is uniform over the alphabet.
    return "".join(OPERATION_ALPHABET[b % 64] for b in secrets.token_bytes(OPERATION_ID_LENGTH))


def resolve_operation_id(explicit: Optional[str]) -> str:
    """Resolve the operation ID for a mutation call: explicit value or a fresh one."""
    return explicit if explicit is not None else generate_operation_id()
