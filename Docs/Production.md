# Working on Salt Reach

## Build

The project is pinned to Unreal Engine 5.9. The Mac development target uses arm64 and Metal SM6. Keep the engine source, MetaHuman Creator core data and the Xcode Metal toolchain installed. The project-local MetaHuman Crowd Content plugin carries the character samples. No extra service or account is required to run the local game.

The [Android File Server](https://dev.epicgames.com/documentation/en-us/unreal-engine/android-file-server-for-unreal-engine) plugin and its network transfer setting are disabled. The Mac and Linux targets do not use it. If Android development resumes, use ADB or configure a new private token outside version control. Treat the former development token as exposed.

The 5.9 descriptor refresh was limited to the cached `SupportedTargetPlatforms` metadata for `PlayFabParty`, `XInputDevice` and `GameInputWindows`. Their enabled states and platform allowlists are unchanged. UnrealBuildTool still reports that the engine's Fab plugin uses `ToolsetRegistry` without declaring the dependency in its plugin descriptor. The editor and game build with the installed descriptors. Recheck this warning when upgrading the engine.

| Command | Result |
| --- | --- |
| `Tools/Rylra/verify.sh test` | Editor build followed by an isolated, rendered Play in Editor session and a second world for save verification |
| `Tools/Rylra/verify.sh destruction` | Check real shot impacts, Chaos shards, blocking traces, structural support, salvage recovery and world reload at 30 simulation ticks per second |
| `Tools/Rylra/verify.sh route` | Walk a fresh player from the intake to a working camp through normal inputs and camera turns |
| `Tools/Rylra/verify.sh film` | Record the full route to PNG files and encode a chaptered movie into `Saved/Checks`. Allow several GB for the frames. |
| `Tools/Rylra/verify.sh highlights` | Capture staged gameplay views, omit setup between shots and cut the in-game audio at the same boundaries |
| `Tools/Rylra/verify.sh review` | Game viewport captures in `Saved/Review` |
| `Tools/Rylra/package.sh` | Development app in `Saved/MacPreview/Rylra.app` |
| `Tools/Rylra/test_coop.py --app "$PWD/Rylra.app" --render` | Exercise the menu, both players and a host restart with Metal |
| `Tools/Rylra/test_coop.py --app "$PWD/Rylra.app" --recovery` | Load a backup after substituting a solo file for the newest disposable camp generation |
| `Tools/Rylra/test_coop.py --app "$PWD/Rylra.app" --crew` | Test invitation refusal, competing withdrawals, three personal deposits and host shutdown |
| `python3 -B Tools/Rylra/test_coop.py --app "$PWD/Rylra.app" --migrate-from "$previous_host_snapshot"` | Reopen an earlier two-player LAN test using copies of its host, visitor and solo files |
| `python3 -B Tools/Rylra/test_coastal_migration.py "$previous_coastal_save"` | Load a private copy of an early solo save twice and compare both clocks |
| `python3 -B Tools/Rylra/test_camp_migration.py "$previous_report" --app "$PWD/Rylra.app" --crew` | Import an earlier four-player test, build on the original foundation and reopen it |
| `Tools/Rylra/review_notices.py` | Regenerate the internal third-party review inventory from Unreal Automation Tool |
| `Tools/Rylra/package_shipping.sh` | Build, cook, stage, sign locally and verify a Shipping review archive under `Saved/Playtest` |
| `Tools/Rylra/smoke_shipping.py /path/to/Rylra.app` | Verify two normal Shipping launches, shutdown and progress in a disposable save |
| `Tools/Rylra/smoke_app.sh` | Verify the code signature, start the packaged game twice with one new disposable slot and check the runtime logs |
| `Tools/Rylra/smoke_app.sh "$PWD/Rylra.app"` | Apply the same checks to the named local app |
| `Tools/Rylra/measure_app.sh` | Record a 20-second stationary sample with Unreal's native frame timer and the effective back buffer. Run without other builds or GPU work. |

Run the scripts serially from the project root. Their build steps use UnrealBuildTool. Preparing the game package requires some additional free space in `Saved` and the system-wide Zen cache. The Mac app uses local signing. The archive is for local testing, with no distribution signing or notarization.

### Measure a live break

The destruction check writes `control.sav` and `armed.sav` next to its JSON report. Both start at the same viewing position in front of the pump house. The control has an inactive breaker. The other has just under four seconds left on its timer. Use the report directory for the two samples below.

```sh
Tools/Rylra/measure_app.sh "$PWD/Rylra.app" "$report_dir/control.sav"
Tools/Rylra/measure_app.sh "$PWD/Rylra.app" "$report_dir/armed.sav"
```

The profiler copies each scene to a new automation slot. It checks the restore and exit save, then checks whether the version 2 save contains a zero-health entry for the targeted steel panel. The 20 seconds include the approach to detonation, fracture and settling. Treat this as a comparison of two complete runs. A single pair cannot identify the cost of an individual particle system. Compare only samples with the same back buffer, renderer and quality settings.

The two packaged launch checks and the frame timing tool pass `-NoWrite` to prevent changes to the player's Unreal configuration. They still exercise normal SaveGame operations in disposable slots. The Development network checks use Unreal's `-Multiprocess` mode, which also disables configuration writes.

## Hosted camps in 0.2.1

The [Linux build guide](LinuxServer.md) covers the x86-64 dedicated server. The [hosted camp guide](HostedCamps.md) covers the Mac host, DTLS access and tests. The [0.2.1 test results](Proof/Server/README.md) include save migration and restart checks. The game mode owns the shared save and field components. A human player never needs to stay connected. Online camp slots are separate from solo and LAN saves.

### Project identifiers and save compatibility

The build targets are `Rylra`, `RylraClient`, `RylraServer` and `RylraEditor`. The gameplay framework uses the `SaltGame` and `SaltEditor` modules. The separate Rylra survival classes keep their existing names. Use matching 0.2.1 clients and servers.

[RylraSaveReader](../Source/SaltGame/Rylra/RylraSaveReader.cpp) imports the earlier script package only for recognized save classes. It handles nested property types, player preferences and enum values during deserialization. Normal saves use the current package. An unreadable solo world or pair of camp snapshots blocks writes. Existing visitor passes remain byte-identical. New settings take precedence over older preferences.

Before opening an older world, back up the world, both camp generations and each visitor's key. Keep the map and slot name unchanged. A 15-minute coastal day finishes on its original schedule before the current day length takes effect. Keep older builds away from newly saved files.

## Player-hosted cooperative play

The host opens Meadow Reach as a listen server. The game instance keeps connection feedback across travel. A session invitation includes a private IPv4 address, port and fresh code. Rylra checks the code during admission, limits the crew to four and puts human players on the host's team. Escape opens Rylra's Common UI menu. The widget pool can outlive a level, so the menu chooses controls for the current player each time it opens.

The V6 sample separates saved structures and players. Rylra follows that arrangement using native controllers and a replicated game state. No V6 player class, save file, asset dependency or collision setting is required. See the [V6 dependency audit](FabShortlist.md#what-the-owned-v6-project-showed).

The visitor's controller exchanges its return key before the server spawns the pawn. Until that check passes, `ARylraPlayerState` limits visibility to its owner. Salt Reach handles join and leave notices. Unreal's default welcome broadcasts can otherwise refer to a player state that has already been removed. A duplicate visitor receives a join failure and keeps their separate solo save.

The intake has one authored start. For shared games, a capsule test checks whether the arrival point is occupied. The game tries level ground at 1.5 and 3 metres from that point, keeping the original orientation. The same rule applies after death if the player has no usable locker. A joining client holds the loading screen until its first pawn and saved kit are ready.

- **Shared state** lives with the listen host. Its field component advances fuel, power, wear, crops and regrowth once. Server-side guest components reference the same settlement, devices and crate records. The game state publishes the clock, markets, crew positions, visible sites and changed deposits. Building actors replicate their ID, pose, door state, condition, protection and missing wall sections. Local preview actors never receive an ID.
- **Player state** stays with each controller. Each visitor exchanges a per-world key over their own connection. It is independent of the temporary invitation and the display name. The server stores personal packs, vitals, research, orders, equipped modules, ammo, return points and transforms. A guest receives a view of their inventory and the unsecured crate in reach.
- **Actions** run on the server. Each guest submits a request through their own controller or component. The host validates the caller, available items, reach, placement, current locks and support before committing. The server traces tool hits from the player. Transient audiovisual effects are separate from persistent gameplay.
- **Saves** use independent version 3 slots for co-op, retaining the existing version 2 solo slots. The host snapshots connected and disconnected guests in the same generation as structures, storage and the economy. The active generation advances after a successful save. The host ignores incompatible copies on startup. If neither copy is readable, the game blocks writes. The guest stores a return key locally. Anyone given that key and access to the camp can resume that character.

For commands and acceptance evidence see the [network tests](Proof/Coop.md). For an Apple silicon release see the [distribution checklist](Release/PublicPlaytest.md). macOS Shipping uses the same network-enabled sandbox profile as Development. The app template explains local network usage. Keep the Mac marketing version in `Config/Mac/MacEngine.ini` in sync with the project version.

The project selects `URylraLoadingScreen` through CommonLoadingScreen in `DefaultGame.ini`. The widget reads a short solo, host or guest hint from the game instance. It works before the player pawn exists and keeps connection details out of the loading screen. Rebuild the cook after editing the widget setting or the [background texture](ArtSources.md).

## Code and content ownership

| Area | Source of truth |
| --- | --- |
| Player physiology, time-based effects, dropped inventory and return location | `RylraFieldComponent.cpp` |
| Costs, production requirements and work queues | `RylraCrafting.cpp` in the same directory |
| Camp equipment, power, crop growth, shelter upkeep and locks | `RylraSettlement.cpp`, `RylraCampActor.cpp` |
| Field book, chart, pause and camera modes | `RylraFieldInput.cpp`, `RylraFieldHUD.cpp`, `RylraSurvey.cpp`, `RylraPauseMenu.cpp`, `RylraCamera.cpp` |
| Soldier, first-person arms and patrol equipment | `RylraOperator.cpp`, `RylraCamera.cpp`, character parts, `OutlandsRifleInstance.cpp` and the editor-only `RylraSleeveBuilder.cpp` |
| Material resistance, shockwaves, device destruction and loot | `RylraDestruction.cpp`, `RylraBreakable.cpp`, `RylraBlast.cpp`, `RylraFieldState.h` |
| Preview, snapped components, hinges and wall openings | `OutlandsBuilding.cpp` and `OutlandsConstructionComponent.cpp` |
| Height survey, shoreline and instanced resource sites | `RylraMeadow.cpp` and the editor utility `RylraMeadowBuilder.cpp` |
| Building strength and preview | `OutlandsConstructionComponent.cpp`, `RylraSupportProfile.h` and `Content/Rylra/Horizon/Systems/DA_StationSupport.uasset` |
| World clock, markets, traversal, encounter director, structure placement and saving | the runtime module’s `Outlands` directory |
| Base movement, input bindings, ability system and equipment | [Runtime code](../Source) and [game features](../Plugins/GameFeatures) |
| Engine test helpers and the landscape generator | the editor module’s `Utilities` directory |
| Playable station and forest sublevel | `Content/Rylra/Maps/L_MeadowReach.umap` and `L_MeadowTerrain.umap` |
| New kit, scanned models, surface and weather shaders | `Content/Rylra` |

The cooker requires explicit references for the three MetaHuman instances, their actor and two gestures. The editor module omits the sample collection's editor-only default instance during cooking. This leaves the assembled characters available to the runtime. Material usage flags for instancing, skeletal rendering and Nanite must be present in the saved assets.

## Meadow Reach

The station is the persistent level. Its terrain is a copy of MAWI's procedural map translated by `(800, -23600, -270)` cm. This keeps the station's local coordinates while aligning it with a natural inlet. The new chart uses 2,017 × 2,017 native terrain samples, a 2,016 m region and a 290 m local view. Water is at −190 cm. The editor and game resolve the two older mountain texture package names through project redirects.

Most of the forest stays instanced. The game promotes nearby trees and boulders to finite deposits and can also promote individual impacted instances or stands within a shockwave. Save keys use world positions because removing an instance can change other indices. The save includes only modified forest deposits and the usual station actors. Each level gets a separate slot.

The source art lives in the licensed packs listed in [ArtSources.md](ArtSources.md). The shipped Unreal assets are ready for normal use. For a new authoring copy, the Horizon recipes under `Tools/Rylra/Horizon` run in this order.

1. Run `lettering.py`, `station.py`, `skyline.py`, `transit.py`, `beacons.py`, `orbit.py`, `gear.py` and `suit.py` in Python. They emit the atlas and geometry under `Saved/Horizon`.
2. Run `assemble.py` in a rendering Unreal Editor. It imports missing meshes and builds the materials. Run `support.py` to extract the STABUILD settings and link the curve. This keeps STABUILD's example controller, world and save manager outside the playable experience.
3. Only when constructing new levels, run `meadow.py` to duplicate and grade the forest and produce the height survey. Run `world.py` to copy the station gameplay and link the terrain. These two scripts guard against replacing existing maps.
4. Run `dress.py` to fit the trail opening, refresh the field depots and replace the Horizon-tagged station kit. Keep hand-authored assets outside that tag. On a new terrain copy, follow with `aprons.py` to mask grass under the platforms. This step checks every elevation against its input before saving.
5. Run `yard_kit.py` under regular Python with librsvg, then `import_yard.py`, `joinery.py`, `sleeves.py` and `flash_textures.py` in a rendering editor. The latter scripts bake the two Chaos sets, enable instancing on the wood materials, trim a copy of the shirt, and pin the short-lived Niagara texture sheets. The earlier source files in the Fab library remain unchanged.
6. Run `fieldworks.py` in the editor to convert the station to the current art direction. This preserves the supplied forest maps and the 16 gameplay cache actors. It replaces the earlier science-fiction dressing with the industrial kit, an inspection drone and timber field sheds. The script keeps each converted prop's stable damage key. The editor utility writes a separate mesh for the concave fire escape.
7. Run `metal_sections.py` once with regular Python to write the corrugated profiles and again in the editor to build six more Chaos Geometry Collections. Run this step after any replacement of the mill actors. Check `Saved/Fieldworks/scene.json` and the fresh-world tests. The current station has 491 authored damage targets, including 215 with support links and 87 with pre-fractured shapes.
8. Recheck the rendered tests and complete walking route. The Mac Epic and Cinematic texture budgets are 12,288 and 16,384 MB, limited by available graphics memory. Lower quality settings retain their engine defaults. These values were selected for a high-memory Apple silicon development machine. The full-resolution pool, Lumen and the forest should be profiled again for other target machines.

## Destruction and persistence

The local controller requests graphics pipelines for the Niagara blast, ground fire, concrete and glass impacts during startup. Each distinct fracture asset passes through an unregistered Geometry Collection component once. Unreal's `SetRestCollection` requests its rendering pipelines. These temporary components never enter the scene or the physics solver. Inspect the PSO workers around the first fire emitter in Unreal Insights when adding new fracture materials or emitters.

The solo player or listen host processes the confirmed weapon hit and the harvesting montage's contact separately. Harvesting yields items. Destroying a resource with gunfire or a blast reduces its remaining units without yielding items. The hit path ignores placement previews. A blast collects visible targets before changing their collision so a wall still shields objects behind it on that wave. Tank chains resolve in sequence. Nearby groups use Chaos for glass, concrete, steel, flues and pipes. Remaining items use shorter-lived rigid debris. The simultaneous visual budget is eight collections and up to 96 loose fragments on the damage path. Terrain, roads, permanent resupply pads, core trader services and background dressing remain intact.

Five sixty-centimetre sections make up the collision of a built wall. A break removes the targeted section's timber and collision. The builder compares support before and after a proposed loss, retaining sections with another path to ground. Manual dismantling refuses supporting pieces, secured items and nonempty storage. A destructive hit moves a crate's stacks and trade goods into a physical salvage record. A full cargo hold leaves the excess there. Lost-home handling and the power network continue to use the same camp records.

The existing version 2 save has three additive fields. `FRylraFieldState.Environment` maps stable station keys to remaining health. `FOutlandsBuildingRecord.BreachMask` records openings. `FRylraSite.Cargo` records excess trade goods on a salvage drop. Their absent-field defaults are an intact world, a solid wall and no cargo. Integrity is also tracked by device ID. The existing map and slot names stay stable. Restoring a saved game clears transient smoke and fragments. A normal save captures only persistent outcomes. Use an independent automation slot to exercise the pre-change format or to record a destructive scenario.


## Menu and shutdown

The editor module links Unreal Motion Graphics (UMG) for the menu input test. It locates the Friends button by its visible caption, resolves its on-screen position with Slate and sends a pointer event through the game viewport. The test checks that going back from the Friends page keeps the solo world paused.

The menu lettering comes from [Wordmark.svg](../Tools/Rylra/Inventory/Wordmark.svg). Run `bash Tools/Rylra/Inventory/wordmark.sh` with librsvg, then run [import_wordmark.py](../Tools/Rylra/Inventory/import_wordmark.py) in a rendering Unreal editor. The two material masks have different channel layouts. Preserve linear sampling and clamped edges. Rebuild both Mac packages after changing either texture.

`RylraInventoryUI.cpp` draws the equipment, inventory and crafting columns. `RylraFieldInput.cpp` handles the same rectangles and reads the current inventory before committing an action. The compact gameplay belt and status indicators live in `RylraFieldHUD.cpp`. `RylraCamera.cpp` isolates the visible character parts and equipment for the portrait. Body parts, weapons and hand tools keep their world lighting on channel 0 and receive the portrait lights on channel 2. The portrait capture and its lights run only while the equipment view is open.

Run `Tools/Rylra/Inventory/import_field.py` in a rendering Unreal Editor to import the four original sprite sheets and rebuild the UI materials. Preserve the item-to-cell mapping in `DrawItem` when changing a sheet. The packed, filtered and queued views in `review.py` use temporary supplies to exercise the layout. The first-day route starts with the normal ration, water and field dressing.

Common UI processes Escape before player-controller input. The field book and game menu use the same dismissal logic. The shooter layout stays in the UI stack with its visual contents collapsed. Hiding the entire layer leaves a stale draw order and can send Escape back to the HUD while a menu is already open.

The local ShooterCore plugin unregisters its accolade listener through the handle acquired at construction. A pooled widget can outlive the gameplay message service when quitting through Settings. After changing menu code, check the packaged app using a disposable slot. Open the field book, dismiss it, pause, save, open Settings, return and choose **Save and quit**. Check for normal process exit as well as a successful save.

## Art recipes

The authored Unreal assets are included. Normal builds do not run the art generators. The recipes in `Tools/Rylra` are intended for rebuilding art in a separate working copy. The level dressing step replaces its own tagged actors and saves the level. Back up manual edits to those actors before rebuilding.

- `fetch_scans.py` and `fetch_surfaces.py` check the source files against their JSON manifests. `prepare_scans.py` uses gltfpack to assemble and simplify glTF geometry. These commands need Python 3, curl, Node and npx.
- `works.py` generates the industrial structures using the pinned surface maps. `weather_geometry.py` generates the local rain and flame meshes.
- Run `foley.py` through Unreal Python to synthesize the book, latch and fire sounds and import any missing Sound Wave assets. Use `app_icon.py` with rsvg-convert to regenerate the Mac icon.
- Run `import_scans.py` and `import_works.py` through the Unreal Python plugin to import previously absent assets and populate the bounds and path inventories under `Saved`. `finalize_art.py` updates the masks, shader usage, weather material graphs and mesh settings. It requires a full rendering editor. `dress_reach.py` also requires the full editor for mesh LOD editing.
- The gameplay reel uses `capture_play.py` in a windowed editor, with `-UseFixedTimeStep -fps=30` and an unused `-OutlandsSaveSlot=Rylra_Automation_...`. `encode_reel.py` accepts the resulting directory and a new MP4 path. FFmpeg validates the output after encoding.

## Recording a run

The first-day route in `first_day.py` steers the pawn along the access road, approaches live resource sites, uses the crafting and placement controls and then reloads the world in a new editor play session. The route records a checkpoint after each operation. The inventory display in the replay changes at those checkpoints, so it can trail changes visible in the game by the duration of an action.

`Tools/Rylra/verify.sh film` uses Unreal's deterministic audio device to record the master mix inside the editor. The full PNG sequence is under `Saved/Reels` and the WAV is under `Saved/BouncedWavFiles`. The encoder checks frame numbering and timing before combining them. The resulting movie and its `checkpoints.js` must stay together. To refresh the local replay after reviewing a new take, copy the movie to `Docs/Proof/First-Day.mp4` and its matching checkpoint file beside `Docs/Proof/Replay.html`. The viewer opens directly from disk.
