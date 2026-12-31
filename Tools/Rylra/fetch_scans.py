"""Fetch the CC0 models for the salt works. Raw downloads stay outside Content."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib
import json
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "Saved" / "ScanSources"
LOCK = Path(__file__).with_name("scans.json")
MODELS = """
barrel_stove portable_generator medical_box metal_toolbox metal_tool_chest
wooden_bucket_01 planter_box_01 vintage_radio_transceiver power_box_01
industrial_pastic_container plastic_bottle_gallon stone_fire_pit
overhead_crane modular_industrial_pipes_01 modular_chainlink_fence modular_electric_cables
flood_lights street_lamp_02 utility_box_01 ladder_sectioned_01 industrial_caged_sconce
barrel_03 rollershutter_door rusted_wheel_rim_01 hand_truck industrial_storage_cart
coastal_cliff_02 coast_land_rocks_03 coast_rocks_05
pine_tree_01 pine_sapling_medium dead_tree_trunk_02 grass_medium_01 shrub_02
nettle_plant tree_stump_01 dry_branches_medium_01
wooden_axe_02 wooden_axe_03 picke_dirty_01 garden_gloves_01 wooden_crate_01 sand_rocks_small_01
coast_line_01 rock_moss_set_01 wild_rooibos_bush pine_roots tree_stump_02 modular_fire_escape
wooden_barrels_01 compost_bags rusted_spade_01
""".split()

def fetch(url):
    if not url.startswith(("https://api.polyhaven.com/", "https://dl.polyhaven.org/")):
        raise ValueError(url)
    return subprocess.check_output(["curl", "--fail", "--silent", "--show-error", "--retry", "3",
                                    "--max-time", "120", "--user-agent", "Rylra/0.1 (Unreal asset setup)", url])

def describe(name):
    catalog = json.loads(fetch("https://api.polyhaven.com/files/" + name))
    formats = catalog["gltf"]
    resolution = "4k" if name in {"coastal_cliff_02","pine_tree_01","overhead_crane","barrel_stove"} else "2k"
    if resolution not in formats:
        resolution = next(k for k in ("2k", "1k", "4k") if k in formats)
    gltf = formats[resolution]["gltf"]
    files = gltf.pop("include")
    if name in {"pine_tree_01", "pine_sapling_medium", "grass_medium_01", "shrub_02", "nettle_plant", "modular_chainlink_fence"}:
        key = "wire_alpha" if name == "modular_chainlink_fence" else "twig_alpha" if name.startswith("pine_") else "Alpha"
        mask = catalog[key][resolution]["png"]
        files[mask["url"].split("/")[-1]] = mask
    files[gltf["url"].split("/")[-1]] = gltf
    return {"source": "https://polyhaven.com/a/" + name, "files": files}

def acquire(entry):
    name, relative, meta = entry
    dest = (RAW / name / relative).resolve()
    if not dest.is_relative_to(RAW / name):
        raise ValueError(relative)
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and hashlib.md5(dest.read_bytes()).hexdigest() == meta["md5"]:
        return
    data = fetch(meta["url"])
    if len(data) != meta["size"] or hashlib.md5(data).hexdigest() != meta["md5"]:
        raise ValueError("Source checksum mismatch: " + relative)
    dest.write_bytes(data)

if __name__ == '__main__':
    with ThreadPoolExecutor(4) as pool:
        if LOCK.exists() and "--refresh" not in sys.argv:
            assets = json.loads(LOCK.read_text())
        else:
            assets = dict(zip(MODELS, pool.map(describe, MODELS)))
            LOCK.write_text(json.dumps(assets, indent=2, sort_keys=True) + "\n")
        selected = [a for a in sys.argv[1:] if a != "--refresh"] or list(assets)
        files = [(name, path, meta) for name in selected for path, meta in assets[name]['files'].items()]
        print(f'{len(selected)} models, {len(files)} files, {sum(e[2]["size"] for e in files)/1e6:.0f} MB', flush=True)
        list(pool.map(acquire, files))
        print("All source checksums verified.")
