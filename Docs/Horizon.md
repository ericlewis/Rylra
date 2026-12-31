# Salt Reach · Meadow Reach implementation plan

The current direction is a timber and steel pumping station in MAWI's forest. The player starts in third person with a real uniform, an M4A1 and hand tools. A small drone, the suit gauge and the live case lights are the visible hints of future technology. Keep the view clear during play. Give equipment, storage and crafting more space when the player opens them.

## Release checks

1. Preserve the installed 5.9 project, maps, old saves and playable build. Confirm engine compatibility before updating project metadata or importing owned content.
2. Integrate the terrain and equipment, then check a full route from a fresh start through gathering and crafting to a saved camp. Test the earlier meadow save format in a disposable copy.
3. Verify the regular controls, support and destruction with real game input. Inspect captures in direct sun, rain and low light. Test damage across a full world restart.
4. Package for Apple silicon, check the signature, launch twice, inspect the standalone UI and measure a stationary viewpoint at 1080p. Keep the previous app available until the new one passes.
5. Validate the continuous recording against its input log and the highlights against their shot timings. Publish both with the build evidence. Record which sequences use staged resources or time changes.

## Meadow Forest integration

The player chose MAWI's Meadow Forest Biome for the playable world. Inspect the included example terrain, forest layout, materials, water and runtime virtual textures. Build a distinct Rylra meadow level so its saves cannot overwrite an existing coastal camp. Bring the playable station, supplies, harvesting and traders into the forest. Check ground contact, the chart, water and construction against the new level. Point the editor, game, tests and packaged binary to the same map once verified.

The main risks are glare, blocked movement, unintended changes to the player's existing world, forest rendering on Metal, and cooked-only asset failures. Use a project-local art directory and independent automation slots. Validate the archived build separately from Play in Editor.

## Field equipment

Start in an over-the-shoulder view. Keep a first-person toggle. Drive the licensed soldier with the existing character animation, preserve weapon actions and use the same harvesting models at both distances. Verify on foot, in tight corners, while aiming, during harvesting and after respawn. Review owned systems for useful integrations that preserve the existing survival inventory, construction, controls and saves. Check 5.9 project metadata against the installed engine before changing plugin settings.

## Survivor interface

Use the player's reference for spacing, contrast, illustrated items and the relative importance of equipment, pack and recipes. Keep the actual soldier, field items and survival rules.

1. Import original transparent item sheets, create the inventory backdrop and render the equipped character in isolation. Check edges, exposure and the cost of closing and reopening the menu.
2. Use a shared six-cell belt and compact colored vital signs. Keep the world clear of persistent tutorials and resource panels. Keep warnings, tool condition, ammunition and contextual actions readable.
3. Combine the pack grid, crafting list and worn equipment. Support pointer selection, recipe filters, recipe search, crafting, cancel and use alongside the existing keyboard flow. The chart must retain its pin and zoom behavior.
4. Exercise mouse and keyboard paths, the real harvesting and crafting route and a fresh-world reload. Inspect empty and populated views. Ship only after verifying the revised Mac package.

## During play and construction

1. Keep the heading tape, a six-slot belt and three vital signs visible. Show reserve rounds, loaded rounds and the spread of the equipped rifle only while using it. Check both cameras, low ammo, and compass wraparound with a chart pin.
2. Compare the owned construction models with the three-metre grid, door swing, ten stair treads and storage clearances. Keep collisions, build costs, support, and saved transforms stable. Use the selection menu and placement preview to show the actual part.
3. Inspect a built shelter before and after reinforcement, check its entrance, workbench and storage, then verify a clean load, a normal first day and the packaged game.

## Forest and destruction revision

The player asked to move away from the overt science-fiction art. Preserve the first Horizon map and its generating files under `Saved/Versions/2026-12-18-horizon`. Keep the forest, industrial setting, gameplay, soldier, guns, sparse HUD and item sheets.

1. Replace the orbital skyline, neon road and suit accessories with a weathered woodland utility yard, physical signs and salvage. Use the owned Hivemind timber kit for construction. Keep the nine remote depots, navigable routes and cargo interactions.
2. Route confirmed weapon hits and reachable tool contacts through a single authoritative damage path. Support breaches, material resistance, volatile props, trees, boulders and loss of structural support. Separate harmless physical debris from surviving collision. Keep manual dismantling safe.
3. Persist only changed parts and containers. Save broken openings, carry materials and cargo from destroyed storage into recoverable bundles, and re-evaluate camp equipment when the floor beneath it collapses. Existing version 2 saves must load without a reset.
4. Verify the real weapon and tool paths, damaged and repaired collision, redundant supports, destruction cascades, salvage conservation, save and restore, and a cleared sight line. Check footage on Metal, preserve the original maps and keep new packaged proof separate from staged examples.
