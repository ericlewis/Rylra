"""Author a local rain volume and crossed flame ribbons with individual phase coordinates."""
import json
import math
from pathlib import Path
import random
import struct

root=Path(__file__).resolve().parents[2]/'Saved'/'Weather'
root.mkdir(exist_ok=True)
rng=random.Random(3601)

def write(name, pos, uv):
    blob=bytearray()
    views=[]
    accessors=[]
    def stream(entries,dim):
        offset=len(blob)
        for v in entries:blob.extend(struct.pack('<I',v) if dim==1 else struct.pack('<'+'f'*dim,*v))
        views.append(dict(buffer=0,byteOffset=offset,byteLength=len(blob)-offset,target=34963 if dim==1 else 34962))
        acc=dict(bufferView=len(views)-1,componentType=5125 if dim==1 else 5126,count=len(entries),type='SCALAR' if dim==1 else 'VEC'+str(dim))
        if dim==3:acc.update(min=list(map(min,zip(*entries))),max=list(map(max,zip(*entries))))
        accessors.append(acc)
        return len(accessors)-1
    idx=[n+i for n in range(0,len(pos),4) for i in (0,1,2,0,2,3)]
    prim=dict(attributes=dict(POSITION=stream(pos,3),TEXCOORD_0=stream(uv,2)),indices=stream(idx,1))
    data=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(name=name,mesh=0)],
              meshes=[dict(name=name,primitives=[prim])],buffers=[dict(uri=name+'.bin',byteLength=len(blob))],bufferViews=views,accessors=accessors)
    (root/(name+'.bin')).write_bytes(blob)
    (root/(name+'.gltf')).write_text(json.dumps(data))

points,tex=[],[]
for i in range(6500):
    angle=rng.random()*math.tau
    radius=math.sqrt(rng.random())*13
    x,z=math.cos(angle)*radius,math.sin(angle)*radius
    length=rng.uniform(.15,.43)
    phase=rng.random()
    width=rng.uniform(.003,.008)
    if radius<1.15:continue
    for side,t in ((-1,0),(1,0),(1,1),(-1,1)):
        points.append((x+math.sin(angle)*side*width+t*length*.17,phase*11-4-length*t,z+math.cos(angle)*side*width+t*length*.075))
        tex.append((phase, t))
write('SM_Drizzle',points,tex)

points,tex=[],[]
for i in range(8):
    a=i*math.pi/4
    x=math.sin(a*3)*.13;z=math.cos(a*3)*.13
    length=rng.uniform(.24,.52)
    for side,t in ((-1,0),(1,0),(1,1),(-1,1)):
        points.append((x+math.cos(a)*side*.22,t*length,z+math.sin(a)*side*.22))
        tex.append(((side+1)*.5+i*2,t))
write('SM_Embers',points,tex)
