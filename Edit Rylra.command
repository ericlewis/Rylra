#!/bin/zsh
set -eu
cd -- "${0:A:h}"
editor="/Users/Shared/Epic Games/UE_5.9/Engine/Binaries/Mac/UnrealEditor.app"
open -n "$editor" --args "$PWD/Rylra.uproject" -sm6
