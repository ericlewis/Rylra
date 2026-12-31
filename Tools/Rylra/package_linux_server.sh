#!/usr/bin/env bash
# Build and cook the dedicated target with the Linux engine toolchain.
set -euo pipefail
cd "$(dirname "$0")/../.."
project="$PWD/Rylra.uproject"
engine="${UE_ROOT:?Set UE_ROOT to the Unreal Engine 5.9 source checkout}/Engine"
build="$engine/Build/BatchFiles/Linux/Build.sh"
uat="$engine/Build/BatchFiles/RunUAT.sh"
jobs="${RYLRA_BUILD_JOBS:-8}"
destination="${1:-$PWD/Saved/LinuxCamp/Builds/$(date -u +%Y%m%d-%H%M%S)}"

if [[ "$(uname -sm)" != 'Linux x86_64' || "$EUID" == 0 ]]; then
    echo 'Use a non-root x86-64 Linux environment.' >&2
    exit 1
fi
if [[ ! -f "$build" || ! -f "$uat" || ! -f "$engine/Build/Build.version" || ! -f "$engine/Build/BatchFiles/BuildUBT.sh" ]]; then
    echo 'UE_ROOT is missing the Linux Unreal build tools.' >&2
    exit 1
fi
if [[ ! "$jobs" =~ ^[1-9][0-9]*$ ]]; then
    echo 'RYLRA_BUILD_JOBS must be a positive integer.' >&2
    exit 1
fi
python3 - "$engine/Build/Build.version" <<'PY'
import json, sys
from pathlib import Path
v = json.loads(Path(sys.argv[1]).read_text())
if (v["MajorVersion"], v["MinorVersion"], v["PatchVersion"]) != (5, 9, 0):
    sys.exit("Use UE 5.9.0 to match the Mac client.")
if (v["CompatibleChangelist"] or v["Changelist"]) != 61469031:
    sys.exit("Check the source release and its build stamp. The Mac client uses network changelist 61469031.")
PY
if [[ -e "$destination" || -L "$destination" ]]; then
    echo 'Choose a fresh output directory to keep older builds intact.' >&2
    exit 1
fi

mkdir -p "$(dirname "$destination")"
mkdir "$destination"
destination="$(cd "$destination" && pwd)"
args=(-WaitMutex -NoDebugInfo -NoUBA "-MaxParallelActions=$jobs")
bash "$engine/Build/BatchFiles/BuildUBT.sh" minimal
bash "$build" RylraServer Linux Shipping -Project="$project" "${args[@]}"
bash "$build" ShaderCompileWorker Linux Development "${args[@]}"
bash "$build" UnrealPak Linux Development "${args[@]}"
bash "$build" RylraEditor Linux Development -Project="$project" "${args[@]}"
bash "$uat" BuildCookRun -project="$project" -nop4 -unattended -utf8output \
    -target=RylraServer -server -noclient -serverplatform=Linux -serverconfig=Shipping \
    -skipbuildeditor -cook -map=/Game/Rylra/Maps/L_MeadowReach -nullrhi -AdditionalCookerOptions="-NoAssetRegistryCache" \
    -stage -pak -iostore -nodebuginfo -stagingdirectory="$destination"
stage="$destination/LinuxServer"
python3 -B - "$stage" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, 'Tools/Rylra')
from host_camp import linux_executable
stage = Path(sys.argv[1])
exe = linux_executable(stage)
for p in stage.rglob('*'):
    if p.suffix.lower() in {'.access', '.ready', '.invite', '.sav', '.log', '.umap', '.uasset', '.h', '.cpp', '.key', '.p12'}:
        sys.exit(f"Unexpected file in server stage: {p.relative_to(stage)}")
print("Verified server executable and cooked containers", exe)
PY
printf 'Linux server package: %s\n' "$stage"
