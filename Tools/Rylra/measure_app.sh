#!/bin/bash
# Use UE 5.9's native timing capture. A fixed simulation step would invalidate this run.
set -euo pipefail
cd "$(dirname "$0")/../.."
bundle="${1:-$PWD/Rylra.app}"
scene="${2:-}"
slot="Rylra_Automation_Render_$(uuidgen | tr -d -)"
logdir="$PWD/Saved/Checks/$slot"
saved="$HOME/Library/Containers/local.rylra.saltreach/Data/Library/Application Support/Epic/Rylra/Saved"
mkdir -p "$logdir"
echo "$logdir"
if [[ -n "$scene" ]]; then
  # Only duplicate a fixture from an isolated destruction check. Never replay
  # the player's own world in the performance harness.
  source_path="$(cd "$(dirname "$scene")" && pwd -P)"
  [[ "$source_path" == "$PWD"/Saved/Checks/Rylra_Automation_* ]]
  [[ "$(basename "$scene")" =~ ^(control|armed)\.sav$ ]]
  [[ -f "$scene" && ! -L "$scene" && ! -e "$saved/SaveGames/$slot.sav" ]]
  mkdir -p "$saved/SaveGames"
  cp -nc "$scene" "$saved/SaveGames/$slot.sav"
fi
exe="$bundle/Contents/MacOS/$(plutil -extract CFBundleExecutable raw "$bundle/Contents/Info.plist")"
"$exe" -NoSplash -NoAudioOutput -unattended -NoWrite -stdout -FullStdOutLogOutput \
  "-ExecCmds=r.DynamicGlobalIlluminationMethod,r.Lumen.DiffuseIndirect.Allow,r.ReflectionMethod,r.Lumen.Reflections.Allow,r.Lumen.HardwareRayTracing,r.RayTracing,r.Nanite,r.Shadow.Virtual.Enable,r.AntiAliasingMethod,r.Streaming.PoolSize" \
  "-OutlandsSaveSlot=$slot" "-AgentCapture=$slot" -AgentCaptureFrames=330 -AgentPerf=20 -AgentCaptureExit \
  >"$logdir/perf.log" 2>&1
python3 - "$saved/Agent/$slot.perf.json" "$logdir" "$scene" "$saved/SaveGames/$slot.sav" <<'PY'
import json,sys,re
from pathlib import Path
sample,folder = map(Path,sys.argv[1:3])
meta = json.loads(sample.read_text())
ctx = meta["context"]
log = (folder/"perf.log").read_text(errors="replace")
for fault in (": Error:", "Fatal error:", "Ensure condition failed", "missing usage flag", "Failed to compile Material"):
    if fault in log:
        raise RuntimeError(fault+" in "+str(folder/"perf.log"))
assert meta["seconds"] >= 19.9 and meta["frames"] > 0
assert ctx["feature_level"] == "SM6" and ctx["rhi"] == "Metal"
assert ctx["map"] == "L_MeadowReach" and ctx["game_mode"] == "OutlandsGameMode"
# The pre-sample still is taken with time dilation before normal control, so only
# the timing report and its render settings are exported.
ctx.pop("png",None)
meta["hardware"] = next(x.split("OS: ",1)[1] for x in log.splitlines() if "LogInit: OS: " in x and "GPU:" in x)
ctx["renderer_queries"] = dict(re.findall(r'\b(r\.[A-Za-z.0-9]+)\s*=\s*"?([.\d-]+)"?\s+LastSetBy:',log))
ctx["renderer_reports_ray_tracing"] = "LogRendererCore: Ray tracing is enabled." in log
ctx["renderer_reports_ray_tracing_shaders"] = "LogRendererCore: Ray tracing shaders are enabled." in log
meta["average_fps"] = round(meta["frames"]/meta["seconds"],2)
condition="intake"
if sys.argv[3]:
    scene,post = map(Path,sys.argv[3:])
    condition=scene.stem
    assert 'Restored '+folder.name in log and 'Saved '+folder.name in log
    # The version 2 environment map stores a terminated piece key followed
    # by a float. Zero health is the persistent evidence of a broken panel.
    broken=b'Mill_5_N_Skirt\0'+b'\0'*4
    before,after=scene.read_bytes(),post.read_bytes()
    assert before.startswith(b'GVAS') and after.startswith(b'GVAS') and broken not in before
    assert (broken in after)==(condition=='armed'), 'Unexpected pump hall state after the sample'
    meta['panel_zero_after_run']=broken in after
meta['condition']=condition
(folder/(condition+".json")).write_text(json.dumps(meta,indent=2)+"\n")
print(ctx["back_buffer"],meta["frames"],"frames",meta["average_fps"],"fps",meta["frame_ms"],"ms")
PY
