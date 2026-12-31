# Shared camps in Meadow Reach

Open **Escape → Play with friends**. Choose **Host shared camp** to start or reopen the world on this Mac. After spawning, reopen Escape, choose **Copy invitation**, and send it privately to your friends. They paste it under **Play with friends** and choose **Join camp**.

Use the same build on every Mac. The invitation carries a private IPv4 address, UDP port and a temporary code. Pick the matching network with **Next network address** when you have several. A shared Wi-Fi network must allow traffic between devices. Rylra does not encrypt game packets. Play on a trusted LAN or use an encrypted private VPN that lets members reach one another. Keep your router's public ports closed.

[Two players arriving through normal menu input](Coop/arrival-together.jpeg) · [Guest inventory](Coop/guest-pack.jpeg) · [Crew member on the field map](Coop/crew-map.jpeg)

![The Rylra host and join menu](Coop/friends.png)

The keyboard sequence is **Escape → F → H** to host. In the host menu, **N** cycles available addresses and **C** copies the current invitation. Use **Escape → F → V** to paste a valid invitation, or **Escape → F → J** to type it. **Return** connects to the host. The paste action checks the clipboard only on request and leaves unrelated text out of the field.

The loading screen has different hints for [starting a solo world](Coop/loading.jpeg), [opening a camp](Coop/loading-host.jpeg) and [joining as a guest](Coop/loading-guest.jpeg).

## What carries over

| Shared by the whole crew | Personal to each player |
| --- | --- |
| Foundations, walls, doorways, doors, floors, stairs, storage and workbenches | Inventory, health, suit and tool condition |
| Door positions, missing wall sections, reinforcement, locks, crate contents and cargo | Installed modules and ammunition |
| Hearths, generators, circuits, gardens, radios, fuel and uncollected salvage | Crafting queue, research, position and locker return point |
| Loot caches, depleted resources, regrowth, broken station cover, clock, credits and trade stock | A guest's local return key for this particular world |

The host's game runs the simulation and saves changes. Friends have equal access to build and remove pieces or locks. Use **E** to open a crate and **B** or **V** to transfer everything. The left and right arrow keys transfer one item from the selected stack. A placed locker becomes your return point when you use it. Use **M** to find the rest of the crew.

Use **Save and close camp for everyone** to finish a session. The next host session uses a new invitation. Camp time stops while the host is away. There is no offline server or cloud save.

## Keeping a backup

Close the game first. The Mac app uses the following directory.

```text
~/Library/Containers/local.rylra.saltreach/Data/Library/Application Support/Epic/Rylra/Saved/SaveGames
```

The editor and source game use `Saved/SaveGames` inside this project. Copy both host generations together. Keep visitor passes private.

| File | Purpose |
| --- | --- |
| `Rylra_L_MeadowReach_v01.sav` | Version 2 solo world |
| `Rylra_L_MeadowReach_Friends.sav` | One complete version 3 camp snapshot |
| `Rylra_L_MeadowReach_Friends_B.sav` | Alternating complete snapshot |
| `Rylra_Visitor_<world>.sav` | Guest's key for recovering their own pack on that host |

The host picks the newest compatible generation. If a slot exists but neither generation loads, the host blocks writes. Restore a known-good pair while the app is closed. A lost visitor pass means the game treats the returning guest as a new player.

![A player beside the shared camp after the guest opened the door](Coop/camp.png)

[See the camp after restarting the host](Coop/restored.png) · [See the extracted Shipping game on the intake road](Coop/shipping.jpeg)

## Shipping playtest

The screenshots and linked results below are part of this checkout. The original `shipping.json`, `network.json`, `field.json` and `destruction.json` remain under `Saved/PlaytestHistory/Pre-0.2.1/Docs/Proof/Coop` on the development Mac. See the [current test results](Server/README.md) for the newer preview.

The host ran the extracted [Mac review ZIP](../Release/PublicPlaytest.md#local-review-build). I used keyboard and menu input on three windows on the same Mac. The host started with a disposable copy of the five-piece camp from the Development run. The visitor had a copy of that camp's test return key. No gameplay automation or supplies were added inside the Shipping game.

| Step | Observed result |
| --- | --- |
| Join by pasting the invitation | The visitor appeared next to the [open door](Coop/shipping-arrival.jpeg). |
| Present the same visitor key in another process | The extra process returned to solo with an [already in camp message](Coop/shipping-rejected.jpeg). The original visitor could still [close the door](Coop/shipping-closed.jpeg). |
| Save and close for everyone | The guest [returned to solo](Coop/shipping-left.jpeg). Both game processes exited normally. |
| Restart both apps and type a new invitation | The guest returned to the [closed door](Coop/shipping-return.jpeg) with [eight personal stacks](Coop/shipping-pack.jpeg) and could [open it again](Coop/shipping-reopened.jpeg). |

The [saved generations](Coop/shipping-world.json) show the door closed at shutdown in generation 26, still closed at rejoin in 27 and open in the final two generations, 30 and 31. Both players' inventory maps and the crate contents match the original. The solo launch and reload recorded in `shipping.json` also verified clock and vitals continuity. Socket counts are point-in-time observations only. They cannot rule out brief connections or cover other modes.

## Development evidence

The network runs use separate processes on one Apple M5 Max, bound to `127.0.0.1` with fresh automation slots. They exercise the normal game protocol and use test-controlled positions and additional materials. The rendered route uses the viewport Escape action, the actual menu and its button callbacks. The harness fills the invitation field directly. The editor suite also clicks Play with friends through Slate hit testing and steps back with Escape. I separately used keyboard input on two packaged Development windows to host, join, view the map and inventory, then return to solo. That check used fresh packs and normal spawn locations. A second physical Mac and the route between different networks still need a hands-on check.

- The [packaged Development check](Coop/development.json) starts a fresh world and reloads it. Both launches found the forest, station, sky, soldier, M4A1 and all three traders.
- During an earlier Shipping test, the host character died in a storm. The [save inspection](Coop/recovery.json) compared the pack before death with the dropped items after death and after restarting both apps. All seven stacks transferred, and the other visitor's supplies and crate were unchanged. The [host's map](Coop/recovery-map.jpeg) marked the lost kit 32 metres west. The visitor saw it beside the [closed door](Coop/recovery-door.jpeg) and [opened the door again](Coop/recovery-door-open.jpeg).
- That same camp exposed a blocked player start on rejoin. A [repeat with an identical saved world](Coop/spawn.json) compared the old behavior with the server's nearby ground check. The original host logged 184 spawn collisions before moving. With the fix, the visitor arrived 1.5 metres away with the host stationary and zero collisions.
- The two-player Development run in `network.json` covers a host building a foundation and stocking a crate, a guest harvesting an actual MAWI tree, building a wall, exchanging supplies, securing and reinforcing storage, crafting and lighting a hearth and adding a working door. A collision trace checks the opened doorway. The guest leaves, rejoins and recovers the same kit. Both players return to separate solo worlds. Before a full host restart, the harness substitutes an incompatible solo save for the newest disposable camp generation.
- The [four-player Development run](Coop/crew.json) starts with an invalid invitation. The first valid visitor arrives beside the stationary host. Another process tries to use that same return key and must see a specific refusal in solo play. Three admitted guests then request the last piece of timber. Exactly one player gets it and three individual dressing deposits reach the crate. The host closes camp with all guests connected. Each process must return to its own solo save and exit normally.
- A [diagnostic comparison](Coop/admission.json) checked that the first visitor receives no extra player state during a duplicate attempt. In a separate test, rapid shutdown sometimes produced a player-controller remapping warning. The host now flushes the reliable return message before the next replication pass. [Three consecutive stress runs](Coop/multi-exit.json) covered 15 processes including the intentional refusals, followed by comparison of the saved stacks in each pair of generations.
- After the four-player run, the test [checks both saved generations](Coop/pack-conservation.json) for four personal packs, one shared crate and conserved supplies. The [incompatible-saves test](Coop/preservation.json) puts valid solo files in both disposable camp slots and compares both files' SHA-256 digests before and after attempting to load.
- The rendered solo suites cover 50 gameplay checks (`field.json`), 16 destruction checks (`destruction.json`) and a [13-stop first day](Coop/route.json). The first day uses normal input and camera turns from a fresh starter kit.
- [Public release preparation](../Release/PublicPlaytest.md) covers the local Shipping candidate, permissions and checks outside this machine.

## Performance on the test Mac

I ran [two stationary samples](Coop/performance.json) at Intake 03 in the packaged Development game on one Apple M5 Max with Metal SM6. Each used a fresh solo save and lasted 20.02 seconds. The settings reported Epic quality groups. The dimensions are the output back buffer. They do not establish the internal rendering resolution.

| Output | Frames | Average FPS | Median frame | 95th percentile |
| --- | ---: | ---: | ---: | ---: |
| 1280 × 800 | 777 | 38.81 | 25.10 ms | 32.12 ms |
| 1920 × 1080 | 656 | 32.77 | 29.15 ms | 41.81 ms |

The 1080p sample shows frames exceeding the 33.3 ms budget for 30 FPS. These runs do not measure a busy camp, a firefight, Shipping performance or another Mac.

## Remaining checks

Test between physical Macs before making a compatibility claim. Run the [playtest route](../Release/PublicPlaytest.md#physical-playtest-acceptance-route) once on a LAN and once over a private VPN. Check audio with output enabled. The automation muted audio and the Mac cook selected default endpoints for the controller speaker and vibration.

The rendered guest log recorded a failed pistol spawn animation. An earlier build also logged a recycled spawn effect with an active timeline. Inspect the first few seconds of a guest joining on a second machine. Guests successfully gathered, built and reconnected in spite of the animation warning.

## Reproduce

Run from the project root, with the app and editor closed. Each invocation uses new save slots. The network tests require a Development target with Gauntlet.

```sh
Tools/Rylra/smoke_app.sh "$PWD/Rylra.app"
python3 Tools/Rylra/test_coop.py --app "$PWD/Rylra.app" --render --recovery
python3 Tools/Rylra/test_coop.py --app "$PWD/Rylra.app" --crew
Tools/Rylra/verify.sh test
Tools/Rylra/verify.sh destruction
Tools/Rylra/verify.sh route
Tools/Rylra/measure_app.sh "$PWD/Rylra.app"
```

The Development tests use the same executable as the project app. Its arm64 UUID is `21CC16AA-95B9-39A5-B41A-56F965318984`. The network script reports a directory under `Saved/Checks` containing the per-process logs, summary and optional frames. Keep unedited development logs local. The test runner treats a specifically requested invalid invitation as successful only when it sees the server refusal and the guest returns to solo with a visible explanation.
