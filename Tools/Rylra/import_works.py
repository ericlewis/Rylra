"""Unreal commandlet. Build the ten custom industrial kit pieces as native assets."""
import json
from pathlib import Path
import unreal as ue
root=Path(ue.Paths.project_dir()).resolve()
report={}
lib=ue.EditorAssetLibrary
for src in sorted((root/'Saved/ScanSources/Works').glob('*.gltf')):
    dest='/Game/Rylra/Works/'+src.stem
    if not lib.does_directory_exist(dest):
        task=ue.AssetImportTask()
        task.filename=str(src)
        task.destination_path=dest
        task.automated=True
        task.save=True
        ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths=[p for p in lib.list_assets(dest,True,False) if '/StaticMeshes/' in p]
    assert len(paths)==1,paths
    obj=lib.load_asset(paths[0])
    box=obj.get_bounding_box()
    report[src.stem]=dict(path=obj.get_path_name(),dims=str(box.max-box.min),min=str(box.min))
    ue.log('Rylra kit ' + str(report[src.stem]))
(root/'Saved/Works.json').write_text(json.dumps(report,indent=2))
