#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
out=../../../Saved/Distribution/Store
mkdir -p "$out"
# Inline the shared scene so librsvg resolves the nested tree and gradient references.
awk '
    FNR == NR {
        if (/<defs>/) defs=1
        if (/<\/defs>/) defs=0
        if (defs && !/<defs>|<filter id="paper"/) resources=resources $0 ORS
        if (/<g id="intake">/) scene=1
        if (/<g fill="#fff0d1" font-family=/) scene=0
        if (scene) landscape=landscape $0 ORS
        next
    }
    /<defs>/ {print; printf "%s%s",resources,landscape; next}
    {sub("cover.svg#intake","#intake"); print}
' cover.svg banner.svg > "$out/banner-inline.svg"
rsvg-convert cover.svg -o "$out/cover.png"
rsvg-convert "$out/banner-inline.svg" -o "$out/banner.png"
