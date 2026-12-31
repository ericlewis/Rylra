# Salt Reach for Apple silicon

The original release receipts are preserved byte for byte under [local playtest history](../../Saved/PlaytestHistory/Pre-0.2.1/SHA256SUMS). Verification uses the names and hashes recorded at publication.

## Mac playtest 0.1.0

**[Download Rylra · Salt Reach on itch.io](https://ericlewis.itch.io/rylra-salt-reach)** · [Published page](ItchPage.jpg) · [Signed-out view](ItchAgeCheck.jpg)

Published December 25, 2026 at 09:50 UTC by **ericlewis**. The project is public, in development and set to [No payments](https://itch.io/docs/creators/pricing). The sole download is the 6.9 GB Apple silicon version. It requires macOS 14 or later, a keyboard and a mouse. Allow 17 GB for the ZIP and the extracted game. A signed-out visit reached the 18+ age prompt. The public link works directly. Search indexing remains unverified.

| itch.io project | Channel | Upload | Live build | Player version |
| --- | --- | --- | --- | --- |
| 5748865 | `mac-arm64` | 21905047 | 2874223 | 0.1.0 |

**Browser download** · [Published ZIP](../../Saved/Distribution/Browser/rylra-salt-reach-mac-arm64.zip) · [ZIP SHA-256](rylra-salt-reach-mac-arm64.zip.sha256)

Chrome downloaded 7,497,477,311 bytes from the published page while signed in as the publisher. The ZIP contained 54 files in 43 directories. Every file passed its CRC check and matched the size, SHA-256 and executable flag of the retrieved build. macOS libarchive also read the full 8,022,538,598 bytes. The ZIP retains Chrome’s quarantine attribute. The launch tests below used the Butler download. No date of birth was entered during the separate signed-out check.

**Distribution copy** · [Game and player files](../../Saved/Distribution/Rylra-0.1.0-mac-arm64) · [Signed file manifest](../../Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/MacDistribution.json) · [Signed app launch test](../../Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/SignedSmoke.json) · [Co-op evidence](../Proof/Coop.md)

Apple accepted the Developer ID submission for build `61469031.0.35`. Xcode exported the notarized app. The 13 native libraries and application use hardened runtime and secure timestamps. The stapled ticket, Gatekeeper and macOS distribution checks passed. The 54-file distribution folder is 8,022,538,598 bytes.

**Retrieved build** · [itch.io manifest](../../Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/ItchDownload.json) · [Fresh launch and reload](../../Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/DownloadedSmoke.json)

The authenticated Butler download matched all 54 source file hashes, including the stapled ticket and 14 cooked game files. Butler added executable permissions to five native libraries as shown in the upload preview. The two manifests record those flags separately. The retrieved app passed the same signature, ticket and distribution checks. It created a save, quit, reopened and continued the clock, hunger and thirst on an M5 Max. The test used its own save slot.

The game runs without Unreal Editor. One to four players can use the same version on a trusted LAN or encrypted private VPN. The host saves the camp between sessions. There is no public matchmaking or hosted world service.

The [Shipping co-op test](../Proof/Coop.md#shipping-playtest) used separate processes on one Mac. It covered guest return, duplicate refusal and persistence of the door state and inventory after restarting both apps. The retrieved build matches that candidate's executable UUID, [arm64 code sections](../../Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/Arm64Code.json) (`__TEXT,__text` in the executable and 13 libraries) and [cooked game data](ShippingPaks.json). Running on separate physical Macs and connecting across a private VPN still need testing.

### Distribution files

The [quick start](../../Tools/Rylra/Store/Start%20Here.txt), [playtest terms](../../Tools/Rylra/Store/Playtest%20Terms.txt), [privacy notes](../../Tools/Rylra/Store/Privacy.txt) and [credits](../../Tools/Rylra/Store/Credits.txt) ship beside the app. The notice set includes 71 local component records plus the [Microsoft license](https://github.com/microsoft/onnxruntime/blob/v1.24.3/LICENSE) and [third-party notices](https://github.com/microsoft/onnxruntime/blob/v1.24.3/ThirdPartyNotices.txt) for ONNX Runtime 1.24.3. The inventory is evidence of what was included. It does not independently establish each asset's purchase history or legal status.

The listing uses five gameplay captures, a [cover illustration](../../Tools/Rylra/Store/cover.svg) and a [banner](../../Tools/Rylra/Store/banner.svg). Run `bash Tools/Rylra/Store/render.sh` with librsvg, Impact, Helvetica Neue and DIN Condensed to reproduce the art. The [AI disclosure](https://itch.io/docs/creators/quality-guidelines) covers graphics, interface text and code. The project is tagged for sensitive content due to combat and fictional drug use.

### Release verification

Run from the project root. The preparation tool checks the version, stages the player files and verifies the upstream notice hashes. It requires a signed app at the distribution path. The verifier requires a stapled Apple ticket. Use a fresh output file for each verification.

```sh
python3 -B Tools/Rylra/Store/test_verify_download.py
python3 -B Tools/Rylra/Store/prepare_download.py
python3 -B Tools/Rylra/Store/verify_download.py --compare Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/MacDistribution.json
```

The [Butler uploader](https://itch.io/docs/butler/pushing.html) accepts a directory. Only the distribution folder belongs in the upload. Keep the signed archive, tool credentials, source project, raw art, diagnostic logs and local test data outside it. The standard itch.io launch detection found exactly one native Mac app. The app directory inside the download must retain `Contents/CodeResources`, which holds the notarization ticket. The private preflight build `2874110` predates the ticket. Use build `2874223` for 0.1.0.

To check the current channel again, verify its build number, retrieve it in a fresh directory and compare it against the **itch.io** manifest. This requires sign-in through Butler and roughly 8 GB of free space. Replace both manifests when qualifying a new version.

```sh
butler=Saved/Distribution/Tools/itch/butler
"$butler" status ericlewis/rylra-salt-reach:mac-arm64
destination=$(mktemp -d)
"$butler" fetch ericlewis/rylra-salt-reach:mac-arm64 "$destination/Downloaded"
python3 -B Tools/Rylra/Store/verify_download.py "$destination/Downloaded" --compare Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/ItchDownload.json
```

Add `--zip /path/to/download.zip` to the last command to verify a browser download. The checker streams the ZIP, checks each file's CRC, size, SHA-256 and executable flag and prints the archive's SHA-256. It rejects missing, duplicate or additional entries and symbolic links.

## Local review build

[Shipping app](../../Saved/Playtest/0.1.0-rc5/Rylra.app) · [Review ZIP](../../Saved/Playtest/0.1.0-rc5/Rylra-0.1.0-mac-arm64-local.zip) · [SHA-256](Rylra-0.1.0-mac-arm64-local.zip.sha256) · [Bundle inventory](MacCandidate.json) · [Cooked file hashes](ShippingPaks.json)

The December 25 build targets Apple silicon and identifies itself as Rylra 0.1.0, build `61469031.0.35`. The archive contains one app. The minimum OS recorded in the bundle is macOS 14. Hardware and OS support still need to be qualified on other Macs.

| Local check | Result |
| --- | --- |
| ZIP size | 7,637,720,906 bytes |
| Files inside the app | 46 files, 8,022,029,116 bytes |
| Unreal cook | 8,133 packages, zero errors, two gamepad audio endpoint warnings |
| Data files | All 14 match the freshly cooked Shipping files |
| macOS signature | Ad hoc. The app passed strict verification before and after extraction. The executable and 13 native libraries also passed individual signature checks. |
| Sandbox | Client and server networking enabled, debugger access omitted |
| Extracted contents | All 46 files match the reviewed bundle. The arm64 deployment targets are macOS 14 or earlier. |
| Solo | [Fresh launch and reload](../../Saved/PlaytestHistory/Pre-0.2.1/Docs/Proof/Coop/shipping.json) continued the saved clock, food and water. |
| Co-op | [Shipping playtest](../Proof/Coop.md#shipping-playtest) verified a host, a returning guest, duplicate refusal, coordinated shutdown and a cold restart on one Mac. |
| Use | Local development reference only. The distribution folder above contains the notarized game. |

The final revision rebuilt native co-op code and reused the 8,133-package Shipping cook. All 14 data file hashes matched the original stage. To reproduce the package from source, run `Tools/Rylra/package_shipping.sh` from the project root. It creates a new timestamped review directory. To test a specific extracted Shipping app, run `python3 Tools/Rylra/smoke_shipping.py /path/to/Rylra.app`. This creates a disposable save and verifies two launches. The multiplayer automation uses the separate Development target.

## Checklist for future releases

1. **Set the publisher and pricing.** The 0.1.0 playtest uses ericlewis on itch.io, free access and comments for support. Confirm any changes to the publisher, game name, support contact, distribution site or payment model. Keep each version available long enough for friends to match builds.
2. **Reconcile content rights.** Review the actual purchases and applicable licenses against the [asset ledger](../ArtSources.md). Check the prior Outlands content, Epic starter assets, MetaHuman, the Fab packs, fonts, audio and any embedded marks. Bundle only the compiled game and its cooked dependencies. Exclude all project files, raw marketplace sources, test data, development tools, machine logs and personal saves. The separate V6 sample stays in the development workspace. Use the [Fab terms](https://www.fab.com/eula), the [Epic Content License Agreement](https://www.unrealengine.com/en-US/eula/content) and the licenses attached to the actual acquisitions.
3. **Review notices and player terms.** Check the [Shipping target inventory](ThirdParty.csv) against the staged package. Unreal enumerates dependencies that include editor and sample assets. A path match is evidence to review, and an empty reference does not establish that a license is missing. Keep required third-party notices and any credits required by the [Unreal Engine EULA](https://www.unrealengine.com/en-US/eula/unreal). Have the publisher approve player terms covering Epic's required disclaimers, a privacy notice and a support or deletion contact. Review the [Epic release process](https://www.unrealengine.com/en-US/release) before introducing revenue. Section 4(a)(ii) of the current engine agreement addresses products without direct revenue.
4. **Review data flows.** Invitations disclose a private network address, UDP port and temporary access code. Share them privately. The host stores the settlement, player positions, personal packs and random visitor IDs. The guest keeps a return key on that Mac. Development networking logs may show machine names, addresses and invitation URLs. Keep logs private and redact reports before sharing. Verify the final build's online plugins, telemetry, crash reporter, platform prompts and any analytics on the download site. See the [bundle findings](#bundle-findings) below. Confirm actual data flows and the consent policy before posting a privacy statement.
5. **Finalize Mac distribution.** Keep the bundle identifier stable for existing sandbox saves, or provide a tested migration. Verify the version, minimum OS, icon, sandbox, local network usage description and both network entitlements in the built bundle. Sign nested native code from the inside out with the publisher's Developer ID Application identity. Sign the app with a secure timestamp and hardened runtime, preserving required entitlements and omitting debugger access. Refer to [Apple’s distribution guidance](https://developer.apple.com/documentation/xcode/packaging-mac-software-for-distribution) and [local network privacy guidance](https://developer.apple.com/documentation/technotes/tn3179-understanding-local-network-privacy).
6. **Submit only after approval.** Use an authenticated Apple notary profile for the publisher, submit the signed build, inspect the result, staple the accepted ticket to the app and rebuild the final archive. Validate the ticket and Gatekeeper assessment, then compute the final SHA-256. Use a separate distribution copy and keep the review ZIP local. Recompute the checksum after stapling and archiving. See [Apple’s notarization workflow](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow).
7. **Test the downloaded artifact.** Use another Mac without the editor or local project. Launch normally from a browser download with Gatekeeper enabled. Check the Apple silicon hardware and macOS versions you will advertise. Run the acceptance route below across physical machines and at least one private VPN connection. Record performance in the forest, during impacts and in a populated camp. The development machine alone cannot establish minimum hardware.
8. **Publish deliberately.** Choose a host that accepts the archive size and expected bandwidth. Post the download, checksum, known limitations, controls, version, release notes, content advisory, player terms, privacy notice and support link. Keep a rollback build and a save backup. Obtain approval before uploading, inviting players or announcing the release.

## Bundle findings

The [notice inventory](ThirdParty.csv) records 35 direct references, 110 filename matches and 78 entries for further review. These counts include development dependencies. Match them to the shipped product before writing credits. For future builds, check the signing team and submission authorization before uploading to Apple.

- **Network privacy.** The game uses the standard Unreal IP driver. This configuration has no packet encryption enabled. Invitations and visitor keys are for trusted players on a trusted network. Recommend an encrypted private VPN between households. Do not forward a public port or advertise an open server. The Mac template now uses [Apple's default App Transport Security settings](https://developer.apple.com/documentation/bundleresources/information-property-list/nsapptransportsecurity/nsallowsarbitraryloads) for web requests. That setting does not encrypt the game's UDP traffic.
- **Apple privacy manifest.** The packaged `PrivacyInfo.xcprivacy` declares product interactions for app functionality and analytics, gameplay content linked to identity for functionality, and crash data for analytics and functionality. Tracking is declared false. Compare these declarations with the app and its SDKs. The file by itself does not establish what was transmitted during a play session. [Apple privacy manifests](https://developer.apple.com/documentation/bundleresources/privacy-manifest-files)
- **Crash reporting.** The cooked configuration includes `bAgreeToCrashUpload=true`. Epic documents that specific setting as Linux-only. I found no Crash Report Client executable in the Mac stage and no project crash-reporting URL. If adding a reporter, verify its endpoint, unattended settings, retention and consent. [Epic’s UE 5.9 crash reporting documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/crash-reporting-in-unreal-engine)
- **Native libraries and fonts.** The bundle includes Steam's native library, Intel oneTBB, ONNX Runtime, Apple's Metal shader converter, Ogg and Vorbis. A library can load without activating its online service. The package includes FreeType and Orbitron notices. Reconcile the actual libraries, in-game fonts and static dependencies with the notice list before release.
- **Art.** The stage manifest includes MW Meadow Forest, MW Common, Modular Wooden Buildings, the modular soldier, M4A1 and V100, City Sample, M5, Ultra Dynamic Sky and the STABUILD stability curve. It also lists legacy coastal and starter maps. Check any retained sample art and remove unneeded content during release preparation. No V6 survival pack was bundled.

### Notice review priorities

Start with dependencies that loaded in the [two Shipping sessions](../../Saved/PlaytestHistory/Pre-0.2.1/Docs/Proof/Coop/shipping.json). The [inventory](ThirdParty.csv) also includes statically linked code and assets that need separate review.

| Component | What to check |
| --- | --- |
| ONNX Runtime | The bundled `libonnxruntime.1.24.dylib` reports version **1.24.3** in its arm64 load command. The target metadata says **1.24.1**. The distribution uses the upstream **1.24.3** notices instead. |
| Steamworks | Both the executable folder and the game binaries folder contain `libsteam_api.dylib`. Check Valve's distribution terms for a non-Steam download and whether this target needs the library. The metadata points at a subscriber agreement. |
| Metal shader converter | Review the terms for `libmetalirconverter.dylib` itself. A Metal C++ header entry in the inventory does not establish coverage. |
| oneTBB, Ogg and Vorbis | Check `oneTBB_LICENSE.txt`, `OggVorbis1.2.0_License.txt` and the Vorbis quality improvements notice against the installed libraries. |
| Fonts and FreeType | Verify the Roboto, Orbitron and FreeType attributions. The two loose notice files are a FreeType acknowledgment and the Orbitron license. |

## Physical playtest acceptance route

- Launch a fresh install, create a solo save and reopen it. Confirm the app handles denial of the local network prompt gracefully.
- Host from Escape, invite a second Mac and verify a stale invitation fails. Both players should see each other on the chart and be able to gather, craft and open the field book.
- Have the host place a foundation and stock a crate. Have a guest add a wall, frame, door and hearth. Simultaneously try to withdraw the last item from the crate and confirm the total is conserved. Check the lock, reinforcement, repair and open-door collision on both players.
- Disconnect one guest during play. Rejoin with the same Mac account and verify their position, supplies, order queue and return point. Repeat with the host quitting first, then reopen the same camp with a fresh invitation. Confirm a different Mac receives a fresh pack.
- Quit, back up both camp generations and the guest return key, then try the next version against a copy. Verify the original solo save still opens. Confirm broken panels, breached walls, power and locker positions before approving an update.
