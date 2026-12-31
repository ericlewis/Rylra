#!/bin/bash
# Local candidate only. Keep the Development stage separate, and never publish from the build script.
set -euo pipefail
cd "$(dirname "$0")/../.."
engine="/Users/Shared/Epic Games/UE_5.9/Engine"
project="$PWD/Rylra.uproject"
stage="$PWD/Saved/ShippingStage"
"$engine/Build/BatchFiles/Mac/Build.sh" RylraEditor Mac Development -Project="$project" -WaitMutex -MaxParallelActions=8
"$engine/Build/BatchFiles/Mac/Build.sh" Rylra Mac Shipping -Project="$project" -WaitMutex -Architecture=arm64 -MaxParallelActions=8
"$engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$project" -noP4 -unattended -utf8output \
  -target=Rylra -platform=Mac -architecture=arm64 -clientconfig=Shipping -skipbuildeditor \
  -map=/Game/Rylra/Maps/L_MeadowReach -cook -AdditionalCookerOptions="-NoAssetRegistryCache" \
  -stage -pak -package -stagingdirectory="$stage"
python3 Tools/Rylra/stage_playtest.py "${1:-review-$(date -u +%Y%m%d-%H%M%S)}" --archive
