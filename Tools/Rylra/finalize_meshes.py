"""Retain translucency for glass and fabric on meshes where Nanite cannot render those sections."""
from pathlib import Path
import unreal as u
import json
base=Path(u.Paths.project_dir()).resolve()
meshes=json.loads((base/'Saved/Scans.json').read_text())
editor=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
assert editor
for key in ['compost_bags','portable_generator','flood_lights','street_lamp_02','wild_rooibos_bush']:
    for entry in meshes[key]:
        mesh=u.load_asset(entry['path'])
        settings=editor.get_nanite_settings(mesh)
        if not settings.enabled:continue
        settings.enabled=False
        editor.set_nanite_settings(mesh,settings,True)
        u.EditorAssetLibrary.save_loaded_asset(mesh,False)
        assert not editor.get_nanite_settings(mesh).enabled
        u.log('Rylra saved conventional mesh: '+mesh.get_name())
