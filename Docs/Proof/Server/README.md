# Rylra 0.2.1 local test results

These checks ran on one Apple silicon Mac. A separate game process played each survivor. All hosted connections used loopback. The [public download](../../Release/PublicPlaytest.md) remains on 0.1.0. Its network version cannot join this preview.

## Linux dedicated server

The [x86-64 Shipping build](linux-build.json) cooked 8,130 packages for Meadow Reach with zero errors. The three warnings concerned the read-only developer directory and two gamepad audio endpoints. The staged executable matched the linked target. The packaging check verified all three pak archives and read 136 configuration files. The installed package contains 28 files and occupies 1,425,003,238 bytes.

| Check | Observed result |
| --- | --- |
| [Shipping Mac client](linux-host.json) | Both DTLS handshakes completed. The first run saved generation 4. The next process loaded 4 and saved 7 with the same world and one visitor pack. Time stopped while nobody was connected. |
| [Restart and recovery](linux-host.json) | A duplicate host was refused, a stale readiness file was replaced and an intact generation 6 survived recovery. Two truncated files, two empty files and two solo saves each blocked writes. |
| [Mac launcher](linux-launcher.json) and [rendered repeat](linux-rendered.json) | Launch Services opened the Shipping app twice without rendering and twice with a [visible game window](linux-shipping.png). Each pair connected to its own disposable camp. The same visitor returned, both handshakes completed, and each server saved and stopped. |
| [Transfer copy](linux-transfer.json) | All 31 archive members were read back. In a separate Linux container with external networking disabled and no project or engine mount, the extracted server kept its four access keys and reopened the same camp on its second start. |

See [playing locally and moving the server](../../LinuxServer.md) for the launcher, save paths and archive checksum.

### A four-player camp after migration

The [migration run](linux-migration.json) used four returning characters from a 0.2.0 Mac test camp. The Linux Shipping server read both older snapshots. The clients ran on the Mac in editor game mode so the test could drive the normal menu, construction and inventory actions. These images came from that run.

| Returning to the existing camp | After building a wall and restarting Linux |
| --- | --- |
| ![Original timber foundation and shared storage at the pumping station](linux-before.png) | ![The returning builder sees the new wall on the original foundation, with their inventory restored](linux-return.png) |

The builder spent six timber on the wall and deposited one in the crate. A second player withdrew it while the builder was offline. After the server restarted, the builder had 38 timber, the second player had 2 and the crate held 1. The foundation, wall and storage persisted. The world advanced from save generation 14 to 23, then to 34. All ten original files kept their hashes.

Each of the four clients saw all four survivors. The server refused a fifth player, an unencrypted connection, the retired invitation and a wrong key. The replacement invitation restored the builder's original pack.

The Linux process used 1,543.4 MiB of resident memory at the four-player sample. The highest recorded usage was 1,860.6 MiB. These measurements came from the x86-64 process under translation on Apple silicon. They exclude the rest of the virtual machine and do not establish a minimum cloud specification.

### Recovery regression

The first Linux build mistook nonexistent files for damaged saves. A [Unix file size fix](../../../Tools/Rylra/Linux/ue-5.9-unix-file-size.patch) corrected all three failed lookups in seven file checks. A second test uncovered a cached game object that still used the previous reader. The build now compares source bytes and timestamps changed files when it copies them to Linux. The clean build's compiled call sites reference the current reader.

The [eight recovery tests](linux-recovery.json) used the rebuilt server executable with the previous Linux cook. Intact snapshots loaded generation 7. Removing 1, 4, 12 or 64 bytes from that snapshot made the host load generation 6 with the visitor intact. In each case it replaced only the damaged file. Two truncated snapshots, two empty files and two solo saves all blocked startup and stayed byte-identical.

## Current Mac packages

| Pause menu | Join a camp |
| --- | --- |
| ![Salt Reach pause menu with Play with friends](pause.png) | ![Host a LAN camp or paste a private invitation to join a server](friends.png) |

The [rebuilt applications](mac-current.json) use Shipping build `61469031.0.53` and Development build `61469031.0.54`. Both use project version 0.2.1. Each Mac cook completed 8,131 packages with zero errors. The two warnings were fallbacks for the gamepad speaker and vibration endpoints. The Android file server plugin was absent from both target receipts and packaging manifests. The retired token was absent from all 126 Shipping and 128 Development configuration files extracted from the archives.

The [Shipping solo test](mac-current-solo.json) started the normal game twice in a new slot. The clock continued and food and water decreased on the second launch. Neither run showed a network socket during sampling. The [Mac launcher](mac-launcher.json) started two successive headless visitors through Launch Services and saved the camp on exit.

The [Shipping host test](mac-current-host.json) refused a second writer. It recovered from a newer snapshot missing its last byte and from a newer snapshot containing a solo world. The intact generation stayed byte-identical in both cases. Three pairs of unusable snapshots were tested separately. Two truncated files, two solo worlds and two empty files all blocked startup without a write.

The [Development solo test](mac-current-development.json) used a temporary copy signed without network entitlements. It kept the same executable UUID and packaged world. Both the first launch and the reload found the forest, sky, soldier, rifle and three traders. The installed Development app retains its multiplayer entitlements.

The [editor multiplayer test](editor-admission.json) ran a server, restarted it and checked real game connections with four simultaneous clients. Every client saw all four survivors. A fifth received the full-crew message. A replacement invitation restored the builder's kit. The server rejected a retired invitation, a wrong key and a plain connection.

In an earlier run one editor client reported 10.16 seconds without receiving packets while loading the world. The repeat staggered client startup, reduced competing compilation work and passed the same network assertions. The test restricted editor TCP listeners and used a loopback-only asset cache. These results do not establish frame rates or server capacity on other hardware.

## Earlier 0.2.1 gameplay and access checks

| Test | Observation |
| --- | --- |
| [Builds](mac-builds.json), [Development](mac-development.json) and [Shipping](mac-solo.json) | The first pair of arm64 apps passed signature and game data checks. Each saved a new solo game and loaded it on the next launch. |
| [Launcher](mac-launcher.json) and [server recovery](mac-host.json) | Two headless clients opened in succession through macOS Launch Services. Quitting the first left the host running. A separate restart test restored generation 4, saved 7, recovered from 6 when 7 was incompatible and left two incompatible files untouched. |
| [Joining a private camp](mac-admission.json) | The crew accepted four visitors. A fifth was turned away. Plain connections, a retired invitation and a wrong key were refused. A replacement invitation restored the returning survivor's kit. |
| [Simulated network delay](mac-emulated.json) | The local Development processes ran with 35–55 ms of outgoing delay and 1% packet loss at each endpoint. This test does not measure an internet route. |
| [Hosted world migration](mac-migration.json) | A previous four-player camp reopened with the same identity. The builder added a wall and deposited timber. A second player collected it after the builder left. A cold restart restored the foundation, storage, wall and separate inventories. All ten original files kept their hashes. |
| [LAN migration](lan-migration.json), [crew](lan-crew.json) and [recovery](lan-recovery.json) | The peer-hosted path retained its separate saves. Five original files were unchanged. A damaged test world recovered from its earlier generation. |

## Project and save migration

The [asset audit](assets.json) read 3,048,592 serialized names in 26,898 packages. It found no previous identifiers in those name tables. The stored hashes for names containing `Salt` matched. The migration also checked 4,947 World Partition records and repaired 121. The [asset manifest](../../../UnrealAssets.sha256) covers those packages and 188 other local inputs. Both copies of the 0.1.0 playtest still matched their original file receipts.

The [save reader test](upgrade.json) covered the previous settings format, a coastal save with a 15-minute clock and the editor host. We [repeated the coastal test](mac-coastal.json) after rebuilding the editor in the active checkout. Only the first load of the copy needed an import. A second load retained the clock and building count. Raw saves, visitor passes and invitations stay on the development Mac.

The [50 field checks](field.json) exercised the cameras, menus, survival systems and construction tools. The [first-day route](route.json) covered 171.57 m and 13 checkpoints, including a reload. The [16 destruction checks](destruction.json) exercised collision, Chaos fragments, Niagara effects, collapse, repair and persistent damage. These editor tests stage positions and supplies and use disposable slots.

From the project root on the development Mac, run the following checks with the licensed local content installed. Set `coastal_save` to a previous 15-minute coastal world. The test copies it before opening the game.

```sh
python3 -B Tools/Rylra/test_coastal_migration.py "$coastal_save"
bash Tools/Rylra/verify.sh test
bash Tools/Rylra/verify.sh destruction
```

See [Mac host tests](../../HostedCamps.md#reproduce-the-local-tests) and [Linux setup](../../LinuxServer.md) for reproduction steps.
