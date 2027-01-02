# Michitai Multiplayer SDK

Official multi-language client SDKs for the [Michitai Multiplayer API](https://api.michitai.com). The SDK helps game developers add player accounts, presence, matchmaking, rooms, realtime messaging, social features, leaderboards, moderation, cloud-stored game data, regional service discovery, and verifiable deterministic gameplay without building that infrastructure from scratch.

This repository contains parallel implementations for Unity, .NET, Java, Python, and C++, plus the MNS Unity Android notification preview. The implementations share the same core API concepts and broad endpoint coverage while using idiomatic serialization, concurrency, and platform integrations for each runtime.

> **License notice:** this SDK is distributed under the proprietary, service-only [Michitai Service SDK License](LICENSE). It is not an open-source license. You may integrate, modify, and bundle the SDK in applications that use the Michitai service, including commercial games, subject to the license terms.

## Contents

- [Version support policy](#version-support-policy)
- [Feature overview](#feature-overview)
- [Repository layout](#repository-layout)
- [SDK matrix](#sdk-matrix)
- [Getting started](#getting-started)
- [Python](#python) · [.NET](#net) · [Unity](#unity) · [Java](#java) · [C++](#c)
- [Realtime messaging](#realtime-messaging)
- [Standard gameplay flow](#standard-gameplay-flow)
- [Error handling and typed data](#error-handling-and-typed-data)
- [Security guidance](#security-guidance)
- [Regional deployments](#regional-deployments)
- [Steam and Google Play integration](#steam-and-google-play-integration)
- [Deterministic verification (DVS)](#deterministic-verification-dvs)
- [Verification commands](#verification-commands)
- [Documentation and support](#documentation-and-support)
- [License](#license)

## Version support policy

Only the newest release of each SDK is supported. All older SDK releases are **no longer supported** and are no longer offered for download.

| SDK | Supported version | Status | Notes |
| --- | --- | --- | --- |
| Unity | `2.2.0` | Supported | Three-layer `MICHITAI.MULTIPLAYER` / `CORE` / `MODULE` layout (`.asmdef` assemblies) |
| .NET | `2.2.0` | Supported | Three-layer `MICHITAI.MULTIPLAYER` / `CORE` / `MODULE` layout |
| Java | `2.2.0` | Supported | Three-layer `multiplayer` / `core` / `module` packages |
| Python | `2.2.0` | Supported | Three-layer `multiplayer` / `core` / `module` packages |
| C++ (incl. Unreal preview) | `2.2.0` | Supported | Three-layer `michitai_multiplayer` / `core` / `module` targets |
| JavaScript | `2.2.0` | Supported | Three-layer exports (`./core`, `./module`); distributed via [api.michitai.com/platform/javascript/](https://api.michitai.com/platform/javascript/) (no mirror in this repo) |
| MNS Unity | `1.0.0-alpha.3` | Supported (preview) | Independent Android notification preview (`/api/module/mns/v1/devices/`) |

All earlier releases — including `2.1.1`, `2.1.0`, `2.0.1-alpha.1`, `2.0.0`, all `1.x` releases, and MNS Unity `1.0.0-alpha.1`/`1.0.0-alpha.2` — are **no longer supported**. Versioned archives and SHA-256 checksums are published at [api.michitai.com/api/#sdk-versions](https://api.michitai.com/api/#sdk-versions).

## Three-layer architecture

As of `2.2.0`, every game SDK separates shared transport from Core (`/api/core/*`) and optional Module (`/api/module/*`) services with zero circular dependencies:

```text
MICHITAI.MULTIPLAYER              (shared HTTP transport, Client, ApiResponse, Errors, TokenBudget, OperationIds, GameCapabilities, SdkVersion)
   └── MICHITAI.MULTIPLAYER.CORE     (/api/core/* services, Steam/GooglePlay helpers, local NameRules/TextFilter)
          └── MICHITAI.MULTIPLAYER.MODULE  (/api/module/* services: Analytics, Dvs, Growth, LiveOps, Logic, Moderation API, Realtime/MRE, Saves)
```

`Client` is pure HTTP transport and no longer holds module methods or properties.

- **Unity:** `MICHITAI.MULTIPLAYER.asmdef`, `Core/MICHITAI.MULTIPLAYER.CORE.asmdef`, `Module/MICHITAI.MULTIPLAYER.MODULE.asmdef`.
- **.NET:** `Michitai.Multiplayer`, `Michitai.Multiplayer.Core.*`, `Michitai.Multiplayer.Module.*`.
- **Java:** `com.michitai.multiplayer`, `com.michitai.multiplayer.core.*`, `com.michitai.multiplayer.module.*`.
- **Python:** `multiplayer` (`Client`), `multiplayer.core` (`CoreClient`), `multiplayer.module` (`ModuleClient`, `attach_modules`), and `MultiplayerClient` umbrella.
- **C++:** CMake targets `michitai_multiplayer`, `michitai_multiplayer_core`, `michitai_multiplayer_module`, plus `multiplayer_sdk` umbrella target.
- **JavaScript:** package exports `.`, `./core`, `./module`, `./module/realtime` (with `./realtime` compatibility alias).

`mns-unity` (`MICHITAI.MNS`) remains independent.

## Feature overview

- **Player identity** — guest accounts, Steam sign-in, Google Play sign-in, persistent per-player credentials, key rotation, account deletion and restoration.
- **Presence and lifecycle** — authentication, heartbeats, logout, online status, typed player metadata, and administrative banning workflows.
- **Rooms and matchmaking** — direct rooms, password-protected lobbies, host controls, join approval flows, invites, player lists, and room lifecycle management.
- **Realtime networking** — reliable WebSocket messaging for control traffic plus an optional UDP channel for high-frequency, latest-wins state updates.
- **Room coordination** — targeted actions, pending action review and completion, targeted updates, and polling-based fallback flows.
- **Social systems** — friend lookup by public tag, friend requests, friend lists, Steam friend discovery, and room invites.
- **Progression and data** — typed per-player data, global game data, ranked leaderboard queries, and server time synchronization.
- **Safety and moderation** — server-authoritative text censoring, local fast-path filtering, configurable display-name rules, and evasion-resistant normalization.
- **Regional deployments** — service-node discovery and game-to-home-node resolution for geographically pinned deployments.
- **Deterministic verification** — Unity DVS support for deterministic replay, protected progression, match verification, replay manifests, and reviewer workers.

## Repository layout

```text
multiplayer-sdk/
├── cpp/       C++17 SDK, CMake static library, and console example
├── dotnet/    .NET 8 C# SDK and console example
├── java/      Java 11+ SDK, Maven project, reference example, and mock-server harness
├── mns-unity/ MICHITAI.MNS Android notification preview and Offline Orchard sample
├── python/    Python 3.9+ package and end-to-end example
├── unity/     Unity project, Unity C# SDK, platform integrations, and samples
└── LICENSE    Michitai Service SDK License
```

## SDK matrix

| SDK | Current version | Runtime / toolchain | Distribution model | Notes |
| --- | --- | --- | --- | --- |
| [Unity](unity/) | `2.2.0` | Unity `6000.4.0f1` (project version) | Source scripts copied into `Assets` | Uses `JsonUtility`, 3 `.asmdef` assemblies; includes DVS, Steam, Google Play, and realtime support |
| [.NET](dotnet/) | `2.2.0` | .NET 8 SDK | Source-based C# SDK | Uses `System.Text.Json`; suitable for console, server, desktop, and tools |
| [Java](java/) | `2.2.0` | Java 11+, Maven | Locally built Maven artifact (`2.2.0`) | Uses Jackson and `java.net.http`; includes a local mock-server test harness |
| [Python](python/) | `2.2.0` | Python 3.9+ | pip-installable package | Core uses `requests`; realtime requires the `websockets` extra |
| [C++](cpp/) | `2.2.0` | C++17 compiler, CMake 3.20+ | CMake library targets | Uses pinned `nlohmann_json`, `cpr`, libcurl, and platform sockets |
| [MNS Unity](mns-unity/) | `1.0.0-alpha.3` | Unity 6 + Android | Source scripts copied into `Assets` | `MICHITAI.MNS` Android push/notification preview (`1.0.0-alpha.3`) with REST fallback; see [mns-unity/README.md](mns-unity/README.md) |

Core REST APIs and the realtime transport are implemented across the five game SDKs. The repository also contains analytics, cloud saves, LiveOps, growth, and regional routing APIs, with availability varying by language. Check each SDK source and guide for its current coverage. Provider sign-in endpoints are available in all SDKs; native helpers for minting provider credentials differ by platform. Steam client helpers are included for Unity, .NET, and C++. Google Play Games and Play Integrity native bridges are included for Unity Android. DVS is currently implemented in the Unity SDK. MNS Unity is a separate Android notification preview and does not change the five-SDK multiplayer surface.

## Getting started

Clone the repository and enter its root directory:

```bash
git clone https://github.com/levandovici/multiplayer-sdk.git
cd multiplayer-sdk
```

### 1. Create API credentials

Create or open a game project in the Michitai API cabinet and copy:

- the **public API token** — identifies the game and may be embedded in shipped game clients;
- the **private API token** — an administrative credential for trusted server-side tools only.

Most gameplay clients should be constructed with only the public token. Player registration returns a separate per-player private key; that key authenticates subsequent player-scoped operations.

### 2. Choose an SDK

The examples below use only the public API token. Replace `PUBLIC_API_TOKEN` with your own value. Do not use production credentials when running the mutation-heavy demo programs.

---

## Python

### Install

The package is named `michitai-multiplayer` and the import module is named `multiplayer`. From the repository root:

```bash
python -m pip install ./python
python -m pip install "./python[realtime]"   # optional realtime support
```

For development inside `python/`:

```bash
python -m pip install -e ".[realtime]"
```

### Minimal example

```python
from multiplayer import CoreClient  # or MultiplayerClient for core + modules

client = CoreClient("PUBLIC_API_TOKEN")

registration = client.players.register("PlayerOne", {"level": 1})
if not registration.success:
    raise RuntimeError(registration.error)

player_token = registration.private_key
auth = client.players.authenticate(player_token)
if not auth.success:
    raise RuntimeError(auth.error)

room = client.rooms.create(
    player_token,
    "Lobby 1",
    max_players=4,
    realtime=True,
)
if not room.success:
    raise RuntimeError(room.error)

print(room.room_id)
```

Run the full live-API demonstration after replacing its placeholder credentials:

```bash
python python/Game.py
```

The Python package has its own focused guide at [python/README.md](python/README.md). It also includes game-home routing through `client.regions`, cloud save slots through `client.saves`, and LiveOps and growth APIs.

---

## .NET

### Integrate or build

The .NET implementation is source-based. Copy `dotnet/Multiplayer/` into an application or use the included project as a reference. To build the bundled console project:

```bash
dotnet build dotnet/Michitai.sln
```

Run the live-API demonstration after replacing the placeholder credentials in `dotnet/Game.cs`:

```bash
dotnet run --project dotnet/Michitai.csproj
```

### Minimal example

```csharp
using System;
using Michitai.Multiplayer;
using Michitai.Multiplayer.Core.Players;
using Michitai.Multiplayer.Core.Rooms;

var client = new Client("PUBLIC_API_TOKEN");

var registration = await Players.RegisterPlayer<object>(client, "PlayerOne");
if (!registration.Success)
    throw new InvalidOperationException(registration.Error);

string playerToken = registration.Private_key;
var auth = await Players.AuthenticatePlayer<object>(client, playerToken);
if (!auth.Success)
    throw new InvalidOperationException(auth.Error);

var room = await Rooms.CreateRoomAsync<object, object>(
    client,
    playerToken,
    "Lobby 1",
    maxPlayers: 4,
    realtime: true);
if (!room.Success)
    throw new InvalidOperationException(room.Error);

Console.WriteLine(room.Room_id);
```

---

## Unity

### Integrate

Open `unity/` directly as a Unity project, or copy `unity/Assets/Scripts/Multiplayer/` into your project's `Assets` folder. Preserve the supplied `.meta` files and `.asmdef` assembly definitions (`MICHITAI.MULTIPLAYER`, `MICHITAI.MULTIPLAYER.CORE`, `MICHITAI.MULTIPLAYER.MODULE`), especially when using the DVS Roslyn analyzer. The included project was authored with Unity `6000.4.0f1`.

The Unity SDK uses Unity-specific JSON formatting. Keep `useUnityFormat: true` when constructing the client.

### Minimal example

```csharp
using System;
using UnityEngine;
using Michitai.Multiplayer;
using Michitai.Multiplayer.Core.Players;
using Michitai.Multiplayer.Core.Rooms;

public class MultiplayerExample : MonoBehaviour
{
    [Serializable]
    public class PlayerData
    {
        public int level = 1;
    }

    [Serializable]
    public class RulesData
    {
    }

    private async void Start()
    {
        var client = new Client("PUBLIC_API_TOKEN", useUnityFormat: true);

        var registration = await Players.RegisterPlayer<PlayerData>(
            client, "PlayerOne", new PlayerData());
        if (!registration.success)
        {
            Debug.LogError(registration.error);
            return;
        }

        var auth = await Players.AuthenticatePlayer<PlayerData>(
            client, registration.private_key);
        if (!auth.success)
        {
            Debug.LogError(auth.error);
            return;
        }

        var room = await Rooms.CreateRoomAsync<PlayerData, RulesData>(
            client,
            registration.private_key,
            "Lobby 1",
            password: null,
            maxPlayers: 4,
            realtime: true);
        if (!room.success)
        {
            Debug.LogError(room.error);
            return;
        }

        Debug.Log(room.room_id);
    }
}
```

Open `unity/Assets/Scenes/Demo.unity` for the live-API flow. Set the serialized API tokens on the demo component before entering Play mode.

---

## Java

### Build and install locally

```bash
mvn -f java/pom.xml package
mvn -f java/pom.xml install
```

After installing to the local Maven repository, depend on:

```xml
<dependency>
  <groupId>com.michitai</groupId>
  <artifactId>multiplayer</artifactId>
  <version>2.2.0</version>
</dependency>
```

### Minimal example

```java
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.core.players.PlayerAuthResponse;
import com.michitai.multiplayer.core.players.PlayerRegisterResponse;
import com.michitai.multiplayer.core.players.Players;
import com.michitai.multiplayer.core.rooms.RoomCreateResponse;
import com.michitai.multiplayer.core.rooms.Rooms;

public class Example {
    public static void main(String[] args) throws Exception {
        Client client = new Client("PUBLIC_API_TOKEN");

        PlayerRegisterResponse registration =
            Players.registerPlayer(client, "PlayerOne", null);
        if (!registration.isSuccess()) {
            throw new IllegalStateException(registration.getError());
        }

        String playerToken = registration.getPrivateKey();
        PlayerAuthResponse<?> auth = Players.authenticatePlayer(client, playerToken);
        if (!auth.isSuccess()) {
            throw new IllegalStateException(auth.getError());
        }

        RoomCreateResponse room = Rooms.createRoom(
            client,
            playerToken,
            "Lobby 1",
            4,
            null,   // password
            false,  // hostSwitch
            true,   // canLeaveRoom
            true,   // realtime
            null,   // playerData
            null);  // rules
        if (!room.isSuccess()) {
            throw new IllegalStateException(room.getError());
        }

        System.out.println(room.getRoomId());
    }
}
```

`java/Game.java` is a comprehensive reference implementation. `java/src/test/java/com/michitai/multiplayer/SdkTests.java` contains a standalone mock-server harness that exercises request construction and deserialization without live API credentials. Run it with `java -cp "java/target/classes;java/target/test-classes;java/lib/*" com.michitai.multiplayer.SdkTests` on Windows, or replace `;` with `:` on macOS and Linux.

---

## C++

### Build

```bash
cmake -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build --config Release
```

CMake fetches pinned versions of `nlohmann_json` and `cpr` on first configure. The build produces `michitai_multiplayer`, `michitai_multiplayer_core`, `michitai_multiplayer_module`, the `multiplayer_sdk` umbrella target, and the `game_example` executable.

To embed the SDK in a CMake project, add the `cpp/` directory and link the target:

```cmake
add_subdirectory(path/to/multiplayer-sdk/cpp cpp-sdk-build)
target_link_libraries(your_game PRIVATE multiplayer_sdk)
```

### Minimal example

```cpp
#include <iostream>
#include <optional>
#include <stdexcept>
#include <michitai/multiplayer/Client.h>
#include <michitai/multiplayer/Core/Players/Players.h>
#include <michitai/multiplayer/Core/Rooms/Rooms.h>

using namespace michitai::multiplayer;

int main() {
    try {
        Client client("PUBLIC_API_TOKEN");

        auto registration = players::Players::registerPlayer(client, "PlayerOne");
        if (!registration.success) {
            throw std::runtime_error(registration.error);
        }

        auto auth = players::Players::authenticatePlayer(client, registration.privateKey);
        if (!auth.success) {
            throw std::runtime_error(auth.error);
        }

        auto room = rooms::Rooms::createRoom(
            client,
            registration.privateKey,
            "Lobby 1",
            4,
            std::nullopt,  // password
            false,         // hostSwitch
            true);         // realtime
        if (!room.success) {
            throw std::runtime_error(room.error);
        }

        std::cout << room.roomId << '\n';
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
    return 0;
}
```

Optional Steam demo support is described in the commented block in [cpp/CMakeLists.txt](cpp/CMakeLists.txt) and in [cpp/include/michitai/multiplayer/Core/Steam/SteamTicket.h](cpp/include/michitai/multiplayer/Core/Steam/SteamTicket.h).

## Realtime messaging

Realtime rooms use two complementary channels:

1. **WebSocket (TCP)** — reliable, ordered control and gameplay messages;
2. **UDP** — optional unreliable datagrams for high-frequency state such as movement, input, or transient actor positions.

UDP packets carry a sender-assigned sequence number and are treated as latest-wins. When UDP is unavailable or unsupported — for example in WebGL — the SDK falls back to the WebSocket channel. One player connection can hold one WebSocket connection and one UDP binding.

Python example:

```python
from multiplayer.module.realtime import Realtime, RoomTargetPlayer, get_token, realtime_server_url

async def connect_realtime(client, player_token):
    token = get_token(client, player_token)
    if not token.success:
        raise RuntimeError(token.error)

    realtime = Realtime(realtime_websocket_url=realtime_server_url(token.realtime_server))
    if await realtime.connect(token.token):
        await realtime.connect_udp()  # optional fast lane

        realtime.on_receive = lambda command, data, sender: print(
            command, data, sender.player_name if sender else "unknown"
        )

        await realtime.send(
            RoomTargetPlayer.ALL,
            "ability_used",
            {"ability": "dash"},
        )
        await realtime.send_unreliable(
            RoomTargetPlayer.OTHERS,
            "position",
            {"x": 10.0, "y": 4.5},
        )
```

Create rooms with `realtime=True` before connecting. Realtime authentication tokens are sent in headers where the platform supports them, keeping credentials out of URLs and logs.

## Standard gameplay flow

Most integrations follow this sequence:

1. **Register or sign in** — create a guest account or use a provider credential.
2. **Persist the player key** — store the returned per-player private key using platform-appropriate secure storage.
3. **Authenticate and heartbeat** — establish a session and maintain presence while the game is online.
4. **Find players** — list or create a matchmaking lobby, request approval, use a direct invite, or create a room directly.
5. **Start the room** — the host starts matchmaking or configures a direct room.
6. **Exchange gameplay traffic** — use realtime messages for low-latency play, actions for host-approved commands, and updates for targeted state synchronization.
7. **Persist results** — update typed player data, game data, rankings, or verified progression.
8. **Clean up** — leave or stop rooms, logout when appropriate, and rotate exposed credentials.

## Error handling and typed data

Responses derive from a common API response shape containing at least:

- `success` — whether the service accepted the operation;
- `error` — the machine-facing service error string when unsuccessful;
- typed error information in SDKs that expose endpoint-specific error enums.

Always check `success` before using response payload fields. API-level failures are represented in response objects; transport and deserialization failures are handled according to each language's error model.

The SDKs support typed nested payloads for player data, room rules, game data, action data, and update data:

- Python uses dictionaries or dataclasses;
- .NET uses generic classes serialized by `System.Text.Json`;
- Unity uses serializable classes serialized by `JsonUtility`;
- Java uses Jackson-annotated classes;
- C++ uses `nlohmann::json` or types with JSON serializers.

## Security guidance

- **Never ship the private API token in a player-facing build.** It is required only for administrative operations such as player lists, bans, unbans, and privileged game-data updates. Use it only in trusted server-side or operator tooling.
- **Treat each player's private key as a credential.** Persist it securely, do not hardcode it, and rotate it if exposure is suspected.
- **Keep debug response logging disabled in production.** Full responses can contain credentials or sensitive player data.
- **Do not place credentials in URLs.** The SDK sends API, player, and realtime credentials as headers where supported.
- **Use fresh provider credentials.** Steam tickets and Google Play server auth codes are single-use; request a new one for every login.
- **Require explicit user consent for account restoration.** Do not automatically clear a pending account deletion.
- **Use disposable development projects for demos.** The examples create players, rooms, and data and may modify global game data.
- **Prefer the default HTTPS endpoints** unless you are intentionally testing against a controlled local deployment.

## Regional deployments

The `Regions` API exposes the enabled service-node directory and resolves which node hosts a game. Player accounts, rooms, leaderboards, and related game state live on that home node and do not roam between nodes.

Python supports capability-aware version 2 route resolution. For regional deployments:

1. query discovery from the central API endpoint;
2. resolve the game's public API key to its home node;
3. construct subsequent REST clients with that node's API URL;
4. use the realtime endpoint associated with the resolved node where applicable.

## Steam and Google Play integration

All SDKs can call the provider sign-in endpoints when Steam or Google Play accounts are enabled for the project.

- **Steam:** Unity, .NET, and C++ include helpers for initializing Steamworks and minting single-use web auth tickets. Steamworks redistributables are governed by Valve's terms and are not included. Java and Python expose the sign-in API but leave ticket minting to an appropriate Steamworks binding.
- **Google Play:** Unity includes Android bridges for Play Games sign-in, server auth-code retrieval, and Play Integrity token generation. Other SDKs expose the sign-in API for use with platform-specific Google integrations.

Provider sign-in can create a new account, return an existing provider-linked account, or link a provider identity to an existing player token.

## Deterministic verification (DVS)

The Unity SDK includes DVS components for deterministic replay-backed verification:

- canonical binary encoding and seeded randomness;
- deterministic simulation contracts through `IDVSSimulation`;
- command recording, checkpointed replay, and transcript generation;
- protected progression and verified leaderboards;
- manifest-pinned outcome verification;
- reviewer enrollment and signing;
- a Roslyn analyzer that flags nondeterministic time, randomness, physics, threading, ordering, and portability risks.

Start with:

- [unity/Assets/Samples/DvsXp/README.md](unity/Assets/Samples/DvsXp/README.md) — end-to-end protected XP sample;
- [unity/Assets/Scripts/Multiplayer/Module/Dvs/Analyzers/AnalyzerDiagnostics.md](unity/Assets/Scripts/Multiplayer/Module/Dvs/Analyzers/AnalyzerDiagnostics.md) — analyzer diagnostics and deterministic replay review guidance.

DVS gameplay code must be deterministic. In particular, replay logic should use fixed ticks instead of frame time, seeded `DvsRandom` instead of system randomness, canonical serialization, and stable ordering.

## Verification commands

Useful local validation commands from the repository root:

```bash
# Python syntax/package sanity check
python -m compileall python/multiplayer

# .NET build
dotnet build dotnet/Michitai.sln

# Java compile and test-compile
mvn -f java/pom.xml package

# C++ configure and build
cmake -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build --config Release
```

For Unity, open the project in Unity and confirm that scripts compile without Console errors. The Java mock-server harness and Unity DVS sample provide additional implementation-specific verification paths.

The end-to-end `Game` examples require real API credentials and a reachable Michitai API deployment. They are integration demonstrations, not unit tests.

## Documentation and support

- Service home: <https://api.michitai.com>
- API documentation: <https://api.michitai.com/api/>
- SDK versions and downloads: <https://api.michitai.com/api/#sdk-versions>
- SDK issues and fixes: <https://api.michitai.com/docs/sdk-issues/>
- Python SDK guide: [python/README.md](python/README.md)
- MNS Unity preview guide: [mns-unity/README.md](mns-unity/README.md)
- DVS Unity sample: [unity/Assets/Samples/DvsXp/README.md](unity/Assets/Samples/DvsXp/README.md)
- Support and licensing permissions: <support@michitai.com>

## License

Copyright (c) 2026 Nichita Levandovici. All rights reserved.

Use, modification, and distribution are governed by the [Michitai Service SDK License](LICENSE). Service access, subscriptions, usage limits, and third-party component licenses are separate from the SDK permissions granted there.
