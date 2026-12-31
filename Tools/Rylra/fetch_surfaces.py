"""Source the industrial kit's CC0 PBR maps with pinned checksums."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json
from fetch_scans import fetch, acquire

SETS = ['green_metal_rust','blue_metal_plate','worn_corrugated_iron','rusty_painted_metal','metal_plate_02',
        'rough_concrete','weathered_peeling_timber','gravel_concrete_03','asphalt_02','rust_coarse_01']
manifest=Path(__file__).with_name('surfaces.json')
def describe(name):
    data=json.loads(fetch('https://api.polyhaven.com/files/'+name))
    out={}
    for k in ['Diffuse','arm','nor_gl']:
        textures=data[k]['2k']
        item=textures.get('jpg') or textures['png']
        out[k]=item
    return out
if __name__=='__main__':
    with ThreadPoolExecutor(4) as pool:
        if not manifest.exists():
            assets=dict(zip(SETS,pool.map(describe,SETS)))
            manifest.write_text(json.dumps(assets,indent=2)+'\n')
        assets=json.loads(manifest.read_text())
        files=[('Works',m['url'].split('/')[-1],m) for v in assets.values() for m in v.values()]
        list(pool.map(acquire,files))
        print(len(files),'verified texture files')
