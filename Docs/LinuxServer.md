# Rylra dedicated server · 0.2.1

## Play on the development Mac

Start OrbStack and double-click [Play Linux Camp.command](../Play%20Linux%20Camp.command). Keep Terminal open. The launcher runs the x86-64 Shipping server in a local Linux container, waits for the world to load, then opens the matching Apple silicon game. Only this Mac can reach the published UDP port.

Build with **F**. Quit the game, leave Terminal open and press **Return** to reconnect. To test a cold restart, quit the game and press **Q** then **Return** in Terminal. Wait for the server to finish saving before launching it again. The world remains available while the server and Mac stay awake. If the Mac goes offline, players lose access until the host is back.

![The packaged Mac game at Intake 03 after rejoining the local Linux server](Proof/Server/linux-shipping.png)

The [rendered launcher check](Proof/Server/linux-rendered.json) used the installed Mac Shipping app twice. This is the game window from the second connection.

The Mac and Linux launchers each have a separate camp called `meadow`. Both default to port 7777. To use another camp or port, run the following from the project directory.

```sh
./Play\ Linux\ Camp.command --camp north --port 7781
```

The launcher uses the local Shipping client (`Saved/OnlineCamp/Builds/Rylra.app`), server package (`Saved/LinuxCamp/Builds/LinuxServer`) and local Docker image `rylra-ue-build:5.9`. It never pulls an image, rents a machine or opens a router port. The 0.1.0 public playtest uses an earlier network version.

## Private Linux transfer copy

The development Mac keeps the verified archive and its checksum under `Saved/LinuxCamp/Builds`. The [archive check](Proof/Server/linux-transfer.json) covers a clean extraction, two Linux starts and a cold restore. The game, launcher and notices are included. The host's world and invitation keys live separately.

For a local x86-64 Linux test, put the archive and [checksum file](Proof/Server/Rylra-0.2.1-server-linux-x86_64.tar.gz.sha256) in a new directory. As an ordinary user with Python 3.10 or later, run the following there.

```sh
sha256sum --check Rylra-0.2.1-server-linux-x86_64.tar.gz.sha256
tar -xzf Rylra-0.2.1-server-linux-x86_64.tar.gz
cd Rylra-0.2.1-server
sha256sum --check --quiet SHA256SUMS
python3 -B Tools/Rylra/host_camp.py start --linux-server LinuxServer --camp meadow
```

This uses `127.0.0.1:7777` on the Linux machine and saves to `~/.local/share/Rylra/Saved`. Stop with **Control-C**. The [Mac launcher](../Play%20Linux%20Camp.command) handles the local container's port mapping when playing on this Mac.

## Back up a world

Stop the server first. Open the following location with Finder's **Go to Folder**.

```text
~/Library/Application Support/Rylra/LinuxCamp/Saved
```

Keep both `SaveGames/Rylra_Online_meadow.sav` and `SaveGames/Rylra_Online_meadow_B.sav` together. The server loads the newest readable generation and preserves the other as a fallback. Keep `OnlineCamps/meadow.access` private. It holds the four invitation keys. Exclude temporary `.ready` files. On the Mac client, back up the `Rylra_Visitor_<world>.sav` files in the [player save directory](HostedCamps.md#saves-access-and-recovery) separately.

To move an existing Mac-hosted camp, stop both hosts. Copy its two snapshots and access file into the corresponding directories of an **empty** Linux state folder. Preserve the original files, account ownership and the access file's 0600 permissions. Keep the same camp name. The existing visitor keys identify the returning characters. Keep solo and LAN worlds in their original slots.

## Rebuild on this Mac

The [build script](../Tools/Rylra/Linux/build_local.sh) uses the licensed engine checkout in the local Docker volume named in `Saved/LinuxCamp/volume` and Epic's native x86-64 v26 toolchain in `Saved/LinuxCamp/SDK`. Supply a fresh output parent. The existing server stays in place.

```sh
out="$PWD/Saved/LinuxCamp/Builds/$(date -u +%Y%m%d-%H%M%S)"
bash Tools/Rylra/Linux/build_local.sh "$out"
python3 -B Tools/Rylra/test_linux_server.py "$out/LinuxServer"
python3 -B Tools/Rylra/Linux/archive_server.py "$out/LinuxServer"
./Play\ Linux\ Camp.command --stage "$out/LinuxServer"
```

The [transfer tool](../Tools/Rylra/Linux/archive_server.py) checks Unreal's manifests, rejects stray files and links, then reads back every archive member. It places the archive and checksum beside the stage. Use `--output` with a fresh directory to keep an earlier copy. Run `python3 -B Tools/Rylra/Linux/test_archive_server.py` to exercise the packer without a game build.

The host mounts game assets read-only. C++ and generated files live on the case-sensitive Linux volume. The build runs as the unprivileged builder account. The image contains the [Ubuntu build prerequisites](../Tools/Rylra/Linux/Dockerfile). It can be rebuilt locally with `docker build --platform linux/amd64 -t rylra-ue-build:5.9 Tools/Rylra/Linux`.

The local build applies a [Unix file size fix](../Tools/Rylra/Linux/ue-5.9-unix-file-size.patch) to the private Linux engine volume. It saves the original file in that build's artifact directory. The engine on the Mac stays unchanged. In UE 5.9.0 a failed `stat` could leave a positive size in the output buffer under x86 translation. On a new camp this made both absent snapshots look damaged. The fix checks the return value before reading that buffer. Missing files and existing zero-byte saves remain distinct.

## Build on native Linux

Use a licensed [engine source checkout](https://www.unrealengine.com/ue-on-github) at `5.9.0-release`, commit `3eff67728f3af055923319b71972e86b39cc77bd`. Follow Epic's [Linux setup](https://dev.epicgames.com/documentation/en-us/unreal-engine/linux-development-requirements-for-unreal-engine) and [dedicated server instructions](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-dedicated-servers-in-unreal-engine). Complete engine setup as an ordinary user.

If filtering dependencies for disk space, keep `Engine/Platforms/Wasm/Source/ThirdParty/Tint` and `Engine/Source/Programs/AutomationTool/IOS/Resources`. The Linux shader worker links the Linux Tint library and AutomationTool embeds two images from the iOS directory.

The matching Mac install uses network changelist 61469031. On a pristine source archive of that exact release with an unset changelist, use Epic's `Engine/Extras/Containers/Dockerfiles/linux/dev-slim/set-changelist.py` to populate `Engine/Build/Build.version` before compiling. A different engine revision needs a matching client rebuild. The normal engine and project version checks remain enabled.

Use a dedicated Linux engine checkout for Rylra. From the project root, apply the file size fix once to that checkout before compiling. The Docker build above handles this step automatically.

```sh
export UE_ROOT=/path/to/UnrealEngine
export LINUX_MULTIARCH_ROOT=/path/to/v26_clang-20.1.8-rockylinux8
git -C "$UE_ROOT" apply --check "$PWD/Tools/Rylra/Linux/ue-5.9-unix-file-size.patch"
git -C "$UE_ROOT" apply "$PWD/Tools/Rylra/Linux/ue-5.9-unix-file-size.patch"
bash Tools/Rylra/package_linux_server.sh "$HOME/rylra-build"
python3 -B Tools/Rylra/host_camp.py start --linux-server "$HOME/rylra-build/LinuxServer" \
  --state-dir "$HOME/.local/share/Rylra" --camp meadow
```

This command defaults to loopback. Keep the state directory private and outside the package. Stop with **Control-C**. In a second terminal, use the same options with `invite --seat 1 --output /path/to/new/private/file` to create an invitation. Stop first before using `rotate --seat 1`. A new invitation replaces that seat's old access key and preserves the player's inventory.

## Verify a migrated camp

The [migration test](Proof/Server/README.md#a-four-player-camp-after-migration) accepts a passing, isolated 0.2.0 four-player test report. Set `previous_report` to the directory containing its `online.json` and test saves. The test copies the original fixtures to fresh slots and drives Mac editor clients against the Linux Shipping server. It replaces the builder's invitation in the test copy while the host is stopped, checks that the returning builder still owns the same kit and tries the retired invitation, a wrong key and a plain connection.

```sh
python3 -B Tools/Rylra/test_camp_migration.py "$previous_report" \
  --linux-server "$PWD/Saved/LinuxCamp/Builds/LinuxServer" --crew --render
```

Use `--app "$PWD/Rylra.app"` for the packaged Development client on an isolated test machine. The recorded editor run restricted TCP listeners for Unreal's diagnostics and used an existing loopback asset cache. The ordinary [Shipping client tests](Proof/Server/linux-host.json) use the installed app.

Keep the raw reports private. They contain game logs and disposable visitor passes. For a future public endpoint, first check a matching client from a second physical network, back up the state, verify recovery and approve the monthly cost. This local setup has no public endpoint.
