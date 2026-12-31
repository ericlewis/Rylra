#!/bin/zsh
set -eu
cd -- "${0:A:h}"
editor="/Users/Shared/Epic Games/UE_5.9/Engine/Binaries/Mac/UnrealEditor.app"
open -n "$editor" --args "$PWD/Rylra.uproject" -game -sm6 -windowed -ResX=1920 -ResY=1080 -NoSplash
