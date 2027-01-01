#!/usr/bin/env bash
# Reuse the licensed source checkout in the local Linux build volume.
set -euo pipefail
cd "$(dirname "$0")/../../.."
root="$PWD"
cache="${RYLRA_BUILD_CACHE:-$root/Saved/LinuxCamp}"
out="${1:-$cache/Builds}"
sdk="$cache/SDK/v26_clang-20.1.8-rockylinux8"
jobs="${RYLRA_BUILD_JOBS:-8}"
if [[ ! -s "$cache/volume" || ! -x "$sdk/x86_64-unknown-linux-gnu/bin/clang++" ]]; then
    echo "Missing local engine volume name or Linux toolchain under $cache" >&2
    exit 1
fi
volume="$(cat "$cache/volume")"
[[ "$volume" =~ ^rylra-ue[0-9a-z-]+$ && "$jobs" =~ ^[1-9][0-9]*$ ]] || exit 2
python3 -B -c 'import sys; sys.path.insert(0,"Tools/Rylra"); import local_linux_camp; local_linux_camp.verify_local_engine()'
docker volume inspect "$volume" >/dev/null
if [[ -e "$out/LinuxServer" || -L "$out/LinuxServer" ]]; then
    echo 'Choose a fresh output parent to preserve the previous LinuxServer.' >&2
    exit 1
fi
mkdir -p "$out"
out="$(cd "$out" && pwd)"
stage="$(mktemp -d "$out/.linux-XXXXXXXX")"
trap 'rmdir "$stage" 2>/dev/null || true' EXIT

mounts=(-v "$volume:/build" -v "$sdk:/sdk:ro" -v "$stage:/export")
for part in Rylra.uproject Source Tools Plugins Config Platforms Build; do
    mounts+=(-v "$root/$part:/source/$part:ro")
done
# Keep the case-sensitive C++ tree on Linux. Read the large game assets in
# place and exclude generated Mac intermediates and all private save data.
mounts+=(-v "$root/Content:/build/Rylra/Content:ro")
while IFS= read -r -d '' content; do
    mounts+=(-v "$root/$content:/build/Rylra/$content:ro")
done < <(find Plugins -type d \( -name Binaries -o -name Intermediate -o -name Saved \) -prune \
    -o -type d -name Content -print0 -prune)

# MSBuild workers from the tool bootstrap cannot be reused after this
# container exits. Release them before the much larger C++ build and cook.
docker run --rm -i --pull=never --platform=linux/amd64 --user=1000:1000 \
    --cap-drop=ALL --security-opt=no-new-privileges "${mounts[@]}" \
    -e HOME=/build/home -e NUGET_PACKAGES=/build/home/.nuget/packages \
    -e UE_ROOT=/build/engine -e LINUX_MULTIARCH_ROOT=/sdk \
    -e DOTNET_EnableWriteXorExecute=0 -e DOTNET_EnableHWIntrinsic=0 -e COMPlus_EnableHWIntrinsic=0 \
    -e DOTNET_CLI_TELEMETRY_OPTOUT=1 -e DOTNET_NOLOGO=1 -e DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1 \
    -e MSBUILDDISABLENODEREUSE=1 -e DOTNET_PROCESSOR_COUNT="$jobs" -e RYLRA_BUILD_JOBS="$jobs" \
    -w /build/Rylra rylra-ue-build:5.9 bash -euo pipefail <<'BUILD'
ulimit -c 0
test -f /build/engine/Engine/Build/OneTimeSetupPerformed
test -f Content/Rylra/Maps/L_MeadowReach.umap
mkdir -p /build/artifacts
exec 9>/build/artifacts/rylra-build.lock
flock -n 9 || { echo 'Another local build owns this volume.' >&2; exit 1; }
build="$(mktemp -d /build/artifacts/local-XXXXXXXX)"
# Compare actual source bytes. Give changed files a fresh timestamp on Linux
# so an older checkout cannot leave a newer but stale object in the server.
# Keep replaced files with this run inside the disposable build volume.
rsync -a --checksum --no-times --no-owner --no-group --delete --backup --backup-dir="$build/previous" \
    --exclude='*.csproj.props' --exclude=Content/ --exclude=Intermediate/ --exclude=Saved/ \
    --exclude=Binaries/ --exclude=DerivedDataCache/ --exclude=__pycache__/ \
    --exclude='Build/Scripts/obj/' --exclude='Build/Scripts/uatobj/' \
    /source/{Source,Plugins,Config,Build,Platforms,Tools,Rylra.uproject} ./
# Use only the isolated engine volume. A failed stat can modify its output
# under x86 translation and make a missing save look like a damaged one.
fix="$PWD/Tools/Rylra/Linux/ue-5.9-unix-file-size.patch"
if ! git -C /build/engine apply --reverse --check "$fix" 2>/dev/null; then
    git -C /build/engine apply --check "$fix"
    cp /build/engine/Engine/Source/Runtime/Core/Private/Unix/UnixPlatformFile.cpp "$build/UnixPlatformFile.cpp.original"
    git -C /build/engine apply "$fix"
fi
bash Tools/Rylra/package_linux_server.sh "$build/packaged"
rsync -a --no-owner --no-group --safe-links "$build/packaged/LinuxServer" /export/
BUILD

python3 -B - "$stage/LinuxServer" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, "Tools/Rylra")
from host_camp import linux_executable
print("Copied", linux_executable(Path(sys.argv[1])))
PY
mv "$stage/LinuxServer" "$out/"
printf 'Local package is ready at %s/LinuxServer\n' "$out"
