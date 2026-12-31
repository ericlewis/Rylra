"""Enable instanced timber batches in this project. Fab's library sources stay untouched."""
from pathlib import Path
import unreal as u
root=Path(u.Paths.project_dir()).resolve()
assert (root/'Rylra.uproject').is_file()
lib=u.EditorAssetLibrary
graph=u.MaterialEditingLibrary
for name in ('M_WoodTrim_01','M_Wood_Planks'):
    m=lib.load_asset('/Game/ModularWoodenBuildings/Materials/'+name)
    assert isinstance(m,u.Material)
    graph.set_base_material_usage(m,u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    graph.recompile_material(m)
    assert lib.save_loaded_asset(m,False)
    u.log('Arc use in instanced timber '+name)
m=lib.load_asset('/Game/Rylra/Works/Fractures/M_EnamelSigns')
if not m.get_editor_property('two_sided'):
    m.set_editor_property('two_sided',True)
    graph.recompile_material(m)
    assert lib.save_loaded_asset(m,False)
