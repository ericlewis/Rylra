# Fab shortlist for Meadow Reach

## Buying decision

**Hold off on [Ultimate Multiplayer Survival Engine (UMSE)](https://www.fab.com/listings/09f8c762-95f2-48db-b836-2c67652545d1).** The seller reports testing approximately 15–20 players over Steam peer-to-peer in the Fab FAQ. That leaves dedicated-server persistence, access permissions and the existing damage model to verify for Rylra. [Dreamrise’s free Steam demo](https://store.steampowered.com/app/5171770/Ultimate_Multiplayer_Survival_Engine/) supports online and LAN sessions. Steam lists Windows requirements. Demo gameplay can establish how the systems feel. A project-level test is needed to assess integration with the game.

Fab’s signed-in Unreal Engine format panel listed the following on December 18, 2026, local time. The public Fab page gave the same UMSE versions, platforms and price range. The Mac verification below covers the owned V6 project only.

| Product | Library | Unreal versions on Fab | Development platforms | Delivery |
| --- | --- | --- | --- | --- |
| [Ultimate Multiplayer Survival Pack V6](https://www.fab.com/listings/5960fe93-0f5a-433f-b02a-db4db30a9cba) | Owned | 4.26–4.27 and 5.0–5.9 | Windows, macOS, Linux | Complete project |
| [Ultimate Multiplayer Survival Engine](https://www.fab.com/listings/09f8c762-95f2-48db-b836-2c67652545d1) | Personal $499.99 or Professional $1,499.99 before tax | 5.4–5.9 | Windows, macOS, Linux | Complete project |

[Dreamrise’s product page](https://dreamrise.ai/store/8cf9e922-bec9-4a24-82bb-64515844da55) lists UMSE through UE 5.8. The Fab detail panel has a newer compatibility range. Fab’s detailed format panel lists 626 Blueprints, zero C++ classes and a Mac target. The seller provides Steam, MetaHuman and climbing support as separate integrations after verification. I did not purchase or install UMSE.

### What the owned V6 project showed

I created a separate V6 project at `Saved/FabReview/RylraV6/RylraV6.uproject` from the licensed library. Unreal 5.9.0 on Apple silicon compiled 363 Blueprints, including animation and widget Blueprints. There were zero compile errors, zero failed loads and one warning. The lobby control button's hover animation references a missing text widget. The local review in `Saved/PlaytestHistory/Pre-0.2.1/Docs/FabReview/v6.json` records the checks and dependency counts. The compiler excerpt in `Docs/FabReview/v6-compile.log` includes the warning.

The offline play and network logs in `Docs/FabReview/v6-local.log` cover V6's demo map on this Mac. I launched the installed editor in game mode without graphics, Steam or voice. The solo map reached its own survival game mode. It warned about a missing level actor, a duplicate animation slot and an empty completed-quests array.

I ran a listen server bound to loopback and joined it with another game process. The client joined, rejoined and joined again after restarting the host. In all three attempts the host reported an actor-channel failure for `BP_CarManager_C`. Each client also logged a failed actor spawn and a rejected weather change. The first host reported one connection timeout after the returning client had requested exit. All processes exited normally. These checks cover local connection setup. They leave driving, shared construction, permission enforcement, save restoration, dedicated servers and online matchmaking unproven. They cannot establish whether UMSE shares any of V6's issues.

The V6 building component has 26 direct project dependencies, including its game instance, player inventory, game mode and server save. Following hard package references under `/Game` reaches 1,291 packages including the component, with 291 Blueprint packages. The cupboard, chest, mission component and buggy reach the same number. This counts references in the supplied editor project. It cannot predict RAM usage or how many assets ship in a cooked game. V6 and UMSE are different products. UMSE’s dependency graph is unknown.

The V6 engine configuration in `Saved/FabReview/RylraV6/Config/DefaultEngine.ini` also assigns different meanings to the same collision slots used in [Rylra](../Config/DefaultEngine.ini).

| Custom channel | Rylra | V6 |
| --- | --- | --- |
| 1 | Interaction trace | Projectile |
| 2 | Weapon trace | Water |
| 3 | Weapon capsule trace | Interactable |
| 4 | Weapon multi-trace | Projectiles |
| 5 | Aim assist | Foliage |

Keep Rylra's game instance, collision definitions, inventory and save authority. Study V6's cupboard permission checks and its separate player, building and vehicle save records first. For a small art-only trial, the V6 wooden wall part reaches just six project packages. Its demo art is more stylized than the timber currently in use. I kept the Hivemind kit.

### What would justify reconsidering

Verify UMSE in an isolated host and client session on a supported machine. Put a known stack in a locked crate, break one supporting wall, disconnect the client and restart the host. Check the access list, one copy of each stack, wall openings and remaining roof supports on reconnect. Require a working example of one of those systems running with Rylra's controller, equipment and save ownership before migrating anything into this project.

## Optional content

The owned MAWI, Hivemind, STABUILD, M5 and soldier packs already supply the environment, timber, support settings, fire effects and characters. No purchase is needed. The following previews were absent from the title searches in My Library. Store ranges in USD are pre-tax observations and can change. I checked each product's Fab format panel. None of these optional products was installed or tested locally.

| Order | Product | Listed support and price | Recommendation |
| --- | --- | --- | --- |
| 1 | [Warehouse – Abandoned Factory District](https://www.fab.com/listings/b2a39b15-e4c7-4bc5-9b49-2cea34b72b3e) | UE 5.9, macOS development and Mac target, $59.99–$149.99 on sale | Best version match. Preview the pumps, platforms and electrical equipment. Migrate individual meshes if they have separate pieces, clean pivots and collision. Keep MAWI and the current support rules. |
| 2 | [Impacts FX](https://www.fab.com/listings/ade787bf-8fe6-414f-ab4e-c6484960a579) | UE 5.4–5.8, macOS development and Mac target, $12.99–$21.99 | Best small VFX trial. The seller lists 35 Niagara effects covering surfaces including glass, metal, stone and wood. Check one effect in a copy of the project and cook it for 5.9 before adopting the rest. |
| 3 | [Optimized Wall Damage Decals](https://www.fab.com/listings/1aea1e9a-90cb-4219-b6da-35f025c9f85e) | UE 5.8, macOS development, $14.99–$24.99 | Check chipped paint, leaks and worn edges at the waterline and beneath pipe runs. Verify the 5.9 Mac package before using it broadly. |
| 4 | [Rusty Abandoned Vehicles](https://www.fab.com/listings/7bc86ded-7072-489a-afe5-da49a5f5b7c4) | UE 5.7–5.8, macOS development, $9.99–$13.99 | Seven static vehicles for forest-road cover and salvage. Driving or detachable panels require separate rigging or fracture work. |

### Defer for this Mac

- [Chaos Destruction VFX](https://www.fab.com/listings/55e04614-9e3b-4d9d-bb4b-0f4380fd5a77) is a strong mechanical fit. Its Blueprint responds to Chaos events, selects Niagara effects by material and limits how many fire together. Fab lists UE 5.9 but only Windows development. Ask for a Mac package demonstration before spending $9.99–$14.99.
- [RealImpact](https://www.fab.com/listings/5ef63b75-0d2c-40c8-9ed4-b7bc4cf9c99f) targets close-range hit marks. Fab lists UE 5.8 and Windows development, $29.99–$59.99.
- [M-Rifle FPS Animations](https://www.fab.com/listings/2550c04c-24ce-4ae9-8f9a-6a24510b61de) would require checking retargeting and support-hand placement with the existing soldier. Fab lists a complete project for UE 5.6–5.7 with Windows development and a Mac target, $14.99–$59.99.

For a trial, test the first use and the second use of each effect. Measure frame times on Metal at the same location and resolution. Check the first break, sustained debris load, collision, the packaged build and saved holes. Keep all damage and inventory decisions in the game.
