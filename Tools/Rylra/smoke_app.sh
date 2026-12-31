#!/bin/bash
# Both launches use one fresh validation slot. Evidence comes from the packaged binary.
set -euo pipefail
cd "$(dirname "$0")/../.."
bundle="${1:-$PWD/Saved/MacPreview/Rylra.app}"
exe="$bundle/Contents/MacOS/$(plutil -extract CFBundleExecutable raw "$bundle/Contents/Info.plist")"
test -x "$exe"
codesign --verify --deep --strict --verbose=1 "$bundle"
file "$exe"
slot="Rylra_Automation_package_$(uuidgen | tr -d -)"
dir="$PWD/Saved/Checks/$slot"
mkdir -p "$dir"
echo "$dir"
for pass in fresh reload; do
  "$exe" -NoSplash -unattended -NoWrite "-OutlandsSaveSlot=$slot" \
    -stdout -FullStdOutLogOutput -NoAudioOutput -benchmark -benchmarkseconds=35 -fps=30 > "$dir/$pass.log" 2>&1
  python3 - "$dir/$pass.log" "$slot" "$pass" <<'PY'
import sys,re,json
from pathlib import Path
path,slot,kind=Path(sys.argv[1]),sys.argv[2],sys.argv[3]
log=path.read_text(errors='replace')
flags=[': Error:', 'Fatal error:', 'Ensure condition failed', 'missing usage flag', 'Failed to find object',
       'clothed MetaHuman assembly failed','gesture clips missing','Invalid material [','Failed to compile Material',
       'Flagging SoundWave','Failed to load package']
problems=[line[:350] for line in log.splitlines() if any(e in line for e in flags)]
people=sorted(set(re.findall(r'\[Outlands NPC\] (\w+) ready:',log)))
status={'traders':people, 'slot':slot, 'run':kind, 'sky':'[Outlands sky] director ready' in log,
        'station':'/Game/Rylra/Maps/L_MeadowReach' in log,
        'forest':'[Meadow] 33 harvestable forest mesh groups' in log,
        'soldier':'[Rylra] Uniform SK_SOF_A_ue5 follows' in log,
        'rifle':'[Rylra] SK_m4a1 visual on' in log,
        'saved':('Saved '+slot) in log, 'restored':('Restored '+slot) in log,
        'errors':problems, 'gpu':next((line[:190] for line in log.splitlines() if 'GPU: Apple' in line),'')}
required=['saved','sky','station','forest','soldier','rifle']
status['pass']=people==['Mara','Rook','Vale'] and all(status[k] for k in required) and status['restored']==(kind=='reload') and not problems
path.with_suffix('.json').write_text(json.dumps(status,indent=2))
print(kind, 'pass' if status['pass'] else 'failed', people, 'errors', len(problems), *problems[:4],sep='\n')
if not status['pass']:print('Missing runtime signals', [k for k in required if not status[k]])
raise SystemExit(0 if status['pass'] else 1)
PY
done
