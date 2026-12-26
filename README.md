# Open Play for Unreal Engine

A project plugin for Unreal Engine 5.9: sign-in, rooms, the relay for matches without a server, matchmaking, game servers and tools for a bad line. It can be used from C++ and from Blueprint.

> [!WARNING]
> Version 0.1.0 has **not been built with Unreal Engine yet**. The core is compiled with clang and gcc and tested, also against a real local server. The engine module has only been checked against hand-written declarations of the engine's public API. Expect small fixes on the first build with the engine, and tell us about them.

## Install

1. Put this repository in `<your project>/Plugins/OpenPlay`, as a copy or as a submodule. Keep `THIRD-PARTY-NOTICES.md` in it.

   ```bash
   git submodule add https://github.com/ferdiunal/open-play-unreal.git Plugins/OpenPlay
   ```

2. Regenerate the project files and build. The project needs C++ code; the plugin turns on C++20 for its own modules only.
3. Open **Project Settings › Plugins › Open Play** and enter the address of the API and the id of the environment. They ship with the game, so a server key must never be put there.
4. To call the SDK from C++, add `"OpenPlay"` and `"OpenPlayCore"` to the dependencies in your `Build.cs`.

### As a package

Every version is also the npm package `@ferdiunal/open-play-unreal` on GitHub Packages. GitHub asks for a token with the scope `read:packages` even for public packages; without one, take the zip from [Releases](https://github.com/ferdiunal/open-play-unreal/releases) and unpack it in `Plugins`. In the folder of your project:

```bash
npm login --scope=@ferdiunal --auth-type=legacy --registry=https://npm.pkg.github.com   # once; the password is the token
npm pack @ferdiunal/open-play-unreal@0.1.0
mkdir -p Plugins/OpenPlay
tar -xzf ferdiunal-open-play-unreal-0.1.0.tgz --strip-components=1 -C Plugins/OpenPlay
```

To update, delete `Plugins/OpenPlay` and run the last three commands with the new version.

## Parts

| Part | What it is |
|---|---|
| `UOpenPlaySubsystem` | One per game instance. It has the events and the current state; `GetClient()` gives the whole SDK in C++. |
| Nodes under `Open Play` | One node per call, with `On Success` and `On Failure`. |
| `UOpenPlayRelayRoom` | The two channels of a room: the host publishes state, everybody publishes inputs. |
| `UOpenPlayNetClock` | The moment to draw a remote player at, so that movement is even on an uneven line. |
| `OpenPlayCore` | The SDK without the engine, in C++20: no exceptions, no RTTI, one thread. |

A match in Blueprint: `Sign In As Guest` → `Quick Join Or Create Room` → `Enter Relay Room` → `Start Hosting` (host) or `Start Seat Watch` (guest) → `Publish State` or `Publish Input`. The same in C++ is in [`Examples`](Examples); the engine does not build that folder, copy the files into your game.

## Good to know

- Results and events arrive on the game thread at the end of a frame. The nodes check that the object is still there; in C++ capture a `TWeakObjectPtr`.
- A command whose answer never came fails with the kind `Unknown Outcome`. It may have worked: read the state before you send it again.
- 64-bit numbers of the server are kept exactly. The JSON reader of the engine turns them into `double`; use `OpenPlay::ParseJson`.
- The sign-in is stored as plain text under `Saved/OpenPlay`. Set another store with `FOpenPlayModule::SetSecretStoreFactory` where the platform has a better place.
- A match ticket must not be part of a travel URL, because the engine writes those to its log. Send it with a server RPC after connecting.
- Every play window of the editor after the first is a player of its own. For a packaged game use `-OpenPlayProfile=name`.

## Status

The sources come from the Open Play repository, where the core is compiled with clang and gcc without warnings and its tests run with the address and undefined behaviour sanitizers. Changes made here are overwritten by the next release, so please open an issue instead.

What a machine with Unreal Engine 5.9 still has to show: the build of both modules on every platform you ship, the header the engine sends as `Origin`, how it treats redirects, play windows in the editor, and a packaged game.

## Licence

No licence has been chosen for Open Play's own code yet. The parts taken from other projects keep theirs; see [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).
