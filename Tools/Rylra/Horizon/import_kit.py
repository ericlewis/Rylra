"""Import local glTF content only, leaving existing Fab assets and their paths unchanged."""
from pathlib import Path
import json
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
assert (root/'Rylra.uproject').is_file()
out=root/'Saved/Horizon'
dest='/Game/Rylra/Horizon'
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
def ingest(source,folder):
    task=u.AssetImportTask()
    task.filename=str(source)
    task.destination_path=dest+'/'+folder
    task.automated=True
    task.save=True
    tools.import_asset_tasks([task])
    assert task.imported_object_paths,source

if not lib.does_asset_exist(dest+'/Textures/T_Horizon'):
    ingest(out/'T_Horizon.png','Textures')
report={}
for source in sorted((out/'Geometry').glob('SM_*.gltf')):
    name=source.stem
    path=dest+'/Kit/'+name+'/StaticMeshes/'+name
    if not lib.does_asset_exist(path):
        ingest(source,'Kit')
    obj=lib.load_asset(path)
    assert isinstance(obj,u.StaticMesh),path
    box=obj.get_bounding_box()
    dims=box.max-box.min
    slots=[str(e.get_editor_property('material_slot_name')) for e in obj.get_editor_property('static_materials')]
    report[name]=dict(path=obj.get_path_name(),size=[round(z,2) for z in (dims.x,dims.y,dims.z)],slots=slots)
    assert {e['name'] for e in json.loads(source.read_text())['materials']}==set(slots),(name,slots)
    u.log('Arc imported '+name)
(out/'kit.json').write_text(json.dumps(report,indent=2))
u.log('Arc imported '+str(len(report))+' models')
