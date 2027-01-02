# Michitai Multiplayer API — Python SDK

Official Python client for the [Multiplayer API](https://api.michitai.com) —
player accounts, game rooms, matchmaking, leaderboards, game data storage,
server time sync and realtime (WebSocket) updates.

## Install

Download the latest supported versioned ZIP (for example `python-SDK-2.2.0.zip`) from the [Python SDK page](https://api.michitai.com/platform/python/)
and extract it next to your game code, or install this directory with pip. Only the newest release is supported; older versions are no longer supported:

```bash
pip install .            # core SDK (requires `requests`)
pip install .[realtime]  # + `websockets` for realtime rooms
```

## Three-layer architecture

As of `2.2.0`, the SDK separates shared transport from Core and optional Module services:

- **`multiplayer`** — pure HTTP `Client`, `ApiResponse`, `errors`, `token_budget`, `operations`.
- **`multiplayer.core`** — `CoreClient` and `/api/core/*` services (`players`, `rooms`, `actions`, `updates`, `matchmaking`, `matchmaking_requests`, `leaderboard`, `games`, `friends`, `time`, `regions`, local `moderation.name_rules` / `moderation.text_filter`).
- **`multiplayer.module`** — `ModuleClient`, `attach_modules(client)`, and optional `/api/module/*` services (`analytics`, `dvs`, `growth`, `liveops`, `logic`, server `moderation`, `realtime` / `mre`, `saves`).
- **`MultiplayerClient`** — convenience umbrella subclassing `CoreClient` and attaching all module facades.

## Quick start

```python
from multiplayer import MultiplayerClient

client = MultiplayerClient("YOUR_API_TOKEN", "YOUR_PRIVATE_TOKEN")

# Or use Core-only:
# from multiplayer.core import CoreClient
# client = CoreClient("YOUR_API_TOKEN")

# Register & authenticate a player
reg = client.players.register("PlayerOne", {"level": 1, "class": "mage"})
player_token = reg.private_key

auth = client.players.authenticate(player_token)
print(auth.player.player_name)

# Rooms
room = client.rooms.create(player_token, "Lobby 1", max_players=4)
client.rooms.heartbeat(player_token)

# Matchmaking, leaderboard, time, game data — see Game.py
```

## Regions and discovery v2

`client.regions.resolve_game(api_key)` preserves the legacy scalar-body POST
contract. Pass `route_version=2` to opt into additive typed routing; the result
exposes `routing` plus normalized server-echoed `capabilities`. Use
`supports_route_capability()` rather than version sniffing. Compatibility mode
still routes only to the pinned legacy home.

```python
from multiplayer import supports_route_capability

resolution = client.regions.resolve_game(api_key, route_version=2)
if supports_route_capability(resolution, "discovery_v2"):
    print(resolution.routing.primary, resolution.routing.expires_at)
```

## API surface

| Service | Access | Covers |
|---|---|---|
| `client.players` | `core/game_players.php`, `core/game_data.php/player/*` | register, authenticate, heartbeat, logout, rename, ban/unban, get/update player data |
| `client.rooms` | `core/game_room.php/*` | create, list, join, leave, players, heartbeat, current, stop, kick, password |
| `client.actions` | `core/game_room.php/actions*` | submit, poll, pending, complete |
| `client.updates` | `core/game_room.php/updates*` | send updates, poll updates |
| `client.matchmaking` | `core/matchmaking.php/*` | list, create, current, direct join, leave, players, heartbeat, remove, start, stop, kick, password |
| `client.matchmaking_requests` | `core/matchmaking.php/*/request|response|status` | approval-based join flow |
| `client.leaderboard` | `core/leaderboard.php` | ranked queries on player-data fields |
| `client.games` | `core/game_players.php/list`, `core/game_data.php/game/*` | list all players, get/update global game data |
| `client.time` | `core/time.php` | server UTC time, optional offset |
| `client.analytics` | `core/capabilities.php`, `/api/module/analytics/batch` | explicit memory-only gameplay analytics batching |
| `client.saves` | `/api/module/saves/*` | conditional player cloud saves with explicit version conflicts |
| `client.liveops` / `client.growth` | `/api/module/liveops/*`, `/api/module/growth/*` | config/events, campaigns, rewards, referrals |
| `Realtime` | `module/realtime.php/token` + `module/realtime.php/resume` + `wss://realtime.michitai.com` | token, scoped resume + asyncio WebSocket/UDP client |

All responses are dataclasses extending `ApiResponse` — check `response.success`,
`response.error`, `response.error_type` (typed enum) and `response.error_message`.
Optional `data_cls`/`rules_cls` arguments deserialize nested payloads
(`player_data`, `rules`, `data`, …) into your own dataclasses.

## Gameplay analytics preview

`client.analytics` is an explicit memory-only schema-1 queue. Collection stays
disabled until the game passes a player token and explicit permission to
`initialize()`; the client then probes `core/capabilities.php` and enables only when
the authoritative home advertises `analytics_batch` schema 1. A missing route,
disabled policy or unfamiliar schema fails closed.

```python
if client.analytics.initialize(player_token, permission=True):
    client.analytics.track_session_started()   # or track("level_completed", ...)
    result = client.analytics.flush()          # deliberate attempt; no auto-retry
    print(result.status, result.accepted, result.retry_after)
```

Schema 1 currently accepts the ten documented session/tutorial/level/room/match
event names with properties fixed to `{"platform": "desktop"}`. Batch, session
and event IDs are lowercase UUIDv4 values. If a flush outcome is ambiguous the
exact pending payload is retained for a deliberate identical replay; validated
requests can cost tokens even when replayed. `pause()`, `resume()` and
`shutdown()` control the local queue. There is no disk persistence or
background worker, so persist the serialized batch yourself if the game needs
process-crash durability.

## Conditional player saves

`client.saves` exposes the eight per-player cloud-save slots when the game
home advertises `features.player_saves`. Writes are deliberately split into
create and update so one device cannot overwrite another silently. Create
sends `If-None-Match: *`; update requires the complete quoted ETag from the
read or write that established the revision being replaced.

```python
# Pass an exact JSON object string when byte representation matters.
created = client.saves.create(player_token, 0, '{"chapter":1,"large":123456789012345678901234567890}')
if created.is_version_conflict:
    print("another device already created slot 0", created.version, created.etag)

read = client.saves.get(player_token, 0)
if read.success:
    # Python parses oversized integers exactly; the raw input string is never
    # reserialized before transmission either.
    payload = dict(read.payload)
    payload["chapter"] = 2
    updated = client.saves.update(player_token, 0, payload, read.etag)
    if updated.is_version_conflict:
        # Read again, merge the winning document and retry deliberately.
        print("save conflict at version", updated.version, "current etag", updated.etag)
```

An empty slot is HTTP 404 rather than an exception. Admitted reads cost 1
token and writes cost 3, including empty reads and version conflicts. Treat
save documents as untrusted player-controlled data; protected progression
belongs in DVS.

## LiveOps and growth

`client.liveops` covers the published remote-config document, scheduled
events, player campaigns/rewards and the owner authoring endpoints;
`client.growth` covers referral programs.

```python
# cache-aware read: sends the client revision and the stored ETag as
# validators, reuses the last good snapshot on 304 and even offline
# (offline_fallback is then true). Server responses stay authoritative.
cfg = client.liveops.get_config("production")
if cfg.success:
    print(cfg.revision, cfg.config)

snapshot = client.liveops.export_cache()   # JSON-safe dict
client.liveops.import_cache(snapshot)      # returns imported entries
client.liveops.invalidate_cache()          # or per resource/environment

# player helpers; fetching campaigns records exposure:
campaigns = client.liveops.player_campaigns(player_token)
client.liveops.trigger_campaign(player_token, "welcome-back")
client.liveops.claim_reward(player_token, "daily-login")

# growth attribution:
code = client.growth.mint_code(player_token, "launch-referrals")
claim = client.growth.claim_referral(player_token, code.code)
```

Owner helpers (`preview_config`, `draft_config`, `publish_config`,
`rollback_config`, `config_revisions`, campaign create/update/list/transition/
outcomes, reward create/list, `growth.create_program`/`list_programs`) send
the private token — construct the client with it only in server-side tooling,
never in a shipped game client. Raw reads (`fetch_config`/`fetch_events`)
remain available when you want to manage validators yourself.

## Exactly-once mutations with operation IDs

Mutations that create or change durable state — player registration, room
create/join, action submit/complete, update sends, matchmaking
create/join/start, join-request submit/respond and realtime token claims —
carry an `operation_id` the server binds to the request contents. If the
response is lost to a timeout or disconnect, retrying with the **same**
operation ID replays the committed outcome instead of creating a duplicate.

The SDK generates a fresh cryptographically random ID per call. To survive
process restarts or user-initiated retries, pass your own stable ID and reuse
it for the same logical operation:

```python
from multiplayer import generate_operation_id

op_id = generate_operation_id()  # persist with your UI state
res = client.rooms.create(player_token, "Lobby", operation_id=op_id)
# after a timeout, retrying the same logical operation replays — no duplicate:
res = client.rooms.create(player_token, "Lobby", operation_id=op_id)
```

Rules: 8-64 chars from `[A-Za-z0-9_-]` for player-scoped operations, 32-64
for registration (generated IDs are 48 chars, valid for both). Reusing an ID
with different contents, or for a different room/request, is rejected with
`operation_conflict`. Registration operation IDs are replay capabilities —
generate them with `generate_operation_id()` and keep them out of logs.

## Realtime (async)

```python
from multiplayer.module.realtime import Realtime, RealtimeRecovery, RoomTargetPlayer, realtime_server_url

token = Realtime.get_token(client, player_token)
recovery = RealtimeRecovery(
    client=client,
    player_token=player_token,
    resume_token=token.resume_token,
)
rt = Realtime(realtime_server_url(token.realtime_server), recovery=recovery)
await rt.connect(token.token)

rt.on_receive = lambda cmd, data, sender: print(cmd, data, sender.player_name)
rt.on_reconnecting = lambda attempt, delay_ms, error: print("reconnecting", attempt)
rt.on_recovered = lambda resumed, attempt: resync_authoritative_state()
rt.on_recovery_failed = lambda error, attempts: show_login_or_rejoin_ui(error)
await rt.send(RoomTargetPlayer.ALL, "move", {"x": 1, "y": 2})
```

When a realtime-enabled room moves between same-region workers, the scoped
resume credential can rebind the existing session to the new ownership epoch.
Recovery is opt-in through `RealtimeRecovery`. It starts only after an
established WebSocket closes unexpectedly; `disconnect()`, a manual `connect()`
and stale close events cancel or ignore it. Each bounded attempt performs the
idempotent `module/realtime.php/resume` exchange, uses the returned current relay
coordinates and reconnects with the same credential. The first attempt is
immediate; later attempts use exponential backoff (default 500 ms base, 5 s
cap, five attempts). Invalid, expired, rotated, revoked or conflicting
credentials stop immediately, while transport and temporary handoff failures
retry. If UDP was in use, one UDP rebind is attempted after the replacement
socket is ready; failure leaves the session usable over WebSocket.

Transport recovery does not replay messages or restore game simulation state.
Use `on_recovered` to resynchronize authoritative state, and treat
`on_recovery_failed` as the point where normal rejoin/login UI is required.

## License

Copyright (c) 2026 Nichita Levandovici. All rights reserved.

Licensed under the [Michitai Service SDK License](https://api.michitai.com/SDK-LICENSE).
You may integrate, modify and bundle this SDK in applications that use the
Michitai service, including commercial games. Standalone SDK resale, relicensing
and harmful modifications are prohibited. Service subscriptions and usage limits
are separate from SDK permissions. Third-party components retain their own
licenses, and valid licenses for earlier releases are not revoked.

Discovery v2 clients may use `client.regions.refresh_route(api_key, allocation_revision=...)` to refresh a central compatibility route generation; numbered workers are not exposed yet.
