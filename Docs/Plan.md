# Rylra • 0.1

A stranded worker survives on an estuary that supplied a flood barrier. Recover dry fuel, purify water, build a working camp, and bring the coastal relay back on line. A storm makes shelter and the timing of a supply trip matter. Industrial silhouettes, worn timber, lichen, wet stone and late light carry the setting.

## Work order and evidence

1. Verify a fresh Unreal Engine 5.9 editor build on this Mac. Port the project owner's coastal gameplay and non-stock art to the new project. Keep a separate save namespace. Check the map, pawn, experience, asset references, trader assemblies and input in an actual game world.
2. Establish continuous survival. Connect needs, injury, temperature, weather, movement and character health. Exercise gathering, consumption, production, death, recovery and save/load with positive and negative tests.
3. Develop the settlement loop. Build and repair shelter, keep fire and storage functioning, refine materials, grow food, improve equipment, trade, and restore local services. Charge resources once, check distance and support, and persist state across restarts.
4. Review the playable experience. Give the coast an identifiable industrial skyline and legible routes, use detailed scanned surfaces and props, simplify the HUD, and test player-height views across daylight, night and bad weather.
5. Validate with repeatable Mac builds, native gameplay checks, rendered play and an independent save/restart. Document controls, asset provenance, and the limits of the tested build.
6. Check the standalone window with real keyboard input. Route Escape through Common UI before the player controller, verify that closing a field page keeps the game running and that pausing stops the clock. Enable Retina rendering and verify the actual back buffer and frame times on the Mac.
7. Walk from the intake to a working camp through player input, starting with an empty material inventory. Require actual harvest and production, a lit hearth, a claimed locker, a paid foundation and a saved world. Collision, interaction priority and missing materials should fail this route.

## Risks

- Binary map and experience references require their original module and package paths. Preserve those names internally.
- Runtime asset references and MetaHuman assemblies must load in the 5.9 build. Record failures separately from compiler results.
- The existing economy uses one player. Check ownership, interaction range, and persistence before extending multiplayer claims.
- An automated state test cannot judge lighting, visibility, input or frame pacing. Review the native Metal output separately.

## Implementation decisions

- Use the native UE 5.9 starter package and the owner's existing coastal layer. The standalone game uses dedicated controller components for physiology, crafting, the field book, deployment and save records. The session authority is local.
- The trader palette creates an editor-only default object. Rylra's cook excludes that subobject and explicitly requests the three live instances, their actor and their gesture clips. Check the packaged app on a fresh start and a reload.
- Use an elevation chart generated from the terrain function so its contours and shoreline match the world. Record only the Play in Editor viewport for the gameplay reel.
- Keep automation saves separate and exercise default play through real controls. Specific test cases grant inventory, move the avatar or advance time for repeatability. The reel uses harvested ingredients for the hearth and a separate building fixture for the camp.
- Record the continuous first-day route separately. Drive movement, aim, resource collection, the chart, crafting and the placement preview, with a fresh save and no inventory grants. Restore the pack, hearth, locker and foundation after ending that session.

See the [project guide](../README.md) for launch, controls and validation.
