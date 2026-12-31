# Hosted camps · 0.2.1 local preview

Use [Play Linux Camp.command](../Play%20Linux%20Camp.command) for the [Linux dedicated server](LinuxServer.md) or [Play Local Camp.command](../Play%20Local%20Camp.command) for the independent Mac host. Both launch the [Shipping game](../Saved/OnlineCamp/Builds/Rylra.app) as a visitor. They keep separate worlds. There is no hosting bill. The public [itch.io build](https://ericlewis.itch.io/rylra-salt-reach) is still 0.1.0 and supports private LAN camps.

## Play on this Mac

1. In Finder, double-click **Play Local Camp.command**. The launcher waits for the server to load the world, validate its listener and confirm that the camp is ready.
2. Build something with **F**. Quit the game and leave Terminal open. The server keeps the world available. The clock, fuel consumption and camp wear pause when no survivors are present.
3. Press **Return** in that window to open the game again. The same visitor returns to the same world.
4. After quitting the game, type **Q** and press **Return** to save and stop. **Control-C** also requests shutdown. The next launch reopens this camp.

The local preview binds UDP port 7777 on `127.0.0.1`. Other computers cannot use that address. Putting the Mac to sleep, turning it off or losing the server process ends availability. The saved world remains on disk. This launcher uses Python 3, which is installed on the development Mac.

## Connect friends later

A future internet deployment needs a separate, reachable machine running a matching build. Each player opens the regular 0.2.1 app and chooses **Escape → Play with friends → Paste invitation → Join camp**. The invited player needs outbound UDP access to the server. The server needs a reachable IPv4 address and its game port permitted by the network. No public matchmaking, Epic login or VPN is part of this path. The LAN host button continues to start a player-hosted private game. Keep that port private.

The hosted game accepts up to four connected survivors. Its process takes no player seat. Quitting a game client leaves the server and other players running. Everyone with a valid invitation can change the base, take items or remove locks. Share invitations privately.

## Run the server without opening the game

Run these commands from the project root. Use the same camp name and port on both commands. The second command copies an invitation for this Mac to the clipboard. Run it in another terminal while the camp is up.

```sh
python3 -B Tools/Rylra/host_camp.py start --camp meadow --port 7777
python3 -B Tools/Rylra/host_camp.py invite --camp meadow --port 7777 --seat 1
```

Use `--output /path/to/a/new/private/file` to avoid the clipboard. The file contains a secret. Each numbered invitation is reusable and can be replaced independently. To retire number 2, stop the server, run `python3 -B Tools/Rylra/host_camp.py rotate --camp meadow --seat 2`, then restart. Rotation changes access and preserves the players' saves. Invitation numbers do not assign characters.

The launcher defaults to the local preview app. Use `--app /path/to/Rylra.app` for another matching package. The server-only `--editor` option starts the UE 5.9 editor in dedicated mode and uses the project's `Saved` directory. Development and editor hosts are restricted to loopback by the launcher. Reserve non-loopback `--bind` and the matching `invite --address` for a separately reviewed Shipping deployment. Opening a firewall, changing a router or renting a server is outside the local test.

## Saves, access and recovery

The packaged game stores its files below this Finder **Go to Folder** location.

```text
~/Library/Containers/local.rylra.saltreach/Data/Library/Application Support/Epic/Rylra/Saved
```

| Path under Saved | Purpose |
| --- | --- |
| `SaveGames/Rylra_Online_meadow.sav` and `SaveGames/Rylra_Online_meadow_B.sav` | Alternating complete snapshots of the shared world and individual characters |
| `SaveGames/Rylra_Visitor_<world>.sav` | The returning player's private identifier for this world |
| `OnlineCamps/meadow.access` | Four private DTLS credentials on the host. The launcher creates this file with owner-only access. |
| `OnlineCamps/meadow.ready` | Temporary process ID and bound port. The launcher checks both before opening the client. |

Stop the game and server before taking a backup. Keep the two world files together. Back up each player's visitor file privately. Keep the server access file separate from any shared package. Losing a visitor file gives that player a new character. Losing the server access file requires new invitations. Leave out the temporary readiness file when restoring.

The server checks both generations at startup and loads the newest readable version 3 snapshot for Meadow Reach. If both existing files are incompatible, startup stops to protect them. One server at a time may write a named camp on this machine. Existing solo and player-hosted LAN worlds remain in their original slots. The hosted preview starts its own world.

## Implementation

- The game mode (`OutlandsGameMode.cpp`) owns the camp inventory and shared field state. Each remote controller owns one visitor pack. A packaged Game target uses an unattended listener with NullRHI and a non-playing local controller. The [standard Unreal dedicated server target](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-dedicated-servers-in-unreal-engine) requires a source engine. The local dedicated process was exercised through Unreal Editor.
- The session (`RylraCoopSession.cpp`) validates the complete invitation. The game passes only a public key identifier through the travel URL. The secret goes to [Unreal's DTLS handler](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/PluginIndex/DTLSHandlerComponent) through the game instance. Hosted admission requires [net.AllowEncryption=2](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-console-variables-reference) and an encrypted connection. The local automatic join reads the key on this machine and follows the same network path.
- The survival component (`OutlandsSurvivalComponent.cpp`) saves on guest departure, during normal world shutdown, after changes and periodically during play. Shared state survives a completely empty crew. The server can see network addresses, gameplay actions, visitor identifiers and saved inventories. Never post invites, visitor files or raw logs.

The Mac preview is locally signed for development. Its game data is cooked from the migrated project. A public release needs distribution signing, notarization and download verification. The engine marks its DTLS plugin experimental. Test across physical machines, including ordinary residential networks, before making a public connectivity claim.

## Reproduce the local tests

See the [0.2.1 results](Proof/Server/README.md) for the current packages, save migration and connection checks. The older results below describe the previous network version.

Use the Shipping game for ordinary play. Development and editor runs can open a separate Unreal tracing listener even with the game bound to loopback. Run instrumentation on an isolated development machine. Both local launchers use Shipping clients.

Run from the project root. The Shipping check uses the same local join path as the launcher. The Development checks use separate Gauntlet processes and disposable save slots. They launch local game windows when requested. The last command uses Unreal Editor as a dedicated server and editor game clients.

```sh
python3 -B Tools/Rylra/test_host_camp.py
python3 -B Tools/Rylra/smoke_online.py --recovery
dev="$PWD/Saved/OnlineCamp/Builds/development/Rylra.app"
python3 -B Tools/Rylra/test_online.py --app "$dev" --render --crew --admission
python3 -B Tools/Rylra/test_online.py --app "$dev" --emulate --crew
python3 -B Tools/Rylra/test_coop.py --app "$dev" --recovery
python3 -B Tools/Rylra/test_coop.py --app "$dev" --crew
python3 -B Tools/Rylra/test_online.py --admission
```

The test controller (`RylraCoopTestController.cpp`) positions two visitors beside the same building plot and grants construction supplies to the first visitor. It runs only in a non-Shipping test with loopback and a matching disposable world. Clients submit normal construction and inventory requests. Restart checks run against the saved camp without that setup. The local launcher works without these test fixtures.

## Earlier 0.2.0 test evidence · December 25, 2026

All tests ran on one Apple silicon Mac. These were separate game processes. There was no public endpoint or second physical Mac. Network emulation changed the packets exchanged by the local processes. It cannot establish connectivity through a residential router.

| Check | Observed result |
| --- | --- |
| [Shipping package](Proof/Hosted/shipping-package.json) | Build 61469031.0.42. The app passed strict local code signature checks. Thirteen game containers matched the previously reviewed data. Three config files changed in the remaining archive. |
| [Mac launcher](Proof/Hosted/launcher.json) | macOS opened two successive clients against one server. Both joined automatically. The test added a disposable solo slot and muted headless client switches to the normal launch arguments. |
| [Shipping restarts and recovery](Proof/Hosted/shipping.json) | The first run saved generation 4. The second loaded 4 and saved 7. A competing writer was refused. An incompatible generation 7 recovered from 6. Two incompatible snapshots stopped startup without a write. The host listened only on loopback. |
| [Editor dedicated server](Proof/Hosted/dedicated.json) | The world loaded without a local player. Remote construction, storage, departure, a cold restart and both returns passed. Invalid credentials and a plain join were refused. |
| [Development game](Proof/Hosted/development-package.json) and [online tests](Proof/Hosted/online.json) | The first player built a foundation and storage, spending 13 of 60 timber. They stored 2 and left. A second player took 1. After restart the builder had 45, the second player had 1 and the crate held 1. The replacement invitation restored the original visitor. The retired one failed. |
| [Network emulation](Proof/Hosted/emulation.json) | Both ends confirmed [Unreal's packet settings](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-network-emulation-in-unreal-engine) of 35–55 ms outgoing delay and 1% packet loss. Four survivors saw each other and a fifth received the full-crew message. |
| [LAN recovery](../Saved/PlaytestHistory/Pre-0.2.1/Docs/Proof/Hosted/lan-recovery.json) and [LAN crew](Proof/Hosted/lan-crew.json) | The original LAN flow retained its separate inventory, construction, duplicate refusal and server shutdown behavior. |

Two idle Shipping server samples were 2,020 and 2,044 MiB resident memory, with 1.4% and 1.6% CPU reported by macOS. These are point samples on the development Mac. They do not set a minimum machine specification.

[Friends menu](Proof/Hosted/friends.png) · [Connected](Proof/Hosted/connected.png) · [After construction](Proof/Hosted/built.png) · [After restarting the server](Proof/Hosted/restored.png)
