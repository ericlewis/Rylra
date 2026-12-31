"""Unreal Python. Import the prepared PBR assets once and report real mesh bounds."""
import json
from pathlib import Path
import unreal as u

root = Path(u.Paths.project_dir()).resolve()
tools = u.AssetToolsHelpers.get_asset_tools()
lib = u.EditorAssetLibrary
catalog = {}
report = root / "Saved/Scans.json"
assets = json.loads((root / "Tools/Rylra/scans.json").read_text())

def ingest(source, dest):
    task = u.AssetImportTask()
    task.filename, task.destination_path = str(source), dest
    task.automated, task.save, task.replace_existing = True, True, False
    tools.import_asset_tasks([task])
    return list(task.get_objects())

def vec(v):
    return [round(getattr(v,c), 3) for c in "xyz"]

for name in sorted(assets):
    base = root / "Saved/ScanSources" / name
    source = base / ("SM_" + name + ".gltf")
    if not source.is_file():
        u.log_warning("Unprepared scan " + name)
        continue
    dest = "/Game/Rylra/Scans/" + name
    if not lib.does_directory_exist(dest):
        ingest(source, dest)
    if list(base.glob("*alpha*.png")) and not lib.does_directory_exist(dest + "/Mask"):
        ingest(next(base.glob("*alpha*.png")), dest + "/Mask")
    meshes = []
    for path in lib.list_assets(dest, recursive=True, include_folder=False):
        obj = u.load_asset(path)
        if not isinstance(obj, u.StaticMesh):
            continue
        bounds = obj.get_bounding_box()
        slots = [str(m.get_editor_property('material_slot_name')) for m in obj.get_editor_property('static_materials')]
        meshes.append(dict(path=obj.get_path_name(), size=vec(bounds.max - bounds.min), low=vec(bounds.min), slots=slots))
    if not meshes:
        raise RuntimeError("Missing mesh for " + name)
    catalog[name] = sorted(meshes, key=lambda m:m["path"])
    u.log("Rylra imported %s (%d meshes)" % (name, len(meshes)))
    report.write_text(json.dumps(catalog, indent=1))
u.log("Rylra imported %d sets" % len(catalog))
