"""Report the real level geometry, spawn, interactable sites and placed artwork."""
import collections
import json
from pathlib import Path
import unreal as ue

root = Path(ue.Paths.project_dir()).resolve()
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
assert level.load_level('/Game/Outlands/Maps/L_CoastalSurvival')
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem).get_all_level_actors()
def vec(v):
    return [round(v.x,1), round(v.y,1), round(v.z,1)]
rows = []
for a in actors:
    rot = a.get_actor_rotation()
    pos = a.get_actor_location()
    center, ext = a.get_actor_bounds(False)
    comp = a.get_component_by_class(ue.StaticMeshComponent)
    rows.append(dict(name=a.get_name(),label=a.get_actor_label(),kind=a.get_class().get_name(),
                     pos=vec(pos),rot=[round(rot.pitch,2),round(rot.yaw,2),round(rot.roll,2)],
                     size=vec(ext * 2.0), center=vec(center),
                     mesh=comp.static_mesh.get_path_name() if comp and comp.static_mesh else None))
path = root/'Saved'/'WorldSurvey.json'
path.write_text(json.dumps(rows, indent=1))
ue.log('Survey: ' + str(collections.Counter(r['kind'] for r in rows).most_common(25)))
assert any('PlayerStart' in r['kind'] for r in rows)
assert len([r for r in rows if r['kind']=='OutlandsResourceSite']) > 20
