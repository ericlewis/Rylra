#!/bin/bash
# Build the editor and test the survival game in a fresh Play in Editor world.
set -eu
cd "$(dirname "$0")/../.."
ue="/Users/Shared/Epic Games/UE_5.9/Engine"
project="$PWD/Rylra.uproject"
slot="Rylra_Automation_$(uuidgen | tr -d -)"
# The tests read the local viewport and have no use for a streaming server.
extra=("-ExecCmds=PixelStreaming2.Editor.AutoStreamPIE 0"
       "-ini:Engine:[/Script/RemoteSession.RemoteSessionSettings]:bAutoHostWithPIE=False"
       "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False")
case "${1:-test}" in
  test) script=test_field ;;
  destruction) script=test_destruction; extra+=(-UseFixedTimeStep -fps=30 -DeterministicAudio) ;;
  review) script=review ;;
  route|film|highlights)
    script=first_day
    extra+=(-UseFixedTimeStep -fps=30 -DeterministicAudio)
    if [[ "$1" == film ]]; then extra+=(-RylraFilm); fi
    if [[ "$1" == highlights ]]; then script=capture_play; fi
    ;;
  *) echo 'Usage: Tools/Rylra/verify.sh [test|destruction|review|route|film|highlights]' >&2; exit 2 ;;
esac
mkdir -p Saved/Logs
"$ue/Build/BatchFiles/Mac/Build.sh" RylraEditor Mac Development -Project="$project" -WaitMutex -UBADisableRemote
"$ue/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$project" \
  "-ExecutePythonScript=$PWD/Tools/Rylra/$script.py" -EnablePlugins=PythonScriptPlugin \
  "-OutlandsSaveSlot=$slot" -unattended -nop4 -nosplash -NoLiveCoding -sm6 -NoAudioOutput \
  -NoWrite -NoTrace -NoTraceServer -NoUDPTransport -NoMessaging -NoRemoteSession \
  "-abslog=$PWD/Saved/Logs/$slot.log" "${extra[@]}"
python3 - "$slot" "$script" <<'PY'
import json,sys
from pathlib import Path
slot,script=sys.argv[1:]
report={"test_field": Path("Saved",slot+".json"),
        "test_destruction": Path("Saved/Checks",slot,"destruction.json"),
        "review": Path("Saved/Review",slot,"report.json"),
        "capture_play": Path("Saved/Reels",slot,"result.json"),
        "first_day": Path("Saved/Checks",slot,"route.json")}[script]
r=json.loads(report.read_text())
print(report.resolve())
if (r.get("error") or (script in ("first_day","test_field","test_destruction") and r.get("status")!="pass")
    or (script=="review" and not r.get("shots")) or (script=="capture_play" and not r.get("frames"))):
    raise SystemExit(r.get("error") or "Incomplete run")
log=Path("Saved/Logs",slot+".log").read_text(errors="replace")
if any(s in log for s in ["PIE: Error:", "LogPython: Error:", "Fatal error:", "Ensure condition failed:", "Flagging SoundWave", "Failed to compile Material", "missing usage flag", "Failed to find object"]):
    raise SystemExit('Unreal reported runtime errors. Check Saved/Logs/'+slot+'.log')
print("PASS",r.get("frames") or len(r.get("checks",r.get("shots",r.get("stops",[])))))
PY
if [[ "${1:-test}" == film || "${1:-test}" == highlights ]]; then
  movie=first-day
  if [[ "$1" == highlights ]]; then movie=highlights; fi
  mkdir -p "Saved/Checks/$slot"
  python3 Tools/Rylra/encode_reel.py "Saved/Reels/$slot" "Saved/Checks/$slot/$movie.mp4"
fi
