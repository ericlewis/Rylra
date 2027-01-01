# Rylra • Salt Reach

The sun is coming up over an abandoned pumping station in Meadow Reach. An inspection drone patrols the gantry, and the remaining supplies are behind a chain-link fence. Gather supplies, build a camp above the flood line and bring the supply radio back online. Salt Reach is a persistent survival game built with Unreal Engine 5.9. Play solo or invite up to three friends to a shared camp.

![The player approaching Intake 03 at sunrise in Meadow Reach](Docs/Proof/arrival.png)

**[Download the free Mac playtest on itch.io](https://ericlewis.itch.io/rylra-salt-reach)** · 0.1.0 · Apple silicon · macOS 14 or later · 6.9 GB

The itch.io page has an 18+ content check. Allow 17 GB for the ZIP and extracted game. Unzip the download, move **Rylra.app** to Applications and open it. The signed, notarized game runs without Unreal Editor. Friends should all download the same release. See the [quick start](Tools/Rylra/Store/Start%20Here.txt) and [release verification](Docs/Release/PublicPlaytest.md).

[First day](#first-day) · [Controls](#controls) · [Gameplay gallery](Docs/Proof/README.md) · [Multiplayer tests](Docs/Proof/Server/README.md) · [Project setup](#development)

## Hosted camp preview · 0.2.1

Double-click **[Play Linux Camp.command](Play%20Linux%20Camp.command)** in Finder to play on the dedicated server with the local Docker engine running. **[Play Local Camp.command](Play%20Local%20Camp.command)** starts the Mac host. Each has its own world. Both launchers open the game and join automatically. Use one at a time on the default port.

The [Linux server tests](Docs/Proof/Server/README.md#linux-dedicated-server) cover encrypted Mac connections, cold restarts and damaged saves. See [the four-player camp before and after migration](Docs/Proof/Server/README.md#a-four-player-camp-after-migration). The [private transfer copy](Docs/LinuxServer.md#private-linux-transfer-copy) includes the server and launcher for a separate Linux machine.

Quit the game and leave Terminal open to keep the camp running. Press **Return** there to rejoin or **Q** then **Return** to save and stop. Reopening the same launcher resumes the same camp. See [Linux server setup and saves](Docs/LinuxServer.md) before moving a world between hosts.

This preview costs $0 and uses loopback. Only this Mac can reach it. The local 0.2.1 app in `Saved/OnlineCamp/Builds` also accepts encrypted server invitations under **Escape → Play with friends → Paste invitation → Join camp**. A reachable host and matching 0.2.1 clients are required to play remotely. No cloud instance is running. See [hosted camps](Docs/HostedCamps.md) for access, saves, tests and limitations.

## Play on this Mac

The development Mac has a local 0.2.1 build at `Rylra.app` in the project root. The game starts in third person. Press **P** to switch to first person, **H** for help, **F5** to save or **Escape** for the menu. Solo play pauses while the menu is open.

Use **Play Rylra.command** to run from source or **Edit Rylra.command** to open the editor and press Play. Both use the UE 5.9 installation in `/Users/Shared/Epic Games/UE_5.9`. The first editor launch can take several minutes while Metal compiles shaders. The development game uses Metal SM6.

The editor and game both start on `/Game/Rylra/Maps/L_MeadowReach`. Its always-loaded terrain layer is `L_MeadowTerrain`. Use the generated **Rylra (Mac).xcworkspace** with the **RylraEditor** scheme for C++ work.

## Play with friends on a LAN

Use the same Rylra build on each Mac. Everyone needs a shared LAN or private VPN. Each camp belongs to the Mac that hosts it.

1. On the host, choose **Escape → Play with friends → Host shared camp** or press **Escape**, **F**, **H** in order. The game saves your solo progress and opens a separate camp. Use this same button to resume it later.
2. Once you spawn, press **Escape → Copy invitation** or press **Escape**, **C**. If you have more than one network, choose **Next network address** until you see the one your friends use. Share the invitation privately.
3. On each guest Mac, choose **Escape → Play with friends → Paste invitation → Join camp**. The keyboard sequence is **Escape**, **F**, **V**, **Return**. To type the invitation, use **J** instead of **V**. Allow local network access if macOS asks. Use **M** to see green crew markers. Small green diamonds on the compass show friends ahead.
4. Build with **F**. Invitees can build, repair, dismantle, empty crates and remove locks. Locks deter patrols. Only invite people you trust. Deposit materials at a storage crate with **B**, withdraw with **V**, or use the arrow keys to move one item. Everyone shares the camp, credits and trade cargo. Each player has their own pack, gear, research, crafting queue, health and locker return point. In co-op, collect charcoal at the fire or furnace and pick up supply deliveries at the radio with **E**.
5. Guests can leave from **Escape** with **Return to solo** or **L**. The host can save with **F5** and choose **Save and close camp for everyone** to go back to solo. Time keeps passing while the co-op menu is open. Keep the host online while you play. Reopening a camp generates a new invitation.

This is direct IPv4 co-op. There is no account service, public server browser or internet relay. Game traffic is unencrypted. Use a trusted LAN or encrypted private VPN and leave public router ports closed. The [co-op notes](Docs/Proof/Coop.md) cover saves, reconnection and testing.

## First day

[Follow a first day in 13 captured frames](Docs/Proof/README.md#first-day-checkpoints) or open [Replay.html](Docs/Proof/Replay.html) from a checkout to inspect the pack at each stop.

1. Walk under the intake gantry and press **E** beside the lit supply case. Gather scrap in the yard. Turn back toward the trees west of the road. Hold the left mouse button on a nearby trunk with the hatchet equipped. Press **M** then **S** to mark stone on the map. Close the map with **M**, take the opening by the West Trail sign and follow the bearing. Use the pick on a boulder.
2. Open the field book with **Tab**. Press **3** for camp equipment. Make the stone hearth. When the order finishes, select it again to place it. A level spot a couple of metres ahead works well. Stand near it, face it and press **E** to feed it timber.
3. Head east to the water. Use **E** on the shore for brine and shellfish. Back at the burning hearth, make drinking water and smoked catch. Keep provisions in your pack for the return journey.
4. Collect scrap and components in the yard. The flat meadow southwest of the intake is good building ground. Open construction with **F** and click to place a foundation, then add walls, a doorway, a door, and an upper floor for cover. Place a locker from the camp page and claim it with **E** to set your return point.
5. Place a workbench, study workshop plans and refine ore at a barrel furnace. Link a generator to the bench. Junction boxes extend power by eight metres. Study the relay schematics, place a transceiver and keep it powered during the supply call.

## Inventory and crafting

Press **Tab** to open the crafting list beside your gear and inventory, or **I** to select a carried stack. Drag the soldier to inspect the other side of the outfit. The six belt slots use your tool selections and the same consumables as keys 4–6. Green strips show tool condition.

Click a stack or recipe to inspect it. The center panel shows what you own, what you need and the available action. **Enter** confirms. Right-clicking an item or recipe is a shortcut. Select a category or press **/** and type part of a recipe name. Finish the search with **Enter**. The queue holds five orders. **Cancel last** returns the last order’s materials.

![Equipment and crafting with supplies in a test world](Docs/Proof/inventory.png)

## Construction and destruction

| Timber shelter at the forest edge | Breaching the pump hall |
| --- | --- |
| ![A raised timber shelter with exterior stairs](Docs/Proof/shelter.png) | ![A pulse breaker tears through the lower steel wall of Pump Hall 02](Docs/Proof/Server/pump-hall.png) |

Open **F** to see all eight parts. The preview shows the strength available from the best connection to the ground. Use the wheel or **1–8** to select a piece, **R** to turn it and left-click or **Enter** to place it. Set stairs with the high end against the outside wall below a landing.

A wall has five independent sections. A hatchet can make a firing gap. Two adjacent gaps are wide enough to walk through. Aim at the remaining piece with **F** active, then use **X** with timber to repair it, or **T** with two refined stock to reinforce it. The workbench unlocks the single-use pulse breaker after workshop research. Place the breaker through the camp page. **E** starts its five-second timer, and a second press disarms it. A red light marks an armed breaker.

A deck with two supports can lose one and stay up. Destroy the last support and attached pieces fall. Storage drops its contents in a salvage box, and trade goods that will not fit stay in that box. A damaged locker can lose its return point. Manual dismantling checks for attached pieces, locks and stored items.

Shoot or strike the yard's cover. Drum ruptures can trigger other drums, break windows, fell nearby trees and expose a route. The blast checks line of sight before removing cover. Use tools to collect resources. Shooting them consumes the deposit without adding the yield to your pack.

## Controls

| Input | Action |
| --- | --- |
| WASD, mouse, Shift, Space | Move, look, sprint and jump or vault |
| P | Switch between the shoulder camera and first person |
| 1–3, wheel | Select the hatchet, pick or field rifle |
| Left mouse, right mouse, R | Swing or fire, aim the rifle, reload |
| 4, 5, 6 | Eat, drink or apply a dressing |
| E | Gather, open, trade or operate the nearest site |
| T at a station | Pack portable equipment, supply a locker or switch a generator |
| I, Tab, M | Inventory, crafting or map |
| Q / E or 1–4 in the inventory | Switch between inventory, crafting, camp and map |
| / | Filter recipes by name |
| Wheel or Space on the chart | Switch between the local chart and full region |
| Click on the chart, right click to clear | Mark one point on the compass for the current session |
| T, S, X, C on the chart | Pin the nearest available timber, stone, scrap or parts |
| W / S or wheel, Enter, Backspace | Select, confirm or refund the last order |
| R, left click or Enter, right click | Rotate, place or cancel camp equipment |
| F, then 1–8, wheel or G | Toggle construction, select a piece |
| R, left click or Enter, Backspace in construction | Rotate, place or dismantle a piece |
| X / T in construction | Repair or reinforce the targeted piece |
| B / V at a crate | Deposit or withdraw all materials and cargo |
| Up / down, left / right | Select a stack and transfer one item between pack and crate |
| L near a door or crate | Fit or retrieve a crafted padlock |
| 1–3, Q, B / V at a trader | Select cargo, change amount, buy or sell |
| H | Controls |
| Escape | Dismiss a panel or preview, then open the menu. Only solo play pauses. |
| F5 / F9 | Save or restore solo play. In co-op only the host can save, and live reload is disabled. |

A day takes 24 minutes. Supplies restock in the morning. The pack light tracks your health. Freezing, dehydration, hunger, falls, bleeding, dust near the transformer yard and deep water threaten health. On death your pack stays at the fall site. A red ring on the chart marks your lost kit. Intact storage and construction remain at camp.

Press **M**, then **Space** to see the nine field depots on the regional chart. Click a diamond to pin the depot on the compass. A lit case holds supplies. The case lights turn off after you empty it and come back on when it restocks. Use **E** to search and the trader at the intake to sell cargo.

In construction mode, **Support** shows the strength of the proposed joint. A foundation on level ground starts at 9. Each connection costs 2, and each piece has its own limit. An unsupported piece cannot be placed. The condition readout tracks damage separately.

## Development

This private repository includes source, configuration, tools, tests and gameplay screenshots. To build the game, restore the licensed content at the paths in [UnrealAssets.sha256](UnrealAssets.sha256) and run `python3 Tools/Rylra/verify_assets.py`. The engine, packaged apps, player data and full recordings stay local.

Run `python3 -B Tools/Rylra/test_docs.py` to check the documentation and replay images in a source-only checkout. It checks paths against Git, so an untracked screenshot on the development Mac cannot hide a broken link.

### Saved worlds

The standalone app keeps its own world under `~/Library/Containers/local.rylra.saltreach/Data/Library/Application Support/Epic/Rylra/Saved/SaveGames`. The editor and source game share `Saved/SaveGames` in this project. Close one before opening the other to avoid concurrent saves. Meadow Reach uses `Rylra_L_MeadowReach_v01`. The original map and its slot `Rylra_L_CoastalSurvival_v01` remain separate. The game saves periodically and on normal exit. Broken panels, structural breaches and uncollected salvage persist. Temporary smoke and loose debris clear on reload. The pause menu also has **Save world** and **Save and quit**.

The host alternates two co-op saves, `Rylra_L_MeadowReach_Friends.sav` and `Rylra_L_MeadowReach_Friends_B.sav`. The newest compatible generation wins. Back up both files with the game closed. Each guest must also keep their own `Rylra_Visitor_<world>.sav` to recover the same kit on another visit. This file holds the return key. A player who loses it starts with a fresh pack.

### Project layout

See [build and packaging instructions](Docs/Production.md), [asset provenance](Docs/ArtSources.md), [optional Fab candidates](Docs/FabShortlist.md) and [project setup](Docs/ProjectSetup.md). Rylra’s simulation, camp actors, camera and field book are in the [runtime module](Source/SaltGame/Rylra). The adapted Outlands code supplies construction, the experience, trade, world persistence, gathering, audio and NPCs.

Run these commands in the project directory with the editor closed.

```sh
engine="/Users/Shared/Epic Games/UE_5.9/Engine"
"$engine/Build/BatchFiles/Mac/Build.sh" RylraEditor Mac Development -Project="$PWD/Rylra.uproject" -WaitMutex
"$engine/Build/BatchFiles/Mac/GenerateProjectFiles.sh" -project="$PWD/Rylra.uproject" -game -XcodeProjectFiles
Tools/Rylra/verify.sh test
Tools/Rylra/verify.sh destruction
Tools/Rylra/verify.sh route
Tools/Rylra/verify.sh review
python3 Tools/Rylra/test_coop.py
python3 Tools/Rylra/test_coop.py --app "$PWD/Rylra.app" --render
python3 Tools/Rylra/test_coop.py --app "$PWD/Rylra.app" --crew
```

The solo test and capture commands run rendered editor sessions with unique temporary save slots. The co-op tests use independent processes bound to loopback. The packaged variants require a Development build. Their JSON reports and PNG captures are under `Saved`. These commands leave the default world alone.
