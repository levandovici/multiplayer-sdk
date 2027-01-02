"""Realtime client for game rooms.

Two channels are available at the same time:

- a reliable WebSocket (TCP) connection for control traffic, and
- one bound UDP endpoint for high-frequency unreliable traffic
  (movement state, inputs) — see :meth:`Realtime.connect_udp` and
  :meth:`Realtime.send_unreliable`.

Requires the optional ``websockets`` package::

    pip install websockets

Usage::

    realtime = Realtime()
    token = await realtime.get_token(client, player_token)
    await realtime.connect(token.token)
    await realtime.connect_udp()          # optional fast lane

    realtime.on_receive = lambda command, data, sender: print(command, data)
    await realtime.send(RoomTargetPlayer.ALL, "move", {"x": 1, "y": 2})
    await realtime.send_unreliable(RoomTargetPlayer.ALL, "pos", {"x": 1})
"""

from __future__ import annotations

import asyncio
import inspect
import json
import struct
import time
import uuid as _uuid
from typing import Any, Callable, List, Optional
from urllib.parse import urlparse

import requests

from ..._serialization import from_dict
from ...client import Client
from ...operations import resolve_operation_id
from .enums import RoomTargetPlayer
from .models import RealtimeMessage, RealtimeServerInfo, SenderInfo, TokenResponse

REALTIME_TOKEN = "module/realtime.php/token"
REALTIME_RESUME = "module/realtime.php/resume"
DEFAULT_REALTIME_WS_URL = "wss://realtime.michitai.com"
DEFAULT_REALTIME_HTTP_URL = "https://realtime.michitai.com/"

HEARTBEAT_INTERVAL = 20  # seconds

# MUR1 datagram layout — shared with realtime/src/protocol.js.
_UDP_MAGIC = 0x4D555231
_UDP_HEADER = 21
_UDP_BIND, _UDP_BIND_ACK, _UDP_MSG, _UDP_PING, _UDP_PONG = 1, 2, 3, 4, 5

OnReceiveCallback = Callable[[str, Any, Optional[SenderInfo]], Any]
OnConnectedCallback = Callable[[], Any]
OnReconnectingCallback = Callable[[int, int, Optional[BaseException]], Any]
OnRecoveredCallback = Callable[[TokenResponse, int], Any]
OnRecoveryFailedCallback = Callable[[BaseException, int], Any]
OnErrorCallback = Callable[[str, Optional[BaseException]], Any]


def _udp_encode(packet_type: int, connection_id: str, body: Optional[bytes]) -> bytes:
    payload = body or b""
    return (
        struct.pack(">IB", _UDP_MAGIC, packet_type)
        + _uuid.UUID(connection_id).bytes
        + payload
    )


def _udp_decode(datagram: bytes):
    """Returns ``(packet_type, connection_id, json_str)`` or None."""
    if len(datagram) < _UDP_HEADER or datagram[:4] != b"MUR1":
        return None
    packet_type = datagram[4]
    connection_id = str(_uuid.UUID(bytes=datagram[5:21]))
    json_str = (
        datagram[_UDP_HEADER:].decode("utf-8") if len(datagram) > _UDP_HEADER else None
    )
    return packet_type, connection_id, json_str


def get_token(client: Client, player_token: str, operation_id: Optional[str] = None) -> TokenResponse:
    """Retrieve a realtime authentication token for WebSocket connections.

    :param client: The API client instance.
    :param player_token: The player's private authentication token.
    :param operation_id: Exactly-once operation key — reuse one stable ID
        across your own retries of the same session claim and replay returns
        the same token without rotating it. A fresh random ID is generated
        per call when omitted.
    """
    return client.send(
        "POST",
        client.url(REALTIME_TOKEN),
        {"operation_id": resolve_operation_id(operation_id)},
        TokenResponse,
        player_token=player_token,
    )


class RealtimeRecoveryError(Exception):
    """Bounded realtime recovery failure with API classification evidence."""

    def __init__(
        self,
        message: str,
        *,
        code: str = "recovery_failed",
        http_status: int = 0,
        retry_after: int = 0,
        terminal: bool = False,
    ) -> None:
        super().__init__(message)
        self.code = code
        self.http_status = http_status
        self.retry_after = retry_after
        self.terminal = terminal


class RealtimeRecoveryContext:
    """Context passed to a custom realtime resume callback."""

    def __init__(
        self,
        *,
        attempt: int,
        player_token: Optional[str],
        resume_token: Optional[str],
        close_code: Optional[int],
        close_reason: Optional[str],
    ) -> None:
        self.attempt = attempt
        self.player_token = player_token
        self.resume_token = resume_token
        self.close_code = close_code
        self.close_reason = close_reason


class RealtimeRecovery:
    """Bounded scoped-credential recovery configuration.

    Supply either ``client`` + ``player_token`` + ``resume_token`` for the
    built-in ``module/realtime.php/resume`` exchange, or a custom ``resume`` callback
    receiving :class:`RealtimeRecoveryContext`. Delays are milliseconds. The
    first reconnect attempt is immediate; later attempts use bounded
    exponential backoff. Credential, conflict and malformed-response failures
    are terminal, while transport and temporary handoff failures consume the
    bounded retry budget.
    """

    def __init__(
        self,
        *,
        client: Optional[Client] = None,
        player_token: Optional[str] = None,
        resume_token: Optional[str] = None,
        resume: Optional[Callable[[RealtimeRecoveryContext], Any]] = None,
        max_attempts: int = 5,
        base_delay_ms: int = 500,
        max_delay_ms: int = 5000,
        rebind_udp: bool = True,
    ) -> None:
        uses_callback = resume is not None
        uses_credentials = client is not None or player_token is not None or resume_token is not None
        if uses_callback and uses_credentials:
            raise ValueError("Realtime recovery accepts either a resume callback or client credentials, not both")
        if uses_callback and not callable(resume):
            raise ValueError("Realtime recovery resume callback must be callable")
        if not uses_callback and (client is None or not player_token or not resume_token):
            raise ValueError("Realtime recovery requires client, player_token and resume_token")
        if not isinstance(max_attempts, int) or isinstance(max_attempts, bool) or not 1 <= max_attempts <= 20:
            raise ValueError("Realtime recovery max_attempts must be an integer from 1 through 20")
        if not isinstance(base_delay_ms, int) or isinstance(base_delay_ms, bool) or not 0 <= base_delay_ms <= 10000:
            raise ValueError("Realtime recovery base_delay_ms must be an integer from 0 through 10000")
        if not isinstance(max_delay_ms, int) or isinstance(max_delay_ms, bool) or not 0 <= max_delay_ms <= 60000:
            raise ValueError("Realtime recovery max_delay_ms must be an integer from 0 through 60000")
        if max_delay_ms < base_delay_ms:
            raise ValueError("Realtime recovery max_delay_ms must be at least base_delay_ms")
        self.client = client
        self.player_token = player_token
        self.resume_token = resume_token
        self.resume_callback = resume
        self.max_attempts = max_attempts
        self.base_delay_ms = base_delay_ms
        self.max_delay_ms = max_delay_ms
        self.rebind_udp = bool(rebind_udp)


def realtime_server_url(
    server: Optional[RealtimeServerInfo],
    fallback: Optional[str] = DEFAULT_REALTIME_WS_URL,
) -> Optional[str]:
    """Build the WebSocket URL advertised in a token/resume response.

    Placement-aware rooms may live on a numbered worker rather than the
    compatibility realtime host, so clients should use these coordinates for
    the initial connection as well as for recovery.
    """
    if server is None or not isinstance(getattr(server, "host", None), str) or not server.host:
        return fallback
    protocol = str(getattr(server, "protocol", "") or "wss").lower()
    if protocol not in {"ws", "wss"}:
        protocol = "wss"
    try:
        port = int(getattr(server, "port", 0) or 0)
    except (TypeError, ValueError):
        port = 0
    if port <= 0 or port > 65535:
        port = 443 if protocol == "wss" else 80
    return f"{protocol}://{server.host}:{port}"


def resume(client: Client, player_token: str, resume_token: str) -> TokenResponse:
    """Exchange a scoped realtime resume credential for a fresh connect window.

    The player token authenticates the matching account in the normal player
    header, while the scoped realtime credential travels only in
    ``X-Realtime-Resume-Token``. The exchange is idempotent and normally
    returns the same connect/resume secrets with current relay coordinates.
    """
    return client.send(
        "POST",
        client.url(REALTIME_RESUME),
        {},
        TokenResponse,
        player_token=player_token,
        extra_headers={"X-Realtime-Resume-Token": resume_token},
    )


class _UdpProtocol(asyncio.DatagramProtocol):
    """Forwards received datagrams to the owning Realtime client."""

    def __init__(self, owner: "Realtime") -> None:
        self._owner = owner

    def datagram_received(self, data: bytes, addr) -> None:  # noqa: D102
        self._owner._on_udp_datagram(data)


class Realtime:
    """Manages the realtime channels for room communication.

    Async API built on ``asyncio`` + ``websockets`` + ``asyncio`` datagram
    endpoints. Set :attr:`on_receive` and :attr:`on_connected` to subscribe.
    Pass a :class:`RealtimeRecovery` to opt into bounded scoped-credential
    reconnects after an unexpected established-session close.
    """

    def __init__(
        self,
        realtime_websocket_url: str = DEFAULT_REALTIME_WS_URL,
        *,
        recovery: Optional[RealtimeRecovery] = None,
    ) -> None:
        self._url = realtime_websocket_url
        self._recovery = recovery
        self._ws: Any = None
        self._token: Optional[str] = None
        self._listen_task: Optional[asyncio.Task] = None
        self._heartbeat_task: Optional[asyncio.Task] = None
        self._session_epoch = 0
        self._recovery_epoch = 0
        self._recovery_task: Optional[asyncio.Task] = None
        self._recovering = False
        self._connect_ready: Optional[asyncio.Event] = None

        # UDP companion channel state
        self._udp_transport: Optional[asyncio.DatagramTransport] = None
        self._udp_bound = False
        self._connection_id: Optional[str] = None
        self._server_udp_port = 0
        self._placement_epoch: Optional[int] = None
        self.last_recovery_migration: Optional[dict] = None
        self._udp_seq = 0
        self.last_udp_rtt_ms = 0

        #: Called with ``(command, data, sender)`` for each received message.
        self.on_receive: Optional[OnReceiveCallback] = None
        #: Called once the WebSocket connection is established.
        self.on_connected: Optional[OnConnectedCallback] = None
        #: Called with ``(attempt, delay_ms, previous_error)`` before each
        #: bounded recovery attempt. The first delay is zero.
        self.on_reconnecting: Optional[OnReconnectingCallback] = None
        #: Called with ``(resume_response, attempt)`` after a recovered socket opens.
        self.on_recovered: Optional[OnRecoveredCallback] = None
        #: Called with ``(error, attempts)`` when the bounded recovery budget ends.
        self.on_recovery_failed: Optional[OnRecoveryFailedCallback] = None
        #: Called with ``(message, error)`` for non-fatal recovery diagnostics.
        self.on_error: Optional[OnErrorCallback] = None

    @staticmethod
    def get_token(client: Client, player_token: str, operation_id: Optional[str] = None) -> TokenResponse:
        """Retrieve a realtime authentication token (see :func:`get_token`)."""
        return get_token(client, player_token, operation_id=operation_id)

    @staticmethod
    def resume(client: Client, player_token: str, resume_token: str) -> TokenResponse:
        """Exchange a scoped realtime resume credential (see :func:`resume`)."""
        return resume(client, player_token, resume_token)

    @property
    def is_connected(self) -> bool:
        return self._ws is not None and bool(getattr(self._ws, "open", False))

    @property
    def connection_id(self) -> Optional[str]:
        """The connection id issued by the server (set after connect)."""
        return self._connection_id

    @property
    def is_udp_connected(self) -> bool:
        """True while a UDP address is bound to this session."""
        return self._udp_bound and self._udp_transport is not None

    @property
    def recovering(self) -> bool:
        """True while the bounded recovery loop is active."""
        return self._recovering

    async def connect(self, realtime_token: str) -> bool:
        """Connect to the realtime WebSocket server.

        A manual connect is application intervention: it cancels any active
        recovery loop and starts a fresh session generation.

        :param realtime_token: Token from :func:`get_token`.
        :returns: True if the connection succeeded.
        """
        self._cancel_recovery()
        await self._drop_transport()
        self._session_epoch += 1
        return await self._connect_once(realtime_token, self._url, self._session_epoch)

    async def _connect_once(self, realtime_token: str, url: str, session: int) -> bool:
        try:
            import websockets
        except ImportError as exc:
            raise ImportError(
                "The 'websockets' package is required for realtime support. "
                "Install it with: pip install michitai-multiplayer[realtime]"
            ) from exc

        ws = None
        try:
            self._token = realtime_token

            # Wake up the server before connecting
            await asyncio.get_running_loop().run_in_executor(
                None, self._wake_up_server
            )

            # Prefer the header so the token stays out of URLs/logs.
            # websockets renamed extra_headers -> additional_headers in v12.
            try:
                ws = await websockets.connect(
                    f"{url}?client=json",
                    additional_headers={"X-Realtime-Token": realtime_token},
                )
            except TypeError:
                try:
                    ws = await websockets.connect(
                        f"{url}?client=json",
                        extra_headers={"X-Realtime-Token": realtime_token},
                    )
                except TypeError:
                    ws = await websockets.connect(
                        f"{url}?client=json&token={realtime_token}"
                    )

            if session != self._session_epoch:
                try:
                    await ws.close()
                except Exception:
                    pass
                return False

            self._ws = ws
            self._connection_id = None
            self._server_udp_port = 0
            self._connect_ready = asyncio.Event()
            self._listen_task = asyncio.ensure_future(self._listen(ws, session))
            self._heartbeat_task = asyncio.ensure_future(self._heartbeat_loop(ws, session))

            await self._emit(self.on_connected)
            return True
        except Exception as exc:
            print(f"Connection failed: {exc}")
            if ws is not None:
                try:
                    await ws.close()
                except Exception:
                    pass
            if session == self._session_epoch and self._ws is ws:
                self._ws = None
            return False

    async def connect_udp(self, udp_port: Optional[int] = None) -> bool:
        """Bind a UDP endpoint to this session (call after :meth:`connect`).

        The server accepts one UDP binding per connection. Datagrams are
        authenticated with the connection id issued on the socket.

        :param udp_port: Override port — defaults to the ``udp_port``
            announced in the server's connected payload.
        :returns: True when the server acknowledged the binding.
        """
        if not self.is_connected or not self._connection_id:
            return False
        if self._udp_bound:
            return True

        try:
            host = urlparse(self._url).hostname or "realtime.michitai.com"
            # The WS port is a proxy port for wss:// — UDP needs the service
            # port announced by the server (3000 by default).
            port = udp_port or self._server_udp_port or 3000

            loop = asyncio.get_running_loop()
            transport, _ = await loop.create_datagram_endpoint(
                lambda: _UdpProtocol(self),
                remote_addr=(host, port),
            )
            self._udp_transport = transport  # type: ignore[assignment]

            bind_packet = _udp_encode(_UDP_BIND, self._connection_id, b'{"v":1}')
            # BIND is unreliable — retry once before giving up.
            for _ in range(2):
                transport.sendto(bind_packet)
                deadline = loop.time() + 1.5
                while not self._udp_bound and loop.time() < deadline:
                    await asyncio.sleep(0.025)
                if self._udp_bound:
                    break
            return self._udp_bound
        except Exception as exc:
            print(f"UDP connect failed: {exc}")
            return False

    async def send(
        self,
        target: RoomTargetPlayer,
        command: str,
        data: Any = None,
        target_ids: Optional[List[int]] = None,
    ) -> None:
        """Send a message to the specified players over the WebSocket.

        :param target: Target group (ALL, HOST, OTHERS, SPECIFIC).
        :param command: The command/type of the message.
        :param data: Optional payload.
        :param target_ids: Player IDs when ``target`` is SPECIFIC.
        """
        if not self.is_connected:
            return

        message = {
            "type": "send",
            "command": command,
            "data": data,
            "target_ids": target_ids or [],
            "target": target.value,
        }
        await self._ws.send(json.dumps(message))

    async def send_unreliable(
        self,
        target: RoomTargetPlayer,
        command: str,
        data: Any = None,
        target_ids: Optional[List[int]] = None,
    ) -> None:
        """Send over the bound UDP channel — unordered, unacknowledged,
        latest-wins via ``seq``. Best for movement/state streams.

        Falls back to the WebSocket when UDP is not bound.
        """
        if not self.is_udp_connected or not self._connection_id:
            await self.send(target, command, data, target_ids)
            return

        self._udp_seq += 1
        message = {
            "type": "send",
            "command": command,
            "data": data,
            "seq": self._udp_seq,
            "target_ids": target_ids or [],
            "target": target.value,
        }
        packet = _udp_encode(_UDP_MSG, self._connection_id,
                             json.dumps(message).encode("utf-8"))
        self._udp_transport.sendto(packet)  # type: ignore[union-attr]

    async def disconnect(self) -> None:
        """Disconnect intentionally and cancel any bounded recovery loop."""
        self._cancel_recovery()
        self._session_epoch += 1
        await self._drop_transport()

    def _cancel_recovery(self) -> None:
        self._recovery_epoch += 1
        self._recovering = False
        task = self._recovery_task
        self._recovery_task = None
        if task is not None and task is not asyncio.current_task() and not task.done():
            task.cancel()

    async def _drop_transport(self) -> None:
        if self._connect_ready is not None:
            self._connect_ready.set()
        current = asyncio.current_task()
        for attr in ("_listen_task", "_heartbeat_task"):
            task = getattr(self, attr)
            setattr(self, attr, None)
            if task is not None and task is not current and not task.done():
                task.cancel()
        self._udp_bound = False
        if self._udp_transport is not None:
            self._udp_transport.close()
            self._udp_transport = None
        ws = self._ws
        self._ws = None
        self._connection_id = None
        try:
            if ws is not None and bool(getattr(ws, "open", False)):
                await ws.close()
        except Exception as exc:
            print(f"Disconnect error: {exc}")

    async def _listen(self, ws: Any, session: int) -> None:
        listen_error: Optional[BaseException] = None
        try:
            async for raw in ws:
                try:
                    message = from_dict(RealtimeMessage, json.loads(raw))
                except (json.JSONDecodeError, TypeError):
                    continue
                if message.type == "connected":
                    self._handle_connected(message.data, session)
                elif message.type == "receive" and self.on_receive:
                    result = self.on_receive(
                        message.command or "", message.data, message.sender
                    )
                    if inspect.isawaitable(result):
                        await result
        except asyncio.CancelledError:
            return
        except Exception as exc:
            listen_error = exc

        # A listener for a replaced or intentionally closed generation is stale
        # evidence and must never start a competing recovery loop.
        if session != self._session_epoch or self._ws is not ws:
            return

        restore_udp = self._udp_bound or self._udp_transport is not None
        close_code = getattr(ws, "close_code", None)
        close_reason = getattr(ws, "close_reason", None)
        epoch_before = self._placement_epoch
        self._session_epoch += 1
        await self._drop_transport()
        if self._recovery is not None:
            self._start_recovery(close_code, close_reason, restore_udp, epoch_before)
        elif listen_error is not None:
            await self._emit(self.on_error, f"Realtime connection closed: {listen_error}", listen_error)

    def _handle_connected(self, data: Any, session: Optional[int] = None) -> None:
        if session is not None and session != self._session_epoch:
            return
        if isinstance(data, dict):
            self._connection_id = data.get("connection_id")
            port = data.get("udp_port")
            if isinstance(port, int):
                self._server_udp_port = port
            epoch = data.get("placement_epoch")
            self._placement_epoch = epoch if isinstance(epoch, int) and epoch > 0 else None
            if self._connect_ready is not None:
                self._connect_ready.set()

    def _start_recovery(self, close_code: Optional[int], close_reason: Optional[str], restore_udp: bool, epoch_before: Optional[int] = None) -> None:
        if self._recovery is None or self._recovering:
            return
        self._recovery_epoch += 1
        epoch = self._recovery_epoch
        self._recovering = True
        self._recovery_task = asyncio.ensure_future(
            self._recover(epoch, close_code, close_reason, restore_udp, epoch_before)
        )

    async def _recover(
        self,
        epoch: int,
        close_code: Optional[int],
        close_reason: Optional[str],
        restore_udp: bool,
        epoch_before: Optional[int] = None,
    ) -> bool:
        recovery = self._recovery
        if recovery is None:
            return False
        last_error: Optional[BaseException] = None
        attempts_made = 0
        try:
            for attempt in range(1, recovery.max_attempts + 1):
                if epoch != self._recovery_epoch:
                    return False
                delay_ms = self._recovery_delay_ms(attempt, last_error, recovery)
                await self._emit(self.on_reconnecting, attempt, delay_ms, last_error)
                if delay_ms > 0:
                    await asyncio.sleep(delay_ms / 1000)
                if epoch != self._recovery_epoch:
                    return False
                attempts_made = attempt

                try:
                    credentials = await self._resume_recovery(
                        recovery, attempt, close_code, close_reason
                    )
                    if epoch != self._recovery_epoch:
                        return False

                    server_url = self._url_from_server(credentials.realtime_server)
                    if server_url:
                        self._url = server_url
                    self._session_epoch += 1
                    await self._drop_transport()
                    session = self._session_epoch
                    connected = await self._connect_once(credentials.token, self._url, session)
                    if epoch != self._recovery_epoch:
                        return False
                    if not connected or not self.is_connected:
                        raise RealtimeRecoveryError("Replacement realtime connection failed")

                    ready = await self._wait_connection_ready(session)
                    if epoch != self._recovery_epoch:
                        return False
                    if not ready:
                        self._session_epoch += 1
                        await self._drop_transport()
                        raise RealtimeRecoveryError("Timed out waiting for realtime session recovery")

                    if restore_udp and recovery.rebind_udp:
                        try:
                            udp_bound = await self.connect_udp()
                            if not udp_bound:
                                raise RealtimeRecoveryError("UDP rebind failed")
                        except Exception as udp_error:
                            if epoch != self._recovery_epoch:
                                return False
                            await self._emit(
                                self.on_error,
                                f"UDP rebind failed: {udp_error}",
                                udp_error,
                            )

                    if epoch != self._recovery_epoch:
                        return False
                    if not self.is_connected:
                        raise RealtimeRecoveryError("Recovered realtime connection closed")
                    epoch_after = self._placement_epoch
                    # An incremented ownership epoch proves the room migrated
                    # while the migration window dropped in-flight traffic.
                    # Even without migration the close itself loses in-flight
                    # messages, so applications must resync authoritative
                    # state after every recovery.
                    self.last_recovery_migration = {
                        "epoch_before": epoch_before,
                        "epoch_after": epoch_after,
                        "migrated": epoch_after is not None and epoch_before is not None and epoch_after != epoch_before,
                    }
                    await self._emit(self.on_recovered, credentials, attempt)
                    return True
                except asyncio.CancelledError:
                    raise
                except Exception as exc:
                    last_error = exc if isinstance(exc, RealtimeRecoveryError) else RealtimeRecoveryError(str(exc))
                    if getattr(exc, "terminal", False):
                        break

            if epoch != self._recovery_epoch:
                return False
            await self._emit(
                self.on_recovery_failed,
                last_error or RealtimeRecoveryError("Realtime recovery failed"),
                attempts_made,
            )
            return False
        finally:
            if epoch == self._recovery_epoch:
                self._recovering = False

    @staticmethod
    def _recovery_delay_ms(
        attempt: int,
        last_error: Optional[BaseException],
        recovery: RealtimeRecovery,
    ) -> int:
        if attempt <= 1:
            return 0
        delay = min(
            recovery.max_delay_ms,
            recovery.base_delay_ms * (2 ** (attempt - 2)),
        )
        retry_after = getattr(last_error, "retry_after", 0) if last_error is not None else 0
        try:
            retry_after_seconds = float(retry_after or 0)
        except (TypeError, ValueError):
            retry_after_seconds = 0
        if retry_after_seconds > 0:
            delay = max(
                delay,
                min(recovery.max_delay_ms, int(retry_after_seconds * 1000 + 0.999)),
            )
        return delay

    async def _resume_recovery(
        self,
        recovery: RealtimeRecovery,
        attempt: int,
        close_code: Optional[int],
        close_reason: Optional[str],
    ) -> TokenResponse:
        context = RealtimeRecoveryContext(
            attempt=attempt,
            player_token=recovery.player_token,
            resume_token=recovery.resume_token,
            close_code=close_code,
            close_reason=close_reason,
        )
        try:
            if recovery.resume_callback is not None:
                result = recovery.resume_callback(context)
                response = await result if inspect.isawaitable(result) else result
            else:
                response = await asyncio.to_thread(
                    resume,
                    recovery.client,
                    recovery.player_token or "",
                    recovery.resume_token or "",
                )
        except RealtimeRecoveryError:
            raise
        except Exception as exc:
            raise RealtimeRecoveryError(str(exc)) from exc

        if (
            isinstance(response, TokenResponse)
            and response.success
            and isinstance(response.token, str)
            and response.token
        ):
            if response.resume_token:
                recovery.resume_token = response.resume_token
            return response

        if not isinstance(response, TokenResponse):
            code = "invalid_resume_response"
            detail = "Realtime resume did not return a token response"
            http_status = 0
            retry_after = 0
        else:
            code = response.code or ("unknown_resume_error" if not response.success else "invalid_resume_response")
            detail = response.error or "Realtime resume did not return a connect token"
            http_status = response.http_status
            retry_after = response.retry_after
        terminal = (
            code == "invalid_resume_response"
            or code in {"invalid_resume_token", "session_revoked", "operation_conflict", "operation_invalid"}
            or http_status in {400, 401, 403, 404, 409}
        )
        raise RealtimeRecoveryError(
            f"Realtime resume failed: {detail}",
            code=code,
            http_status=http_status,
            retry_after=retry_after,
            terminal=terminal,
        )

    def _url_from_server(self, server: Any) -> Optional[str]:
        return realtime_server_url(server, None)

    async def _wait_connection_ready(self, session: int, timeout: float = 2.0) -> bool:
        event = self._connect_ready
        if event is None:
            return False
        try:
            await asyncio.wait_for(event.wait(), timeout)
        except asyncio.TimeoutError:
            return False
        return session == self._session_epoch and self.is_connected and self._connection_id is not None

    async def _emit(self, callback: Optional[Callable[..., Any]], *args: Any) -> None:
        if callback is None:
            return
        try:
            result = callback(*args)
            if inspect.isawaitable(result):
                await result
        except Exception as exc:
            print(f"Realtime callback error: {exc}")

    def _on_udp_datagram(self, data: bytes) -> None:
        decoded = _udp_decode(data)
        if decoded is None:
            return
        packet_type, connection_id, json_str = decoded
        if connection_id != self._connection_id:
            return

        if packet_type == _UDP_BIND_ACK:
            try:
                if json.loads(json_str or "{}").get("ok"):
                    self._udp_bound = True
            except ValueError:
                pass
        elif packet_type == _UDP_MSG:
            try:
                message = from_dict(RealtimeMessage, json.loads(json_str or "{}"))
            except (json.JSONDecodeError, TypeError):
                return
            if message.type == "receive" and self.on_receive:
                result = self.on_receive(
                    message.command or "", message.data, message.sender
                )
                if inspect.isawaitable(result):
                    asyncio.ensure_future(result)
        elif packet_type == _UDP_PONG:
            try:
                sent_ms = int(json.loads(json_str or "{}").get("t", 0))
                self.last_udp_rtt_ms = max(0, int(time.time() * 1000) - sent_ms)
            except (ValueError, TypeError):
                pass

    async def _heartbeat_loop(self, ws: Any, session: int) -> None:
        try:
            while session == self._session_epoch and self._ws is ws and self.is_connected:
                await asyncio.sleep(HEARTBEAT_INTERVAL)
                if session == self._session_epoch and self._ws is ws and self.is_connected:
                    await ws.send(json.dumps({"type": "heartbeat"}))
                    # Keep the NAT mapping warm on the UDP channel too.
                    if self.is_udp_connected and self._connection_id:
                        ping = _udp_encode(
                            _UDP_PING,
                            self._connection_id,
                            json.dumps({"t": int(time.time() * 1000)}).encode("utf-8"),
                        )
                        self._udp_transport.sendto(ping)  # type: ignore[union-attr]
        except asyncio.CancelledError:
            pass
        except Exception as exc:
            print(f"Heartbeat error: {exc}")

    @staticmethod
    def _wake_up_server() -> None:
        try:
            requests.get(DEFAULT_REALTIME_HTTP_URL, timeout=10)
        except requests.RequestException:
            pass
