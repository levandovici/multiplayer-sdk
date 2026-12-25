# Unreal Engine adapter (preview)

Thin runtime plugin wrapping the Michitai Multiplayer REST API with engine-native
types. It exists so Unreal projects integrate through `UGameInstanceSubsystem`
or Blueprint async nodes instead of hand-rolling HTTP. This is a **preview
prototype**, not a supported SDK release — see the honest scope below.

## What it covers

- Guest player registration, token authentication, heartbeat, server time
- Durable analytics batch submission (`POST /api/events.php/batch`) with
  wire-exact v4 GUID/second-precision timestamp validation client-side
- Cache-aware LiveOps config/events reads: ETag/`If-None-Match` conditional
  requests, 304 cache hits, snapshot export/import and last-good offline
  fallback, mirroring the six typed SDKs
- Player-facing LiveOps operations: campaign fetch/trigger/opt-out, reward
  claims and growth referral mint/claim, wire-exact against the same contract
- DVS local replay v1: canonical binary encoding, SplitMix64 randomness,
  transcript recorder and replay verification ported semantics-for-semantics
  from the Unity SDK and pinned against `tests/Dvs/v1.json` golden vectors
- Rooms: create/join/leave/current plus the updates channel
  (`POST /updates` batches, `GET /updates` long-poll with cursors) wrapped as
  subsystem methods and Blueprint async nodes
- Realtime: `UMultiplayerRealtimeClient` — the WebSocket control lane over
  `FWebSocketsModule` (token in the `X-Realtime-Token` upgrade header, which
  UE's implementation does send) plus the MUR1 UDP fast lane over engine
  sockets: BIND/MSG/ACK/PING wire codec, reliable resend, heartbeat,
  close/reopen recovery envelope handling — mirroring the JavaScript and
  Unity client semantics
- Blueprint async nodes for every subsystem operation plus a C++ `TFunction`
  API; DVS machinery is plain engine-agnostic C++ by design
- Transport isolated behind `IMultiplayerTransport` (engine `FHttpModule`
  implementation; tests can substitute a stub)
- Completion callbacks marshalled to the game thread; in-flight requests are
  cancelled when the game instance shuts down

## What it does not cover yet (honest scope)

- **Durable offline queue** — batch retries are the game's responsibility:
  persist the serialized batch and replay the identical payload; the server
  deduplicates by batch/event id. The Unity SDK's managed queue has no
  equivalent here yet.
- **Capabilities negotiation and DVS evidence signing** — open.
- **Matchmaking, friends, leaderboard, moderation** — the REST surface
  beyond rooms/LiveOps is not wrapped yet; call it directly through the same
  transport seam if needed.
- **Consoles** — desktop-first (Windows verified); other platforms untested.
- Owner/private-token endpoints are deliberately absent: they are server-side
  tooling and must never ship in a game client.

## Integration

1. Copy `Multiplayer/` into your project's `Plugins/` directory and recompile.
   No cpr, no libcurl, no third-party dependencies — only engine modules
   (`Core`, `CoreUObject`, `Engine`, `HTTP`, `Json`).
2. Configure once, early: `UMultiplayerSubsystem::Configure(ApiToken, BaseUrl)`
   or the matching Blueprint call. Use the **public** game key only.
3. Use the `Multiplayer *` async action nodes in Blueprint, or the subsystem
   directly in C++ — see `Sample/MultiplayerSampleActor.cpp` for the intended
   register → session-start → batch loop.
4. Batch ids, session ids and event ids must be v4-shaped lowercase GUIDs —
   use `UMultiplayerLibrary::NewV4Guid`/`MakeAnalyticsEvent`; raw
   `FGuid::NewGuid()` output does not guarantee the server's required
   version/variant bits on every platform.

## Optional private MRE runtime (Win64 preview)

Projects using C++ can add `Multiplayer` to their module dependencies and
include `MultiplayerMre.h`. Supply a trusted ABI 1 build of the Go
`mre/cmd/unityplugin` bridge at
`Plugins/Multiplayer/Binaries/Win64/michitai_mre.dll` before building.
The module stages that file loose. The SDK archive does not contain a DLL.
Restart the editor after changing the library because the Go runtime stays
loaded for the process lifetime.

Only opt in before match creation when the home advertises support for the
region and `UMultiplayerMre::Available()` succeeds. Keep the existing relay
for other new matches. Never change transports inside an admitted match.

1. On the game thread get `World->GetSubsystem<UMultiplayerMre>()`. Bind
   `OnStatus` and `OnMessage` before calling `Connect(Home, Ticket)`.
   Use a trusted placement and a short-lived ticket. Leave RootPEM empty
   for system trust or supply the lab CA from local configuration.
2. A true return starts an attempt. Wait for `connected` before calling
   `Send(bReliable, Tick, Bytes)`. Limit messages to 1024 bytes. A false
   send means the message was not queued. Copy callback data to retain it.
3. `Suspend()` cancels pending work or pauses an admitted match. Use
   `Resume(FreshTicket)` after admission to retain the reliable cursor and
   outgoing sequence. Retry initial admission with `Connect`. Treat
   `state_lost` and `session_lost` as terminal. Call `ResetMatch()` before
   a new match. World teardown closes the native handle automatically.

For a local Windows check in Git Bash, set `MRE_UNREAL_PLUGIN` to the
trusted DLL path and run `bash tests/SdkUnreal/run.sh` from the API checkout.
The editor suite exercises synthetic packets and native cancellation.
Packaged staging alone does not establish live cross-engine interoperability.

## Verification

`tests/SdkUnreal/run.sh` in the multiplayer-api repository builds a clean
scratch project against the installed engine, imports the plugin fresh,
compiles it, then runs the `Michitai.Multiplayer.*` automation specs inside
`UnrealEditor-Cmd`: in-process wire-shape checks (including the MUR1 UDP
codec round-trip), a loopback HTTP round-trip against a validating Python
stub covering the analytics, LiveOps/growth and rooms surface (the rooms
chain exercises register → create → join → updates batch → long-poll →
current → realtime-token mint → leave end to end), and the DVS v1
golden-vector suite (`tests/Dvs/v1.json`, the same fixture the .NET harness
verifies against). The harness then builds the game
target and packages a desktop player with RunUAT. Results and exact
engine/toolchain versions are recorded in `docs/API-3.0-BASELINE.md`.
