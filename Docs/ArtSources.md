# Salt Reach asset ledger

## Authored for Rylra

The Mac icon depicts Intake 03, the radio mast and the forest at sunrise. Its vector source is [meadow.svg](../Tools/Rylra/meadow.svg). [app_icon.py](../Tools/Rylra/app_icon.py) uses rsvg-convert to regenerate the included Xcode asset catalog.

The [loading screen](Proof/Coop/loading.jpeg) uses an unedited 3024 × 1820 viewport capture of the modular soldier at Intake 03. The [review tool](../Tools/Rylra/review.py) used its `approach` position with `-RylraHideHUD`. The [Field UI importer](../Tools/Rylra/Inventory/import_field.py) stores the local `Tools/Rylra/Inventory/T_MeadowApproach.png` source as a nonstreaming BC7 texture. The game draws the title, activity indicator and session hint separately.

[foley.py](../Tools/Rylra/foley.py) synthesizes the field book, metal latch and fire sounds at 48 kHz. The book and latch mix cloth noise with damped resonances. The fire uses a loop of filtered noise and short pops. The three inline Sound Waves live under `Content/Rylra/Audio`. [weather_materials.py](../Tools/Rylra/weather_materials.py) builds the corresponding fire shader with upward-moving turbulence.

The pump, overhead pipe crossing, separators, corrugated pump house, return mast, trade stall, freight case, pier and road kit originate in [works.py](../Tools/Rylra/works.py). The assets live under `Content/Rylra/Works`. The geometry uses local units in centimetres and real-world UV scales. [dress_reach.py](../Tools/Rylra/dress_reach.py) places them in the landscape with a deterministic seed.

[yard_kit.py](../Tools/Rylra/Horizon/yard_kit.py) generates the replacement pump hall and intake trusses, corrugated siding, glazing, pipe runs, enamel signage, pressure drums and barriers. The first 54 mesh sources include 30 separately modelled Voronoi cells. [metal_sections.py](../Tools/Rylra/Horizon/metal_sections.py) adds 27 metal profiles for six more collections, including folded siding, roof panels, flues and pipe runs. The editor utility `RylraFractureBuilder.cpp` bakes their shape, mass and contact data into two Chaos Geometry Collections. [fieldworks.py](../Tools/Rylra/Horizon/fieldworks.py) assembles the level, assigns support relationships and converts salvage props into separate damage targets.

The [Horizon recipes](../Tools/Rylra/Horizon) are the source of the inspection drone, the health gauge, the illuminated supply cases and the depot decks. The original art study included a planetary sky, a ring, towers and raised transit. Those scenes are excluded from the playable layout. The ground tools in both cameras use the wooden axe and pick scans.

The [inventory](Proof/inventory.png) and [construction menu](Proof/build.png) use four original, generated icon sheets. Each contains a four-by-four UV grid. Their sources live under `Tools/Rylra/Inventory` as `T_Resources.png`, `T_Workshop.png`, `T_Gear.png` and `T_Construction.png`. [Art.md](../Tools/Rylra/Inventory/Art.md) records the prompts. The [asset manifest](../UnrealAssets.sha256) identifies the local originals. The character preview is a separate live Unreal scene capture.

## Fab content in the project

| Product in the owner's library | Use in the project |
| --- | --- |
| [MAWI Meadow Forest Biome](https://www.fab.com/listings/829a9bce-3d9e-4d8a-bb80-d6346dfaf68a) | Copied procedural landscape, vegetation, trees, rocks, water, virtual textures and distant terrain. The intake footprint and paths are graded in the copy. |
| [City Sample Buildings](https://www.fab.com/listings/008fe959-5511-428e-93bd-f99b1179f6d5) | Metal surface maps for the station materials |
| [Ultra Dynamic Sky](https://www.fab.com/listings/84fda27a-c79f-49c9-8458-82401fb37cfb) | Sky textures were used in the earlier orbital study. The current sky uses the station’s weather and clock. |
| [Modular Soldier Pack Vol. 1](https://www.fab.com/listings/74fd2f65-1222-4afd-b330-68a4f0f82aca) | UE5 full-body soldier, modular patrol kit, gloves and fabric. A local copy of the shirt provides the first-person sleeves. The base animation set supplies the poses. |
| [m4A1 Gun](https://www.fab.com/listings/2731f975-c0f4-4bac-80a5-650eff8b4ebb) | AB3DX rifle art on the field rifle and its first-person view |
| [V100 Redux Pistol](https://www.fab.com/listings/0e115711-abfe-4c2d-a8fb-cf05b6b785e5) | Kamil Krasicki's sidearm mesh on the early patrol weapon |
| [Modular Wooden Buildings](https://www.fab.com/listings/da4eef5a-f6b1-4ae3-8258-34fc51915e27) | Hivemind planks, door, workbench, trim, crates, barrels and posts. The instancing flags are enabled on two project-local materials. |
| [M5 VFX Vol. 2](https://www.fab.com/listings/c5b0270a-a295-4644-a4be-42cb1e56a197) | M5VFX Niagara burst and ground fire, with separate dynamic lighting and impact audio from Epic. The seller’s 5.7 asset package was added as content to 5.9. |
| [STABUILD](https://www.fab.com/listings/318b9932-7961-4371-a41a-16d3415145f9) | The manager's base rating and loss per joint, component limits and stability color curve. The native grid propagates the strongest supporting connection. |

These products come from the owner's Fab library. Keep the source assets in licensed development environments. The gameplay build uses their cooked dependencies.

## Other imported content

- [Epic Games starter content](https://www.fab.com/listings/93faede1-4434-47c0-85f1-bf27c0820ad0) from the 5.9 Fab package. The base pawn, ability system, animation, equipment, game features, font files, effects and sounds remain in use.
- Epic's MetaHuman Crowd Sample from the existing Fab installation. The project contains a local copy of the content-only plugin. It uses UE 5.9's MetaHuman runtime modules. The sample's editor-only authoring dependencies are separate from the three assembled trader appearances.
- The owner's Outlands source, coastal landscape, art, experiences, tool animations and validation helpers from the earlier project. Binary assets still use the original Unreal package paths. Save files and generated build products from that project were excluded.
- [Poly Haven](https://polyhaven.com/license) supplies CC0 photogrammetry, industrial props, vegetation and surface maps. The [model manifest](../Tools/Rylra/scans.json) records source links and checksums. The [surface manifest](../Tools/Rylra/surfaces.json) covers the PBR materials for the custom kit. Source manifests for the earlier coast are in [CoastalSources](CoastalSources).
- The optional asset preparation step uses gltfpack 1.3.0 to bake component transforms and reduce dense meshes. The project loads imported Unreal assets directly.

The Epic content is separate from the CC0 assets. This workspace is a local development project.

For the local 0.1 build, the scan and surface manifests verified 313 model files and 30 texture maps. The imported assets contain 211 static meshes across 52 scan sets. The ten industrial meshes in `Content/Rylra/Works` are additional. These are library counts. Individual views use a subset of those assets.
