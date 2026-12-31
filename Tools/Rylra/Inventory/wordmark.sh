#!/bin/bash
# Generate both packed UI masks from the same vector lettering.
set -euo pipefail
cd "$(dirname "$0")"
styles="$(mktemp -d)"
trap 'rm -f "$styles/compact.css" "$styles/large.css" && rmdir "$styles"' EXIT

# The compact shader uses alpha for the type and green/blue for its glow.
cat >"$styles/compact.css" <<'CSS'
#ground { opacity: 0 !important; }
#glow { fill: #008dc8; opacity: .15 !important; }
#edge-light { fill: #00dddd; opacity: .25 !important; }
#letters { fill: #bcffff !important; }
#reach { stroke: #bcffff !important; }
CSS
# The full-size material samples blue for the crisp type, red for a softer
# edge and green for the backing. The texture is opaque and sampled linearly.
cat >"$styles/large.css" <<'CSS'
#ground { fill: black !important; }
#glow { fill: #00e600; opacity: 1 !important; }
#edge-light { fill: #c6ff00; opacity: .8 !important; }
#letters { fill: white !important; }
#reach { stroke: white !important; }
CSS
rsvg-convert --width 1024 --stylesheet "$styles/compact.css" Wordmark.svg -o T_UI_SaltLogo.png
rsvg-convert --width 2048 --stylesheet "$styles/large.css" Wordmark.svg -o T_UI_SaltLogo_2K.png
