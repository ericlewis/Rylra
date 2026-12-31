# Meadow Reach · Mac playtest

For the current local build, see the [0.2.1 hosted camp, migration and gameplay checks](Server/README.md). The recordings and earlier playtest results below are retained for comparison.

[Play on Mac](../../README.md#play-on-this-mac) · [Shared camps](Coop.md) · [First-day checkpoints](#first-day-checkpoints) · [Destruction](#what-can-break) · [Controls](../../README.md#controls)

The game starts on the intake road in MAWI’s Meadow Forest. Press **Tab** to craft, **F** to build, **P** to switch cameras and **F5** to save. The current local Development build runs on Apple silicon. Press **Escape → Play with friends** to host or join a separate shared camp. The recordings and measurements below document the earlier solo build. Current network and regression results are in the [co-op report](Coop.md).

![The intake road from the initial player camera](arrival.png)

## First-day checkpoints

Open [Replay.html](Replay.html) from a checkout to step through the run. Each stop shows a frame from the recording, the distance walked and the contents of the pack. The gallery works offline with the files in Git.

| Salvage scrap | Gather stone | Light the hearth |
| --- | --- | --- |
| ![Searching a red drum in the yard](Frames/00276.jpg) | ![Mining a boulder beside the meadow](Frames/01299.jpg) | ![The first fire burning near the river](Frames/01835.jpg) |

[All 13 frames](Frames) · [Recorded pack counts](checkpoints.js) · [Route and reload results](walk.json)

## Local recordings

**First day** (`First-Day.mp4`) is one continuous 78.1-second take. A scripted player walked 171.57 m using movement keys and camera turns. The pack started with water, a ration and a dressing. The player searched a cache, gathered scrap, timber and stone, made a hearth, fueled it, claimed a locker and placed a foundation. The first foundation preview was blocked, so the player tried another angle. The recording ends with the camp saved. A second play session restored the pack, foundation, burning hearth and locker. See the [13 checkpoints](walk.json) and the local `walk-reload.log`.

To play the full take in the [viewer](Replay.html), choose **Open local MP4** and select `First-Day.mp4`. The chapter list jumps to the same points in either mode. Pack totals can trail the in-game display until the action finishes. Compare the [stone waypoint](stone-pin.png) and [locker order](locker-order.png), then scroll down in the viewer to compare the mill before and after a breach.

**Highlights** (`Salt-Reach.mp4`) uses scripted shot changes, repositioning and time-of-day changes. The player gathers real resources and makes a fire. The shelter uses test materials to place 16 pieces through the construction rules. The breaker is also supplied for the test. The player arms it and retreats using the movement controls. Actual tool contacts, rifle shots, Chaos and Niagara drive the damage. See the [shot timings](reel-chapters.json).

Both recordings use the full 1600 × 920 Metal viewport in Play in Editor at 30 simulation frames per second. The full take keeps the original timeline and Unreal stereo mix. The 56-second highlights cut out setup intervals from picture and sound, with short fades at the cuts and a 3 dB reduction for peak headroom. [Media checks](media.json) cover decoding, audio length, peaks, chapter alignment and frame counts. The standalone performance samples below use the real clock.

The replay was exercised in a browser at 1440 × 960, 390 × 844 and 320 × 690. Each of the 13 chapter buttons selected the expected frame and resource counts. Muted playback advanced the current step. The mill comparison responded to dragging, arrow keys and all three buttons.

The two MP4 files live under `Docs/Proof` on the development Mac. Open the highlights directly in a video player. The lossless sources live under `Saved/Reels` in `Rylra_Automation_Arc_walkUI/source.mkv` and `Rylra_Automation_Arc_cutsUI/source.mkv`. Every decoded frame matched the original RGBA pixels. The source mixes are in `Saved/BouncedWavFiles`.

## Gameplay checks

The original logs, checksums and reports named below are in `Saved/PlaytestHistory/Pre-0.2.1/Docs/Proof` on the development Mac. The [current field checks](Server/field.json) and [destruction results](Server/destruction.json) are available in this repository.

| Evidence | What passed |
| --- | --- |
| 49 gameplay checks (`gameplay.json`) | Both cameras, soldier pose, tool lighting, rifle, harvest contact, inventory, recipe search, crafting, chart, all eight construction pieces, storage, death and recovery, weather, power, farming, research, the supply relay, patrols and remote depots. The test stages positions and materials and advances time for longer systems. |
| 16 destruction checks (`destruction.json`) | Partial damage, repair, walkable openings, alternate supports, collapse, locked cargo overflow, a timed breaker, forest depletion, reload and restoration in a new world. |
| [3 compatibility checks](legacy.json) | A disposable copy of an earlier version 2 meadow save retained all nine structure IDs, its inventory, equipment, research, camp, death count and an empty depot. The source slot was hash-checked before and after. |
| [First launch](fresh.json) and [reload](reload.json) | Two packaged game processes used a single new slot. Both loaded the sky, soldier, M4A1, 33 forest mesh groups and three traders. The second restored the first save. |
| Menu and exit log (`exit-session.log`) | In the packaged game the camera toggle, inventory, keyboard search, save, Settings, return to pause and Save and quit worked. The process exited normally. |

The editor mouse test sends pointer events through Slate hit testing in the play window. It verifies selection, item use, crafting and chart clicks. The Mac desktop control tool could move its cursor and trigger a save but could not reliably click the requested coordinates. I did not verify a physical mouse in the standalone game.

## What can break

The [station inventory](meadow.json) has 491 independently damageable parts. Of these, 215 have support links and 87 have pre-fractured Geometry Collections. The remaining parts can break with less expensive debris. Most of the forest stays instanced until a nearby action or impact requires an individual resource. A rifle can fell a tree without awarding timber. Only harvesting pays the player.

- Compare [before the breaker](mac-armed.jpg), [the blast](mac-blast.jpg) and [the opening](mac-aftermath.jpg) in the packaged game. Two bays lost steel siding, frames and glass. A third panel and the central support took partial damage. [Drag to compare](Replay.html#damage) or see [the same test after rain](mill-impact.png) from the highlights reel.
- The [gate drums](drums.png) triggered a [chain reaction](aftermath.png) that destroyed 17 tagged parts and [cleared the barrier](cleared.png). A collision trace stayed clear after reload.
- Separate checks measured changes in spacing between moving shards of [concrete](fracture.png), [window glass](glass.png) and [corrugated metal](metal.png). The tests also checked the opening left by each surface.
- A built [wall](wall.png) can lose [one section](firing-gap.png) or open into a [walkable breach](breach.png). Loss of the last support can [bring down the roof](collapse.png) and spill storage into a recoverable bundle.

Terrain, roads, core services and some scenery remain fixed. Intact pieces and saved openings control collision. Smoke and loose debris expire. The game does not simulate structural stress continuously or replicate destruction between players.

## Measured on this Mac

Apple M5 Max, macOS 27.3, Metal SM6, 1920 × 1080 output. Unreal reported Epic quality groups, Lumen global illumination and reflections, hardware ray tracing, Nanite, virtual shadow maps, temporal super resolution and a 12,288 MB texture pool. These are renderer settings. Individual assets and passes can use different paths. The output size does not establish the internal shading resolution.

| Packaged run | Average fps | Median frame | 95th percentile | Longest frame |
| --- | ---: | ---: | ---: | ---: |
| [Stationary intake](intake.json) | 32.75 | 30.09 ms | 39.46 ms | 199.48 ms |
| [Unarmed mill](control.json) | 35.26 | 27.97 ms | 33.83 ms | 41.98 ms |
| [Armed mill](armed.json) | 35.85 | 27.14 ms | 33.82 ms | 71.95 ms |
| [Armed mill repeat](armed-repeat.json) | 35.01 | 28.08 ms | 35.21 ms | 105.63 ms |

Each run used Unreal's native 20-second timer. The three mill runs used the same camera. The armed samples include a live detonation, fracture, fire and settling. The test read back the steel panel's zero-health save entry and checked that the control had no such entry. Similar averages can hide individual hitches. These measurements do not establish a sustained rate while traversing the entire map.

[Unreal Insights comparison](graphics.json) shows 60 precache worker scopes in the impact window before the change and zero afterward. Effect and fracture pipelines now start during loading. The trace still records other misses. The [initial armed run](before-armed1.json) had a 321.8 ms frame. Its [repeat before the change](before-armed2.json) peaked at 87.0 ms. The [initial control](before-control1.json) peaked at 47.4 ms. Cache state and background activity can influence timings, so the data cannot attribute the entire difference to the change.

### Sleep and wake limitation

The table contains the earlier awake tests, before the portrait-only lighting change. A later test of the final app crossed a Mac sleep cycle (see the local `Docs/Proof/sleep.log`). Unreal reported audio device timeouts and an audio command queue error. The process terminated with signal 31. I excluded it from the table. The exact cause of the signal is unconfirmed.

A temporary timing run with `-nosound` completed at 20.34 fps after wake. Additional [comparison runs](power-state-samples.json) produced 36.08 fps on the earlier executable and 21.78 fps on the final one while the Mac cycled between sleep and dark wake. Their longest frames took 349 and 539 ms. Those intervals are unsuitable for inferring a regression or improvement. In-game audio settings are unchanged. Recovery across system sleep remains unverified. Save with **F5** before closing the lid.

## Build record and other views

Build record (`build.json`) · Original checksums (`SHA256SUMS`) · [Reproduction steps](../Production.md) · [Asset sources](../ArtSources.md) · [Fab comparison and V6 tests](../FabShortlist.md)

UE 5.9.0 cooked 8,135 packages with zero errors and two gamepad-audio endpoint warnings. Both the game and editor compiled. UnrealBuildTool reported the installed Fab toolset’s undeclared ToolsetRegistry dependency during the editor rebuild. The installed engine plugins were left unchanged. The project’s Mac workspace resolved all 12 project references.

The standalone window captures and pause log come from the standalone candidate before graphics precaching. The recordings and mill performance samples include precaching but precede the final change to the inventory lights. All three builds used 14 byte-identical cooked data files. The final executable passed the standalone launch and restore checks. The PNGs come from the editor's game viewport. The stocked inventory uses a supplied test loadout. A new player starts with three stacks.

[Starter pack](pack.png) · [Stocked inventory](inventory.png) · [Craft queue](crafting.png) · [Map](chart.png) · [Region](region.png) · [Construction](build.png) · [Shelter](shelter.png) · [First person](rifle.png) · [Forest](forest.png) · [Rain](rain.png) · [Night](night.png)

![Equipment and crafting with an illustrated test inventory](inventory.png)

![A sixteen-piece timber shelter beside the forest](shelter.png)
