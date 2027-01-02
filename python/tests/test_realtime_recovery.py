"""Hermetic realtime recovery tests; no network or credentials."""

import asyncio
import json
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from multiplayer import MultiplayerClient as Client  # noqa: E402
from multiplayer.module.realtime.realtime import Realtime, RealtimeRecovery, realtime_server_url, resume  # noqa: E402
from multiplayer.module.realtime.models import RealtimeServerInfo, TokenResponse  # noqa: E402

_CLOSE = object()
_CONNECTION_ID = "00000000-0000-0000-0000-000000000001"


class FakeWebSocket:
    def __init__(self, welcome=True):
        self.open = True
        self.close_code = None
        self.close_reason = None
        self.sent = []
        self._queue = asyncio.Queue()
        if welcome:
            self.feed({
                "type": "connected",
                "data": {"connection_id": _CONNECTION_ID, "udp_port": 3000},
            })

    def __aiter__(self):
        return self._iterate()

    async def _iterate(self):
        while True:
            item = await self._queue.get()
            if item is _CLOSE:
                break
            if isinstance(item, BaseException):
                raise item
            yield item

    def feed(self, payload):
        self._queue.put_nowait(json.dumps(payload))

    async def send(self, payload):
        self.sent.append(payload)

    async def close(self):
        if self.open:
            self.open = False
            self.close_code = 1000
            self.close_reason = "closed"
            self._queue.put_nowait(_CLOSE)

    def server_close(self, code=1006, reason="dropped"):
        self.open = False
        self.close_code = code
        self.close_reason = reason
        self._queue.put_nowait(_CLOSE)


class FakeWebsocketsModule:
    def __init__(self, connect_failures=0, welcome=True, close_replacements=False):
        self.connect_failures = connect_failures
        self.welcome = welcome
        self.close_replacements = close_replacements
        self.calls = []
        self.sockets = []

    async def connect(self, url, **kwargs):
        self.calls.append({"url": url, "kwargs": kwargs})
        if len(self.calls) <= self.connect_failures:
            raise OSError("connect failed")
        replacement = len(self.calls) > 1
        ws = FakeWebSocket(welcome=self.welcome and not (replacement and self.close_replacements))
        self.sockets.append(ws)
        if replacement and self.close_replacements:
            asyncio.get_running_loop().call_later(0.01, ws.server_close)
        return ws


class FakeResponse:
    def __init__(self, payload, status_code=200):
        self.text = json.dumps(payload)
        self.status_code = status_code


class FakeSession:
    def __init__(self, payload, status_code=200):
        self.payload = payload
        self.status_code = status_code
        self.calls = []

    def request(self, method, url, json=None, headers=None, timeout=None):
        self.calls.append({"method": method, "url": url, "json": json, "headers": headers, "timeout": timeout})
        return FakeResponse(self.payload, self.status_code)

    def close(self):
        pass


def success_response(token="RT2", resume_token="RS2", host="rt2.example", port=444):
    return TokenResponse(
        success=True,
        token=token,
        resume_token=resume_token,
        realtime_server=RealtimeServerInfo(host=host, port=port, protocol="wss", udp_port=3000),
    )


def failure_response(code, error, status, retry_after=0):
    return TokenResponse(
        success=False,
        error=error,
        http_status=status,
        code=code,
        retry_after=retry_after,
    )


async def wait_for(predicate, timeout=1.0, interval=0.005):
    deadline = asyncio.get_running_loop().time() + timeout
    while asyncio.get_running_loop().time() < deadline:
        if predicate():
            return True
        await asyncio.sleep(interval)
    return predicate()


class ResumeWireTest(unittest.TestCase):
    def test_resume_uses_player_and_scoped_headers(self):
        session = FakeSession({
            "success": True,
            "token": "RT",
            "resume_token": "RS",
            "resume_expires_in": 900,
            "player_info": {"player_id": 7, "player_name": "Player", "room_id": "room", "is_host": True},
            "realtime_server": {"host": "rt.example", "port": 443, "protocol": "wss", "udp_port": 3000},
        })
        client = Client("KEY", session=session)
        response = resume(client, "PT", "RS")

        self.assertTrue(response.success)
        self.assertEqual(response.http_status, 200)
        self.assertEqual(response.token, "RT")
        self.assertEqual(response.resume_token, "RS")
        self.assertEqual(response.realtime_server.host, "rt.example")
        call = session.calls[-1]
        self.assertEqual(call["method"], "POST")
        self.assertTrue(call["url"].endswith("module/realtime.php/resume"))
        self.assertEqual(call["json"], {})
        self.assertEqual(call["headers"]["X-Game-Player-Token"], "PT")
        self.assertEqual(call["headers"]["X-Realtime-Resume-Token"], "RS")
        self.assertNotIn("RS", call["url"])

    def test_realtime_server_url_uses_advertised_coordinates(self):
        server = RealtimeServerInfo(host="worker.example", port=444, protocol="wss", udp_port=3000)
        self.assertEqual(realtime_server_url(server), "wss://worker.example:444")
        self.assertEqual(realtime_server_url(None), "wss://realtime.michitai.com")
        self.assertEqual(realtime_server_url(server, None), "wss://worker.example:444")

    def test_recovery_configuration_is_bounded(self):
        with self.assertRaises(ValueError):
            RealtimeRecovery(max_attempts=0, resume=lambda context: None)
        with self.assertRaises(ValueError):
            RealtimeRecovery(base_delay_ms=10001, resume=lambda context: None)
        with self.assertRaises(ValueError):
            RealtimeRecovery(base_delay_ms=5000, max_delay_ms=4999, resume=lambda context: None)
        with self.assertRaises(ValueError):
            RealtimeRecovery()
        with self.assertRaises(ValueError):
            RealtimeRecovery(client=object(), player_token="PT", resume_token="RS", resume=lambda context: None)


class RealtimeRecoveryTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.fake_ws = FakeWebsocketsModule()
        self._old_websockets = sys.modules.get("websockets")
        sys.modules["websockets"] = self.fake_ws
        self._wake_patch = patch.object(Realtime, "_wake_up_server", staticmethod(lambda: None))
        self._wake_patch.start()

    def tearDown(self):
        self._wake_patch.stop()
        if self._old_websockets is None:
            sys.modules.pop("websockets", None)
        else:
            sys.modules["websockets"] = self._old_websockets

    def make_realtime(self, resume_callback, **overrides):
        options = {
            "resume": resume_callback,
            "max_attempts": 3,
            "base_delay_ms": 1,
            "max_delay_ms": 2,
        }
        options.update(overrides)
        rt = Realtime("wss://rt1.example", recovery=RealtimeRecovery(**options))
        rt._test_events = []
        rt.on_reconnecting = lambda attempt, delay, error: rt._test_events.append(("reconnecting", attempt, delay, error))
        rt.on_recovered = lambda response, attempt: rt._test_events.append(("recovered", attempt, response))
        rt.on_recovery_failed = lambda error, attempts: rt._test_events.append(("failed", attempts, error))
        rt.on_error = lambda message, error: rt._test_events.append(("error", message, error))
        return rt

    async def close_initial(self, rt):
        await wait_for(lambda: len(self.fake_ws.sockets) == 1)
        self.fake_ws.sockets[0].server_close()

    async def test_successful_recovery_reconnects_with_returned_coordinates(self):
        calls = []

        async def resume_callback(context):
            calls.append(context)
            return success_response()

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "recovered" for event in rt._test_events)))
        self.assertEqual(len(calls), 1)
        self.assertEqual(calls[0].attempt, 1)
        self.assertEqual(rt._token, "RT2")
        self.assertEqual(rt._url, "wss://rt2.example:444")
        self.assertEqual(len(self.fake_ws.calls), 2)
        self.assertEqual(self.fake_ws.calls[1]["url"], "wss://rt2.example:444?client=json")
        delays = [event[2] for event in rt._test_events if event[0] == "reconnecting"]
        self.assertEqual(delays, [0])
        self.assertFalse(rt.recovering)
        self.assertTrue(rt.is_connected)
        await rt.disconnect()

    async def test_builtin_resume_uses_client_credentials_and_updates_resume_token(self):
        payloads = [
            ({"success": False, "error": "temporary", "code": "target_unavailable"}, 503),
            ({
                "success": True,
                "token": "RT2",
                "resume_token": "RS2",
                "player_info": {"player_id": 7, "player_name": "Player", "room_id": "room", "is_host": False},
                "realtime_server": {"host": "rt2.example", "port": 444, "protocol": "wss", "udp_port": 3000},
            }, 200),
        ]

        class QueuedSession(FakeSession):
            def __init__(self):
                super().__init__({})
                self.calls = []

            def request(self, method, url, json=None, headers=None, timeout=None):
                self.calls.append({"method": method, "url": url, "json": json, "headers": headers, "timeout": timeout})
                payload, status = payloads.pop(0)
                return FakeResponse(payload, status)

        session = QueuedSession()
        client = Client("KEY", session=session)
        recovery = RealtimeRecovery(
            client=client,
            player_token="PT",
            resume_token="RS",
            max_attempts=2,
            base_delay_ms=1,
            max_delay_ms=2,
        )
        rt = Realtime("wss://rt1.example", recovery=recovery)
        events = []
        rt.on_recovered = lambda response, attempt: events.append((response, attempt))
        self.assertTrue(await rt.connect("RT1"))
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: bool(events)))
        self.assertEqual(len(session.calls), 2)
        self.assertEqual(session.calls[0]["headers"]["X-Realtime-Resume-Token"], "RS")
        self.assertEqual(session.calls[1]["headers"]["X-Realtime-Resume-Token"], "RS")
        self.assertEqual(session.calls[1]["headers"]["X-Game-Player-Token"], "PT")
        self.assertEqual(recovery.resume_token, "RS2")
        self.assertEqual(events[0][1], 2)
        self.assertEqual(rt._token, "RT2")
        await rt.disconnect()

    async def test_transient_resume_failure_retries_with_bounded_retry_after_delay(self):
        responses = [
            failure_response("target_unavailable", "temporary", 503, retry_after=1),
            success_response(),
        ]
        calls = []

        async def resume_callback(context):
            calls.append(context)
            return responses.pop(0)

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "recovered" for event in rt._test_events)))
        self.assertEqual(len(calls), 2)
        delays = [event[2] for event in rt._test_events if event[0] == "reconnecting"]
        self.assertEqual(delays, [0, 2])  # retry_after=1s is capped by max_delay_ms=2
        recovered = [event for event in rt._test_events if event[0] == "recovered"][0]
        self.assertEqual(recovered[1], 2)
        await rt.disconnect()

    async def test_terminal_credential_failure_stops_immediately(self):
        calls = []

        async def resume_callback(context):
            calls.append(context)
            return failure_response("invalid_resume_token", "invalid", 401)

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "failed" for event in rt._test_events)))
        self.assertEqual(len(calls), 1)
        failure = [event for event in rt._test_events if event[0] == "failed"][0]
        self.assertEqual(failure[1], 1)
        self.assertEqual(failure[2].code, "invalid_resume_token")
        self.assertTrue(failure[2].terminal)
        self.assertEqual(len(self.fake_ws.calls), 1)
        await rt.disconnect()

    async def test_replacement_connect_failure_consumes_bounded_attempts(self):
        async def resume_callback(context):
            return success_response(token="RT" + str(context.attempt + 1))

        rt = self.make_realtime(resume_callback, max_attempts=2)
        self.assertTrue(await rt.connect("RT1"))
        self.fake_ws.connect_failures = 3
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "failed" for event in rt._test_events)))
        failure = [event for event in rt._test_events if event[0] == "failed"][0]
        self.assertEqual(failure[1], 2)
        self.assertEqual(len(self.fake_ws.calls), 3)  # initial + two bounded replacements
        self.assertFalse(any(event[0] == "recovered" for event in rt._test_events))
        await rt.disconnect()

    async def test_replacement_close_before_welcome_consumes_bounded_attempts(self):
        async def resume_callback(context):
            return success_response(token="RT" + str(context.attempt + 1))

        rt = self.make_realtime(resume_callback, max_attempts=2)
        self.assertTrue(await rt.connect("RT1"))
        self.fake_ws.close_replacements = True
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "failed" for event in rt._test_events)))
        failure = [event for event in rt._test_events if event[0] == "failed"][0]
        self.assertEqual(failure[1], 2)
        self.assertEqual(len(self.fake_ws.calls), 3)
        self.assertFalse(any(event[0] == "recovered" for event in rt._test_events))
        await asyncio.sleep(0.05)
        self.assertEqual(len(self.fake_ws.calls), 3)
        await rt.disconnect()

    async def test_explicit_disconnect_cancels_recovery_backoff(self):
        first = asyncio.Event()
        calls = []

        async def resume_callback(context):
            calls.append(context)
            first.set()
            return failure_response("target_unavailable", "temporary", 503)

        rt = self.make_realtime(resume_callback, max_attempts=3, base_delay_ms=50, max_delay_ms=50)
        self.assertTrue(await rt.connect("RT1"))
        await self.close_initial(rt)
        self.assertTrue(await wait_for(lambda: len(calls) == 1))
        self.assertTrue(await wait_for(lambda: len([e for e in rt._test_events if e[0] == "reconnecting"]) == 2))

        await rt.disconnect()
        await asyncio.sleep(0.08)
        self.assertEqual(len(calls), 1)
        self.assertFalse(any(event[0] in {"recovered", "failed"} for event in rt._test_events))
        self.assertFalse(rt.recovering)

    async def test_intentional_close_does_not_start_recovery(self):
        calls = []

        async def resume_callback(context):
            calls.append(context)
            return success_response()

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        await rt.disconnect()
        await asyncio.sleep(0.03)
        self.assertEqual(calls, [])
        self.assertEqual(len(self.fake_ws.calls), 1)
        self.assertFalse(rt.recovering)

    async def test_stale_close_generation_does_not_start_recovery(self):
        calls = []

        async def resume_callback(context):
            calls.append(context)
            return success_response()

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        stale_ws = FakeWebSocket(welcome=False)
        stale_task = asyncio.ensure_future(rt._listen(stale_ws, rt._session_epoch - 1))
        stale_ws.server_close()
        await stale_task
        await asyncio.sleep(0.02)

        self.assertEqual(calls, [])
        self.assertFalse(rt.recovering)
        self.assertTrue(rt.is_connected)
        await rt.disconnect()

    async def test_initial_connect_failure_does_not_start_recovery(self):
        self.fake_ws.connect_failures = 1
        calls = []

        async def resume_callback(context):
            calls.append(context)
            return success_response()

        rt = self.make_realtime(resume_callback)
        self.assertFalse(await rt.connect("RT1"))
        await asyncio.sleep(0.03)
        self.assertEqual(calls, [])
        self.assertFalse(rt.recovering)
        await rt.disconnect()

    async def test_manual_connect_wins_over_in_flight_recovery(self):
        resume_started = asyncio.Event()
        allow_resume = asyncio.Event()

        async def resume_callback(context):
            resume_started.set()
            await allow_resume.wait()
            return success_response()

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        await self.close_initial(rt)
        self.assertTrue(await wait_for(lambda: resume_started.is_set()))

        self.assertTrue(await rt.connect("RT_MANUAL"))
        allow_resume.set()
        await asyncio.sleep(0.03)
        self.assertEqual(len(self.fake_ws.calls), 2)  # initial + manual only
        self.assertEqual(rt._token, "RT_MANUAL")
        self.assertFalse(any(event[0] == "recovered" for event in rt._test_events))
        await rt.disconnect()

    async def test_udp_rebind_is_attempted_after_recovered_session_is_ready(self):
        udp_calls = []

        async def resume_callback(context):
            return success_response()

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        self.assertTrue(await wait_for(lambda: rt.connection_id == _CONNECTION_ID))
        rt._udp_bound = True

        async def fake_connect_udp():
            udp_calls.append(rt.connection_id)
            return True

        rt.connect_udp = fake_connect_udp
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "recovered" for event in rt._test_events)))
        self.assertEqual(udp_calls, [_CONNECTION_ID])
        self.assertFalse(any(event[0] == "error" for event in rt._test_events))
        await rt.disconnect()

    async def test_udp_rebind_failure_is_nonfatal(self):
        udp_calls = []

        async def resume_callback(context):
            return success_response()

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        self.assertTrue(await wait_for(lambda: rt.connection_id == _CONNECTION_ID))
        rt._udp_bound = True

        async def fake_connect_udp():
            udp_calls.append(rt.connection_id)
            return False

        rt.connect_udp = fake_connect_udp
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "recovered" for event in rt._test_events)))
        self.assertEqual(udp_calls, [_CONNECTION_ID])
        errors = [event for event in rt._test_events if event[0] == "error"]
        self.assertEqual(len(errors), 1)
        self.assertIn("UDP rebind failed", errors[0][1])
        self.assertTrue(rt.is_connected)
        await rt.disconnect()

    async def test_udp_is_not_rebound_when_it_was_not_in_use(self):
        udp_calls = []

        async def resume_callback(context):
            return success_response()

        rt = self.make_realtime(resume_callback)

        async def fake_connect_udp():
            udp_calls.append(rt.connection_id)
            return True

        rt.connect_udp = fake_connect_udp
        self.assertTrue(await rt.connect("RT1"))
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "recovered" for event in rt._test_events)))
        self.assertEqual(udp_calls, [])
        await rt.disconnect()

    async def test_malformed_resume_response_is_terminal(self):
        calls = []

        async def resume_callback(context):
            calls.append(context)
            return object()

        rt = self.make_realtime(resume_callback)
        self.assertTrue(await rt.connect("RT1"))
        await self.close_initial(rt)

        self.assertTrue(await wait_for(lambda: any(event[0] == "failed" for event in rt._test_events)))
        self.assertEqual(len(calls), 1)
        failure = [event for event in rt._test_events if event[0] == "failed"][0]
        self.assertEqual(failure[2].code, "invalid_resume_response")
        self.assertTrue(failure[2].terminal)
        await rt.disconnect()


if __name__ == "__main__":
    unittest.main()
