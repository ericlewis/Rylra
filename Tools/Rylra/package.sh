#!/bin/bash
# Build a local arm64 Mac development app under Saved/MacPreview.
set -eu
cd "$(dirname "$0")/../.."
project="$PWD/Rylra.uproject"
ue="/Users/Shared/Epic Games/UE_5.9/Engine"
"$ue/Build/BatchFiles/Mac/Build.sh" RylraEditor Mac Development -Project="$project" -WaitMutex
"$ue/Build/BatchFiles/Mac/Build.sh" Rylra Mac Development -Project="$project" -WaitMutex -Architecture=arm64
"$ue/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$project" -noP4 -unattended -utf8output \
   -target=Rylra -platform=Mac -architecture=arm64 -clientconfig=Development \
   -map=/Game/Rylra/Maps/L_MeadowReach -skipbuildeditor -cook -AdditionalCookerOptions="-NoAssetRegistryCache" \
   -stage -pak -package \
   -archive -archivedirectory="$PWD/Saved/MacPreview"
