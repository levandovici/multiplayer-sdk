# DVS analyzer diagnostics

Import the Unity SDK with its `.meta` files. Unity uses the `RoslynAnalyzer` label on `Michitai.Dvs.Analyzers.dll` to run the checks when compiling scripts. The importer excludes the DLL from player assemblies. Select a diagnostic in the Unity Console to open its source location. [Unity analyzer installation](https://docs.unity3d.com/6000.0/Documentation/Manual/install-existing-analyzer.html)

The checks start at the constructors, field and property initializers, and replay interface members of concrete `IDVSSimulation` implementations. They follow calls to source helpers, including code in other files of the same compilation. For example, reading `Time.deltaTime` in a HUD is fine. Calling that HUD method from `Tick` brings the clock read into the replay path.

| ID | Default severity | What to review |
| --- | --- | --- |
| DVS001 | Error | Unity frame time, system clocks or elapsed process time affect replay. Express the rule in ticks. For a timed round, record a start tick and a duration in ticks. |
| DVS002 | Error | A system or Unity RNG, cryptographic RNG or new GUID supplies unrecorded randomness. Use the seeded `DvsRandom` for gameplay and serialize its state. Generate identifiers outside replay and pass them in as recorded inputs. |
| DVS003 | Error | The simulation queries live physics, input, files, network state or a native call recognized by the analyzer. Record authoritative inputs as commands, or use deterministic collision rules. |
| DVS004 | Information | A field or auto-property can hold mutable state and has no observed read from `WriteState` or its source helpers. Decide whether it affects a later tick. If it does, serialize it at a stable position. This includes the contents of readonly arrays. |
| DVS005 | Warning | An await, thread or task operation can change completion order. Iterating a hash set or dictionary can also apply updates in an unstable order. Consume recorded commands synchronously and sort collections by an explicit stable key. |
| DVS006 | Warning | Floating-point arithmetic, native byte layout and process-dependent hash codes need portability review. Choose a documented scale and rounding rule for fixed-point logic. Use the canonical writer for bytes and a stable hash for cross-process identifiers. |
| DVS007 | Warning | The implementation of a referenced library member is unavailable to the analyzer. Check its time sources, ordering, numeric rules and supported platforms. |

## Check a checkpoint

For each field that can affect the next tick, trace how `Initialize` sets it, how commands change it, and which canonical bytes `WriteState` emits. A read can be conditional, used only in a log, or written in a different order. The analyzer's coverage heuristic can miss all three. It also has limited visibility into dynamic dispatch, delegates, reflection and precompiled dependencies. Keep this review when the compiler reports zero diagnostics.

Record a representative match once, then replay **the same transcript and seed** on the target devices. Compare the result hash and every checkpoint, including ticks around overflow, rounding and simultaneous commands. Use the first differing checkpoint to narrow the investigation.

For a known-answer check, export the existing score fixture from the API repository root and import the resulting file as a Unity TextAsset.

```sh
python -c "import json,pathlib; p=pathlib.Path; p('score-v1.bytes').write_bytes(bytes.fromhex(json.loads(p('tests/Dvs/v1.json').read_text())['transcript']))"
```

Run this code on each target with the same `TextAsset recording`. A successful `Verify` checks all three recorded checkpoints. Both devices should log the result hash `b01099398ce27bbcb7ed256854acc338ba75af739e9d73d741dcb13dc4cbfb56`.

```csharp
var replay = Michitai.Multiplayer.Dvs.DvsReplay.Verify(recording.bytes,
    new Michitai.Multiplayer.Dvs.Samples.ScoreSimulation());
UnityEngine.Debug.Log(replay.ResultHash);
```

Severity follows the project's Roslyn configuration. For an intentionally derived cache, a local `#pragma warning disable DVS004` and matching `restore` can document the decision at its declaration. Revisit it when the simulation rules change.
