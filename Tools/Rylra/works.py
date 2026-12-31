"""Build the Salt Reach maintenance kit, in centimetres, as indexed glTF meshes."""
import json
from math import sin, cos, tau, pi, sqrt, dist
from pathlib import Path
import struct
from collections import defaultdict

HERE=Path(__file__).resolve().parent
OUT=HERE.parents[1]/'Saved/ScanSources/Works'
SURF=json.loads((HERE/'surfaces.json').read_text())
# PBR textures carry the flaking paint and exposed substrate. Colour separates service runs.
PALETTE={
 'lagoon':('green_metal_rust',(.45,.76,.78),235),
 'iron':('rust_coarse_01',(.48,.41,.32),185),
 'slate':('metal_plate_02',(.30,.34,.36),175),
 'signal':('rusty_painted_metal',(1,.50,.115),220),
 'blue':('blue_metal_plate',(.46,.65,.73),190),
 'red':('rusty_painted_metal',(.79,.19,.09),180),
 'enamel':('metal_plate_02',(.95,.91,.72),250),
 'zinc':('worn_corrugated_iron',(.75,.77,.72),180),
 'foot':('rough_concrete',(.68,.64,.52),230),
 'wood':('weathered_peeling_timber',(.6,.47,.33),155),
 'grit':('gravel_concrete_03',(.72,.64,.50),220),
 'road':('asphalt_02',(.59,.54,.44),300),
}
def add(a,b):return tuple(x+y for x,y in zip(a,b))
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def mul(a,t):return tuple(x*t for x in a)
def unit(a):return mul(a,1/sqrt(sum(x*x for x in a)))
def cross(a,b):
    x,y,z=a; p,q,r=b
    return y*r-z*q,z*p-x*r,x*q-y*p
def convert(a):return a[0],a[2],a[1]
def basis(a,b):
    d=unit(sub(b,a)); u=unit(cross(d,(0,0,1) if abs(d[2])<.99 else (1,0,0)))
    return u,cross(d,u)
def circle(c,r,a,z):return (c[0]+r*cos(a), c[1]+r*sin(a), z)
def arc(cx,cy,r,n,z):
    return [circle((cx,cy),r,tau*i/n,z) for i in range(n+1)]

class Mesh:
    def __init__(self):
        self.parts=defaultdict(lambda: ([],[],[],[]))
    def surface(self,key,points,uv=None,normals=None):
        pos,nrm,tex,idx=self.parts[key]
        normal=unit(cross(sub(points[1],points[0]),sub(points[2],points[0])))
        off=len(pos)
        pos.extend(convert(mul(p,.01)) for p in points)
        nrm.extend(convert(n) for n in (normals or [normal]*len(points)))
        if uv is None:
            k=PALETTE[key][2]
            u,v=dist(points[0],points[1])/k, dist(points[-1],points[0])/k
            uv=[(0,v),(u,v),(u,0),(0,0)]
        tex.extend(uv[:len(points)])
        for i in range(1,len(points)-1):
            idx.extend([off,off+i+1,off+i])
    def beam(self,a,b,w,h,key='iron'):
        u,v=basis(a,b);u,v=mul(u,w/2),mul(v,h/2)
        corners=[add(mul(u,i),mul(v,j)) for i,j in ((1,1),(-1,1),(-1,-1),(1,-1))]
        base=[add(a,p) for p in corners];top=[add(b,p) for p in corners]
        self.surface(key,base[::-1]);self.surface(key,top)
        for i in range(4):
            self.surface(key,[base[i-1],base[i],top[i],top[i-1]])
    def box(self,x,y,z,sx,sy,sz,key='iron'):
        self.beam((x-sx/2,y,z),(x+sx/2,y,z),sy,sz,key)
    def cylinder(self,a,b,r,key='iron',n=24,r2=None,caps=True):
        u,v=basis(a,b)
        N=[add(mul(u,cos(i*tau/n)),mul(v,sin(i*tau/n))) for i in range(n)]
        A=[add(a,mul(t,r)) for t in N]
        B=[add(b,mul(t,r if r2 is None else r2)) for t in N]
        uv=PALETTE[key][2]; h=dist(a,b)/uv
        for i in range(n):
            l,r1=i*tau*r/n/uv,(i+1)*tau*r/n/uv
            self.surface(key,[A[i-1],A[i],B[i],B[i-1]],[(l,h),(r1,h),(r1,0),(l,0)],[N[i-1],N[i],N[i],N[i-1]])
        if caps:
            for ring,p in ((A[::-1],a),(B,b)):
                for i in range(n):
                    tri=[ring[i-1],ring[i],p]
                    uvw=[tuple(sum(q*t for q,t in zip(sub(pt,p),axis))/uv for axis in (u,v)) for pt in tri]
                    self.surface(key,tri,uvw)
    def line(self,points,r,key='iron',n=8):
        for a,b in zip(points,points[1:]): self.cylinder(a,b,r,key,n,caps=False)
    def pipe(self,a,b,r,key='lagoon',splits=1):
        self.cylinder(a,b,r,key,24)
        axis=unit(sub(b,a))
        for i in range(splits+1):
            center=add(a,mul(sub(b,a),i/splits))
            self.cylinder(add(center,mul(axis,-3)),add(center,mul(axis,3)),r*1.25,'slate',24)
            u,v=basis(a,b)
            for j in range(8):
                bolt=add(center,add(mul(u,r*1.1*cos(j*pi/4)),mul(v,r*1.1*sin(j*pi/4))))
                self.cylinder(add(bolt,mul(axis,-4.8)),add(bolt,mul(axis,4.8)),1.45,'iron',6)
    def girder(self,a,b,w=30,h=46):
        _,v=basis(a,b)
        self.beam(a,b,4,h)
        for side in [-1,1]:
            shift=mul(v,side*h/2)
            self.beam(add(a,shift),add(b,shift),w,4,'red')
    def cable(self,a,b,sag,r=1.5):
        self.line([add(add(a,mul(sub(b,a),i/18)),(0,0,-4*sag*(i/18)*(1-i/18))) for i in range(19)],r,'slate')
    def rail(self,a,b):
        N=max(1,round(dist(a,b)/124))
        for i in range(N+1):
            c=add(a,mul(sub(b,a),i/N))
            self.cylinder(c,add(c,(0,0,103)),2.65,'signal',8)
        for z in [48,103]:
            self.cylinder(add(a,(0,0,z)),add(b,(0,0,z)),2.8,'signal',9)
    def export(self,name,out=OUT):
        g=dict(asset=dict(version='2.0',generator='Rylra Salt Reach'),scene=0,scenes=[dict(nodes=[0])],
               nodes=[dict(name=name,mesh=0)],meshes=[dict(name=name,primitives=[])],
               bufferViews=[],accessors=[],images=[],textures=[],materials=[])
        blob=bytearray()
        def array(values,size):
            off=len(blob);fmt=struct.Struct('<I' if size==1 else '<'+'f'*size)
            for v in values:blob.extend(fmt.pack(v) if size==1 else fmt.pack(*v))
            view=len(g['bufferViews'])
            g['bufferViews'].append(dict(buffer=0,byteOffset=off,byteLength=len(blob)-off,target=34963 if size==1 else 34962))
            acc=dict(bufferView=view,componentType=5125 if size==1 else 5126,count=len(values),type='SCALAR' if size==1 else 'VEC'+str(size))
            if size==3:acc.update(min=list(map(min,zip(*values))), max=list(map(max,zip(*values))))
            g['accessors'].append(acc)
            return len(g['accessors'])-1
        images={}
        for i,(k,(p,n,t,ids)) in enumerate(self.parts.items()):
            source,tint,_=PALETTE[k]
            def tex(role):
                uri=SURF[source][role]['url'].split('/')[-1]
                if uri not in images:
                    j=len(images)
                    images[uri]=j
                    g['images'].append(dict(uri=uri))
                    g['textures'].append(dict(source=j))
                return dict(index=images[uri])
            # Materials authored in UE only need a stable slot, not another copy of the textures.
            if source is None:
                g['materials'].append(dict(name='Salt_'+k,pbrMetallicRoughness=dict(baseColorFactor=list(tint)+[1])))
            else:
                pbr=dict(baseColorTexture=tex('Diffuse'),baseColorFactor=list(tint)+[1],metallicRoughnessTexture=tex('arm'))
                g['materials'].append(dict(name='Salt_'+k,pbrMetallicRoughness=pbr,normalTexture=tex('nor_gl'),occlusionTexture=tex('arm')))
            g['meshes'][0]['primitives'].append(dict(attributes=dict(POSITION=array(p,3),NORMAL=array(n,3),TEXCOORD_0=array(t,2)),indices=array(ids,1),material=i))
        g['buffers']=[dict(uri=name+'.bin',byteLength=len(blob))]
        if not images:
            del g['images'],g['textures']
        (out/(name+'.bin')).write_bytes(blob)
        (out/(name+'.gltf')).write_text(json.dumps(g,separators=(',',':')))
        print(name,sum(len(v[3])//3 for v in self.parts.values()),'triangles')

def tank():
    m=Mesh()
    def ring(z,h,r,k):
        m.cylinder((0,0,z),(0,0,z+h),r,k,72)
    ring(0,60,344,'foot')
    for i in range(6):
        z=60+145*i
        ring(z,145,313,['iron','lagoon','lagoon','enamel','lagoon','lagoon'][i])
        ring(z,6,318,'slate')
        for a in range(36):
            m.cylinder(circle((0,0),316,a*pi/18,z+17),circle((0,0),316,a*pi/18,z+140),2.8,'iron',7)
    m.cylinder((0,0,930),(0,0,1003),318,'iron',72,56)
    ring(1003,22,61,'blue')
    for i in range(30):
        a=i*tau/30
        m.cylinder(circle((0,0),311,a,923),circle((0,0),311,a,1034),3,'signal',8)
    for z in (940,984,1034):m.line(arc(0,0,311,60,z),3.3,'signal')
    for x in [-362,-339]:
        m.pipe((x,107,56),(x,107,976),12,'blue',5)
    for y in [-145,-82]:m.beam((-338,y,52),(-338,y,1070),5,5,'signal')
    for i in range(32):
        m.cylinder((-338,-145,92+i*30),(-338,-82,92+i*30),2.3,'slate',8)
    for i in range(10):m.line(arc(-338,-113,44,18,205+80*i)[4:15],2,'signal')
    for i in range(3):
        y=-146+i*34;m.beam((-379,y,205),(-379,y,925),4,3,'signal')
    m.pipe((-315,0,120),(-470,0,120),38,'lagoon')
    ring(927,12,328,'slate')
    m.export('SM_Separator')

def gantry():
    m=Mesh()
    for y in (-840,840):
        for x in (-198,198):
            m.box(x,y,46,115,115,92,'foot')
            m.box(x,y,98,87,87,12,'slate')
            m.girder((x,y,104),(x,y,749),46,47)
            for z in [126,412,690]:m.box(x,y,z,60,54,19,'iron')
            m.girder((x,y,476),(x,y*.66,717),19,24)
        for z in [132,405,670]:
            m.girder((-196,y,z),(196,y,z),22,23)
            if z<670:
                for side in [-1,1]:m.beam((side*192,y,z),(-side*192,y,z+261),13,13,'red')
    for x in (-198,198):
        for z in (697,811):m.girder((x,-944,z),(x,944,z),31,29)
        for i in range(22):
            y=-935+85*i
            m.beam((x,y,703+102*(i%2)),(x,y+85,703+102*((i+1)%2)),12,13,'signal')
    m.box(0,0,713,390,1850,10,'slate')
    for x,r,k in [(-125,36,'lagoon'),(-44,23,'iron'),(25,29,'blue'),(119,42,'red')]:
        m.pipe((x,-960,760),(x,960,760),r,k,6)
    for y in range(-900,901,150):m.beam((-203,y,824),(205,y,824),17,12,'slate')
    for x in [-203,203]:
        m.rail((x,-883,830),(x,883,830))
        m.cable((x,-833,682),(x,795,677),112)
        m.cable((x,-833,676),(x,588,676),147,2.6)
    m.box(-221,0,747,8,510,119,'blue')
    for z in (690,803):m.box(-228,0,z,8,508,6,'signal')
    for y in range(-198,199,99):m.cylinder((-235,y,792),(-209,y,792),2.8,'enamel',8)
    m.export('SM_IntakeBridge')

def mast():
    m=Mesh()
    def leg(i,z):return circle((0,0),max(28,176-.049*z),i*tau/3,z)
    for i in range(3):
        x,y,z=leg(i,0);m.box(x,y,z,107,107,128,'foot')
        for n in range(15):
            z=n*175
            key='red' if (n//3)%2==0 else 'enamel'
            m.cylinder(leg(i,z),leg(i,z+175),10,key,10)
            m.cylinder(leg(i,z),leg(i+1,z),7,key,8)
            m.cylinder(leg(i,z),leg(i+1,z+175),5,key,7)
            m.cylinder(leg(i+1,z),leg(i,z+175),5,key,7)
        m.cable(leg(i,2100),circle((0,0),1440,i*tau/3,0),80)
        for z in (1730,2340):
            m.cylinder(leg(i,z),circle((0,0),164,i*tau/3,z),7,'iron')
            m.cylinder(circle((0,0),164,i*tau/3,z),circle((0,0),222,i*tau/3,z),31,'slate',24,94)
    for z in (1225,2100,2625):
        m.cylinder((0,0,z),(0,0,z+20),176,'iron',30)
        m.line(arc(0,0,173,24,z+117),3,'signal')
        for a in range(10):m.cylinder(circle((0,0),173,a*tau/10,z),circle((0,0),173,a*tau/10,z+117),3,'signal',6)
    m.cylinder((0,0,2620),(0,0,3050),8,'iron')
    m.export('SM_BeaconMast')

def line_pump():
    m=Mesh()
    m.box(0,0,15,520,209,30,'foot')
    for x in [-180,-35,150]:
        m.box(x,0,52,36,151,48,'iron')
    m.cylinder((-254,0,128),(-39,0,128),77,'lagoon',40)
    for x in range(-250,-50,12):
        m.cylinder((x,0,128),(x+4,0,128),84,'slate',36)
    m.cylinder((-40,0,128),(32,0,128),27,'iron',24)
    m.cylinder((20,0,128),(85,0,128),47,'signal',24)
    m.cylinder((85,0,128),(183,0,128),95,'red',36)
    m.cylinder((183,0,128),(220,0,128),75,'iron',36,44)
    for i in range(16):
        a=tau*i/16
        m.cylinder((180,83*sin(a),128+83*cos(a)),(191,83*sin(a),128+83*cos(a)),4,'slate',6)
    m.pipe((130,5,190),(130,5,328),35)
    m.pipe((220,0,128),(322,0,128),42)
    m.pipe((-180,70,51),(86,70,51),12,'signal',3)
    m.box(-86,-67,213,82,42,89,'blue')
    for i in [-1,0,1]:m.cylinder((-85+23*i,-83,234),(-85+23*i,-95,234),7,['signal','red','enamel'][i+1],12)
    m.cable((-112,-89,168),(184,-82,50),62,3)
    m.export('SM_TidalPump')

def cargo():
    m=Mesh()
    m.box(0,0,128,594,232,246,'zinc')
    for y in [-120,120]:
        for z in (7,251):m.box(0,y,z,612,13,14,'blue')
        for i in range(36):
            m.box(-289+16.5*i,y,129,6,6,234,'lagoon')
        for x in (-298,298):m.box(x,y,130,15,14,260,'iron')
    for s in (-1,1):
        for y in (-58,58):
            m.box(299*s,y,129,6,114,244,'lagoon')
            for z in range(20,252,26):m.box(302*s,y,z,3,108,3,'iron')
            for dy in (-30,30):
                m.cylinder((307*s,y+dy,8),(307*s,y+dy,248),3.4,'slate',10)
                for z in (15,88,188,241):m.box(307*s,y+dy,z,11,10,7,'iron')
                m.box(311*s,y+dy-11,90,7,27,4,'slate')
            for z in (33,127,224):m.box(307*s,y*1.87,z,8,16,8,'iron')
            m.box(308*s,y,185,5,41,21,'signal')
    m.export('SM_FreightCase')

def shelter():
    m=Mesh()
    for x in [-433,433]:
        for y in [-268,268]:
            m.girder((x,y,0),(x,y,335),18,16)
            m.box(x,y,39,43,46,78,'foot')
            m.beam((x,y,220),(.68*x,y,341),12,19,'blue')
        for j in range(12):
            m.box(x,-248+j*45,108,6,43,210+(j%3)*5,'wood')
        for z in [45,203,318]:
            m.box(x,0,z,16,552,14,'iron')
    for y in [-268,0,268]:
        m.girder((-470,y,341),(470,y,341),16,26)
    for i in range(20):
        m.box(-456+i*48,0,358,50,730,7,'zinc')
        m.box(-455+i*48,0,365,3,729,9,'slate')
    for y in [-365,365]:
        m.box(0,y,356,970,6,29,'lagoon')
        m.cable((-421,y,331),(412,y,344),52,2)
    for x in range(-410,418,35):
        m.box(x,278,151,33,8,313,'wood')
    m.box(0,-280,82,560,87,106,'blue')
    for i in range(9):m.box(0,-329+12*i,140,620,11.8,9,'wood')
    m.box(0,-343,276,447,10,69,'slate')
    m.export('SM_TradeHouse')

def jetty():
    m=Mesh()
    for j in range(16):m.box(0,-283+j*37.5,0,600,36,20,'wood')
    for x in [-290,0,290]:m.box(x,0,-21,24,600,25,'iron')
    for x in [-276,276]:
        for y in [-282,282]:
            m.cylinder((x,y,-390),(x,y,67),19,'wood',12)
            for z in [16,42,61]:m.cylinder((x,y,z),(x,y,z+5),21,'iron',12)
    m.export("SM_Breakwater")

def treatment():
    m=Mesh()
    for y in (-490,490):
        for x in [-1040,-530,0,530,1040]:
            m.girder((x,y,0),(x,y,795))
            m.girder((x,y*1.15,764),(x,0,958),22,25)
            m.box(x,y,61,89,89,122,'foot')
        for i in range(32):
            x=-992+64*i
            if abs(x)<365:continue
            m.box(x,y+23*(1 if y>0 else -1),360,64,6,706,'zinc')
        m.box(0,y,746,2120,40,61,'blue')
    for x in (-1050,1050):
        for y in (-295,295):
            m.box(x,y,355,21,391,710,'zinc')
        m.box(x,0,583,28,305,223,'zinc')
        m.girder((x,-499,715),(x,499,715))
    for i in range(22):
        x=-1050+i*100
        for s in (-1,1):
            m.beam((x,0,964),(x,567*s,765),99,11,'zinc')
    for y in (-560,560,0):m.box(0,y,974 if y==0 else 772,2220,30,26,'iron')
    for y in [-411,411]:
        for z,k in [(148,'blue'),(267,'lagoon'),(364,'iron')]:
            m.pipe((-1010,y,z),(1010,y,z),32,k,6)
    for i in (-1,1):
        m.cylinder((700*i,240*i,773),(700*i,240*i,1600),87,'iron',42)
        for z in [930,1100,1280,1480,1570]:
            m.cylinder((700*i,240*i,z),(700*i,240*i,z+17),95,'red',46)
        m.cylinder((700*i,240*i,1330),(700*i,240*i,1395),89,'enamel',42)
    m.export('SM_EngineHall')

def patch():
    for key in ('road','grit'):
        m=Mesh()
        m.box(0,0,-5,464,383,10,key)
        if key=='road':
            m.box(0,-159,.6,453,9,.8,'signal')
            m.box(0,30,.6,195,9,.8,'enamel')
        m.export('SM_'+key.title())

if __name__=='__main__':
    tank();gantry();mast();line_pump();cargo();shelter();jetty();treatment();patch()
