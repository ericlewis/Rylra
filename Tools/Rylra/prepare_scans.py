"""Bake mechanical assemblies and bound the triangle counts of high-density scans."""
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "Saved/ScanSources"
# Keep kit parts and plant variants individually placeable.
KITS = {"modular_chainlink_fence", "modular_electric_cables", "modular_industrial_pipes_01",
        "grass_medium_01", "nettle_plant", "shrub_02", "dry_branches_medium_01", "ladder_sectioned_01"}
PINES = {"pine_tree_01": 1, "pine_sapling_medium": 2}
TARGETS = {"pine_tree_01": .065, "pine_sapling_medium": .08, "coastal_cliff_02": .28,
           "coast_rocks_05": .24, "coast_land_rocks_03": .2}

def select_tree(src, index):
    # Split the reference forest into single trees before simplification. A full
    # multi-tree job overflows the memory limit of the WebAssembly authoring tool.
    gltf = json.loads(src.read_bytes())
    tree = gltf["meshes"][index]
    gltf["scenes"] = [{"nodes":[0]}]
    gltf["scene"] = 0
    gltf["nodes"] = [{"mesh":0,"name":src.parent.name}]
    gltf["meshes"] = [tree]
    accessors, views = [], []
    blob = src.with_name("tree.bin")
    with src.with_name(gltf["buffers"][0]["uri"]).open('rb') as source, blob.open('wb') as dest:
        def copy_access(i):
            a = gltf["accessors"][i].copy()
            view = gltf["bufferViews"][a["bufferView"]].copy()
            source.seek(view.get("byteOffset", 0))
            dest.write(b'\0' * (-dest.tell() % 4))
            view["byteOffset"] = dest.tell()
            dest.write(source.read(view["byteLength"]))
            a["bufferView"] = len(views)
            views.append(view)
            accessors.append(a)
            return len(accessors)-1
        for prim in tree["primitives"]:
            prim["attributes"] = {k:copy_access(i) for k, i in prim["attributes"].items()}
            prim["indices"] = copy_access(prim["indices"])
    gltf["accessors"], gltf["bufferViews"] = accessors, views
    gltf["buffers"] = [{"uri":blob.name, "byteLength":blob.stat().st_size}]
    path = src.with_name("tree.gltf")
    path.write_text(json.dumps(gltf))
    return path

def prepare(asset):
    folder = SOURCE / asset
    src = next(folder.glob(asset + "_?k.gltf"))
    out = folder / ("SM_" + asset + ".gltf")
    if out.exists():
        data = json.loads(out.read_bytes())
        assert all((folder/b["uri"]).stat().st_size == b["byteLength"] for b in data["buffers"]), asset
        assert all((folder/t["uri"]).is_file() for t in data.get("images", [])), asset
        if all(mesh.get("name","").startswith("SM_"+asset) for mesh in data["meshes"]):
            return
        name_meshes(asset, out, data)
        return
    if asset in PINES:
        src = select_tree(src, PINES[asset])
    args = ["npx","--yes","gltfpack@1.3.0","-i", str(src),"-o", str(out),"-noq","-km","-tr"]
    if asset in KITS:
        args += ["-kn"]
    if asset in TARGETS:
        args += ["-si", str(TARGETS[asset]), "-sp", "-se", "0.008"]
    print("Preparing",asset,flush=True)
    subprocess.run(args,check=True)
    name_meshes(asset, out, json.loads(out.read_bytes()))

def name_meshes(asset,out,data):
    # Import the static wheel rim in its neutral shape, without the optional deformation.
    if asset == "rusted_wheel_rim_01":
        for mesh in data["meshes"]:
            mesh.pop("weights", None)
            mesh.pop("extras", None)
            for prim in mesh["primitives"]:
                prim.pop("targets", None)
    for i, mesh in enumerate(data["meshes"]):
        mesh["name"] = "SM_" + asset + ("_%02d"%i if len(data["meshes"]) > 1 else "")
    for node in data["nodes"]:
        if "mesh" in node:
            node["name"] = data["meshes"][node["mesh"]]["name"]
    out.write_text(json.dumps(data))
    print(asset,len(data["meshes"]),sum(data["accessors"][p["indices"]]["count"]//3 for m in data["meshes"] for p in m["primitives"]),flush=True)

if __name__ == "__main__":
    for name in sorted(json.loads(Path(__file__).with_name("scans.json").read_text()),key=lambda n: n in PINES):
        prepare(name)
