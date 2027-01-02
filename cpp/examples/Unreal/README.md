# Unreal Engine adapter (preview)

Thin runtime plugin wrapping the Michitai Multiplayer REST API with engine-native
types. It exists so Unreal projects integrate through `UGameInstanceSubsystem`
or Blueprint async nodes instead of hand-rolling HTTP. This is a **preview
prototype**, not a supported SDK release — see the honest scope below.

## What it covers

- Guest player registration, token authentication, heartbeat, server time
- Durable analytics batch submission (`POST /api/module/analytics/batch`) with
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

### Native TCP/TLS preview

Use a bridge exposing `MreTCPVersion() == 1`. Call `SelectTcp` on the
game thread with the allowed paths, every party member's paths, whether
datagrams are required and the TCP preference. An unset result means
no common profile. True selects TCP and false selects QUIC.

Configure `UMultiplayerSubsystem` with the discovered game home. Call
`EnterMre(Player, Region, Operation, RoomId, bTcpTls, Callback)` with
an empty room ID to create or the host's ID to join. Keep the operation
and request identical on uncertain retries. Check the HTTP status and
success before reading the room ID and epoch. Use `TicketMre` and pass
its successful response body to `ConnectGrant` on the world subsystem.
Supply the matching room, epoch and profile. Suspend before repeating
ticket issuance and `ConnectGrant` for the same worker. Never log tickets.

TCP supports reliable commands only. Wait for `CommandPending()` to
clear before the next send. The subsystem retains one operation across
suspend and retries its original sequence and bytes. An acknowledgement
does not commit a durable game effect. End the match on state loss.
Only the disposable home currently admits new TCP rooms.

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
engine/toolchain versions are recorded in `docs/versions/api-3.0/API-3.0-BASELINE.md`.

## Sprint and Blueprint quickstart

Copy `Sample/Sprint.h` and `Sample/Sprint.cpp` into your project's game module.
Add `Multiplayer` and `InputCore` to the module dependencies. Build the editor,
create an empty level, place one Sprint actor, and save as `/Game/Sprint`.
Select it as Game Default Map for packaging. Use the default local player
controller and HUD. Press Space three times in Play In Editor, or connect
your own button to Step. Without a role the second lane mirrors your steps
locally. The two-player test uses a separate private Win64 setup.

The HUD shows each player's last absolute step, the reliable cursor and
outgoing sequence. At the finish it records +4 and +5 with sample.score v1,
initial score 7, seed 42, five ticks and checkpoint interval 2. Review Score
recomputes checkpoints and the result. A changed result must fail. Local
comparison never awards XP.

### Connect a Blueprint

1. Get the Multiplayer Mre world subsystem. Bind Packet Received and Status
   Changed before calling Connect Match. Make an Mre Destination from the
   home placement, then pass the short-lived ticket separately. Never store
   credentials on the actor or in a map. Keep the existing relay path when
   Available is false. A second pending attempt fails without cancelling the first.
2. Use the Connected pin to enable Send Frame. Use Failed for rejection or
   cancellation. Read Diagnostics for the cursor, latest attempted sequence,
   state and resume eligibility. Packet sender IDs are decimal strings so
   every uint64 survives Blueprint conversion.
3. Use reliable frames for the finish and sequenced frames for movement.
   Send Frame keeps the last 128 successfully queued inputs across Suspend.
   The lower-level C++ Send bypasses this history. After Resume Match succeeds
   with a fresh ticket, call Replay Inputs with the last application-confirmed
   frame (-1 for none). Use increasing frame numbers within one match.
   Replays preserve frame and payload and use a new transport sequence.
   Deduplicate by player and frame. False means disconnected, an invalid
   boundary, missing history or a send failure that may follow partial delivery.
   Recover from an authoritative snapshot in that case. Reset Match clears history.
4. For the coordinator, configure the game instance Multiplayer subsystem
   with the trusted HTTPS home and game credential. Call Get Dvs Status with
   a roster player's token and the match UUID. This is a single read.
   Check Success before Status and Verification Delayed. Poll pending states
   at three-second intervals and stop on terminal outcomes. VERIFIED can
   describe dry-run verification. Only COMMITTED confirms settlement.

The API checkout's `tests/SdkUnreal/MRE.md` describes the generated map,
automated PIE check and two-process loopback drill. The drill's placement,
player IDs, signal directory and frame-two replay boundary are fixtures.
