# Protected XP in Unity

Open `ProtectedXp.unity` in the SDK's Unity project, or copy the archive's `Multiplayer` and `Samples` folders into your project's `Assets` folder and open the scene there. Keep the supplied script metadata with the scene. Select **Protected XP** in the Hierarchy and enter the game's public API key and home API URL (including `/api`). In Play mode, enter an existing player token. The sample signs in, reads the node-local game and player IDs, and sends player heartbeats during the session. The scene keeps the player token in memory.

## Run a match

1. Enable verified XP in the game owner's cabinet. On the participant device, connect and select **Record and submit score**. The sample registers a one-player roster, starts the match, records an add-three command at tick zero, and builds the upload from the coordinator's accepted receipts. The SDK records checkpoints at ticks 2, 4 and 5.
2. Connect ten other eligible provider-linked accounts and select **Serve as reviewer** on each Windows device. Reviewers can enroll before the owner enables verification. Each worker polls, checks the assignment, replays the score locally, and signs its result. With too few available reviewers, **Watch match** shows **Verification delayed**. To resume watching after reconnecting, paste the match ID.
3. After the voting window closes with eight matching approvals and no conflicting evidence, the participant sees `COMMITTED` and the updated XP. The sample pays the nonnegative final score, including the deterministic per-tick bonus. Retrying the same match and input IDs issues one credit.
4. Disable verification in the cabinet, select **Refresh progress**, then **Save 25 more unverified XP**. The verified balance stays visible. Re-enable verification, confirm discard or archive in the cabinet, and refresh. The player returns to the last verified balance. Owner controls stay in the cabinet.

## Integrate into a game

Unity checks simulation code when scripts compile. The guide in `Multiplayer/Module/Dvs/Analyzers/AnalyzerDiagnostics.md` covers each diagnostic and the cross-device replay check.

Use the same `Client` as the existing Unity SDK player methods, with `using Michitai.Multiplayer.Module.Dvs;`. Use `DvsClient.ConnectAsync` to sign in, or pass the node-local game and player IDs from an existing authenticated session to the constructor. Keep the match UUID, input UUIDs and mode revision across retries. Generate new UUIDs for new commands or matches.

```csharp
var session = await DvsClient.ConnectAsync(client, playerToken, ct);
var progress = await session.GetProgressAsync(ct);
var match = await session.CreateAsync(matchId, participantIds, progress.revision, ct);
// Each other participant calls JoinAsync(matchId, progress.revision, ct) on their session.
await match.StartAsync(ct);
await match.RecordAsync(inputId, 0, ScoreCommand.Add, 3, ct);
await match.SubmitAsync(ct);

session.StatusChanged += (id, state) => ShowMatchStatus(id, state.status, state.verification_delayed);
await session.WatchAsync(matchId, ct);
var current = await session.GetProgressAsync(ct);
```

`WatchAsync` reports status changes, including reviewer shortages, and returns on commit, cancellation, expiry or rejection. Pass a cancellation token for the scene or session lifetime. `GetStatusAsync` supports a one-time read. `SaveUnverifiedAsync(previous, xp, ct)` sends the revision and version from the last read. A `DvsRequestException` carries the HTTP status and service error. On a 409, refresh progress or match status before deciding whether the same operation still applies. A verified ranking is available through `GetLeaderboardAsync`.

The verifier accepts an `IDvsSigner` that provides a raw 32-byte Ed25519 public key and a 64-byte signature. The included Windows implementation persists each seed under current-user DPAPI and reopens the same identity on restart. Use a stable scope per service, game and player. On other platforms, supply a platform-backed signer and construct `DvsVerifier` with it. The recorder, progress API and status watcher do not need a signing key. The default worker accepts the legacy protected `sample.score` v1 profile. Its polling loop reports temporary failures through `RetryScheduled` and accepts cancellation.

For a registered outcome-only replay profile, register the bundled factory once in a `DvsImplementationRegistry`, resolve the installed digest or active target through `DvsManifestClient`, and pass the resulting `DvsManifestBinding` to `DvsClient.ConnectAsync` or the client constructor. Create the match with `CreateManifestAsync(matchId, roster, initialValues, ct)`, send schema-encoded commands with `RecordManifestAsync`, join with `JoinManifestAsync`, and submit through the same `SubmitAsync`. A verifier constructed as `new DvsVerifier(client, signer, binding)` enrolls for that exact digest and replays only the implementation already installed in the running build; no replay code is downloaded. Manifest matches return outcome-only terminal statuses and never change protected XP.

The managed signing library is the netstandard2.0 binary from Chaos.NaCl.Standard 1.0.0. Its SHA-256 is `f442b14191f55536e7b72ec83a056f5ed1c55aaa2f44a0f95f00a4a24a286311`. The upstream license is included beside the DLL. [NuGet package](https://www.nuget.org/packages/Chaos.NaCl.Standard/1.0.0)

For an operator-configured linked pilot, create a match with `CreateLinkedPilotAsync(matchId, roster)`, join with revision 0 and construct each consenting worker with `new DvsVerifier(client, signer, allowLinkedPilot: true)`. The roster supports 1 to 100 participants. A successful pilot ends at `VERIFIED` with `dry_run=true` and leaves protected balances untouched.

## Repeat the acceptance test

In the API repository, point `BASE_URI`, `API_TOKEN` and the normal PHP database environment at a fresh, disposable loopback Phase 3 stack with a seeded game, PHP and the authenticated coordinator running. The database name must begin with `test_`. The CLI and PHP server must share their session directory. Set `DVS_PHP_DB_HOST` to a PHP PDO host/port string if the SQL port differs from the default. Run the test with a licensed Windows Unity 6 editor.

```powershell
python tests/Dvs/run-unity-xp.py --unity "C:/Program Files/Unity/Hub/Editor/<version>/Editor/Unity.exe"
```

The test imports a temporary project, opens the shipped scene, uses eleven test accounts and ten separate signing identities, and checks a delayed match, replay, duplicate submission, rankings, cabinet transitions, stale-save rejection and a mode change during worker polling. The test fixture supplies synthetic provider links. The owner session is confined to the editor test.
