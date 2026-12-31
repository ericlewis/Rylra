"""Centimetre geometry for the Horizon refit. Use the same glTF axes as the existing works."""
from pathlib import Path
from math import sin, cos, pi, tau, sqrt, hypot
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0,str(ROOT/'Tools/Rylra'))
from works import Mesh, PALETTE, add, sub, mul, unit, cross, basis

OUT = ROOT/'Saved/Horizon/Geometry'
OUT.mkdir(parents=True, exist_ok=True)
# Slot names are the material contract with assemble.py. No duplicate textures per module.
for i,key in enumerate('shell carbon alloy copper gasket ceramic lens arc ice fire warning glass print display tool edge avionics gas rings aurora reserve'.split()):
    PALETTE[key] = (None, (.1+i*.034,.18,.23), 47 if key in ('tool','edge') else 170)

X,Y,Z=(1,0,0),(0,1,0),(0,0,1)
def orient(center,axis):
    v=mul(axis,-1)
    ex = unit(cross(Z,v))
    ey = unit(cross(v,ex))
    return lambda x,y: add(center,add(mul(ex,x),mul(ey,y)))

def bevel(w,h,d):
    x,y=w*.5,h*.5
    d=min(d,x*.97,y*.97)
    return [(-x+d,-y),(x-d,-y),(x,-y+d),(x,y-d),(x-d,y),(-x+d,y),(-x,y-d),(-x,-y+d)]

def inset(points,d):
    def edge(p,q):
        a,b=q[0]-p[0],q[1]-p[1]
        return -b/hypot(a,b),a/hypot(a,b)
    result=[]
    for i,p in enumerate(points):
        a=edge(points[i-1],p)
        b=edge(p,points[(i+1)%len(points)])
        s=d/(1+a[0]*b[0]+a[1]*b[1])
        result.append((p[0]+s*(a[0]+b[0]),p[1]+s*(a[1]+b[1])))
    return result

class Kit(Mesh):
    def export(self,name):
        for mat,(positions,normals,uv,indices) in self.parts.items():
            assert len(positions)==len(normals)==len(uv) and max(indices)<len(positions), mat
        super().export('SM_'+name, OUT)

    def plate(self,poly,base,thickness,key,axes=(Y,Z),edge=0,trim=None):
        """Extrude a convex polygon in two orthogonal surface axes, with an optional milled rim."""
        origin=base
        u,v=axes
        n=unit(cross(u,v))
        def xyz(a,h):
            return add(origin,add(add(mul(u,a[0]),mul(v,a[1])),mul(n,h)))
        if sum(p[0]*q[1]-q[0]*p[1] for p,q in zip(poly,poly[1:]+poly[:1]))<0:
            poly=poly[::-1]
        h=thickness*.5
        edge=min(edge,h*.8)
        inner=inset(poly,edge) if edge else poly
        tile=PALETTE[key][2]
        for sign in (1,-1):
            pts=inner if sign>0 else inner[::-1]
            self.surface(key,[xyz(p,sign*h) for p in pts],[(a/tile,-b/tile) for a,b in pts])
        for i,p in enumerate(poly):
            j=i-1
            a,b,c,d=xyz(poly[j],-h+edge),xyz(p,-h+edge),xyz(p,h-edge),xyz(poly[j],h-edge)
            self.surface(key,[a,b,c,d])
            if edge:
                self.surface(trim or key,[d,c,xyz(inner[i],h),xyz(inner[j],h)])
                self.surface(trim or key,[xyz(inner[j],-h),xyz(inner[i],-h),b,a])

    def pad(self,pos,w,h,t,k,corner=6,edge=1.5,axes=(Y,Z),trim=None):
        self.plate(bevel(w,h,corner),pos,t,k,axes,edge,trim)

    def band(self,center,r1,r2,start,stop,depth,key,n=16,axes=(Y,Z),caps=True):
        """Curved annular shell, with true cylindrical normals and individual end caps."""
        u,v=axes
        w=unit(cross(u,v))
        def normal(t): return add(mul(u,cos(t)),mul(v,sin(t)))
        def at(a,r,s):return add(center,add(mul(normal(a),r),mul(w,s*depth*.5)))
        for i in range(n):
            a=start+(stop-start)*i/n; b=start+(stop-start)*(i+1)/n
            def A(r,s):return at(a,r,s)
            def B(r,s):return at(b,r,s)
            span=PALETTE[key][2]
            tex=[(a*r2/span,0),(b*r2/span,0),(b*r2/span,depth/span),(a*r2/span,depth/span)]
            self.surface(key,[A(r2,-1),B(r2,-1),B(r2,1),A(r2,1)],tex,[normal(a),normal(b),normal(b),normal(a)])
            self.surface(key,[A(r1,1),B(r1,1),B(r1,-1),A(r1,-1)],tex,[mul(normal(q),-1) for q in (a,b,b,a)])
            self.surface(key,[A(r1,1),A(r2,1),B(r2,1),B(r1,1)])
            self.surface(key,[A(r1,-1),B(r1,-1),B(r2,-1),A(r2,-1)])
            if caps and i==0:self.surface(key,[A(r1,-1),A(r2,-1),A(r2,1),A(r1,1)])
            if caps and i==n-1:self.surface(key,[B(r1,1),B(r2,1),B(r2,-1),B(r1,-1)])

    def hoop(self,c,r,w,t,k,axes=(Y,Z),n=64):
        self.band(c,r-w/2,r+w/2,0,tau,t,k,n,axes,False)

    def dial(self,x,y,z,r,k='arc'):
        self.cylinder((x-1,y,z),(x+2,y,z),r,'gasket',28)
        self.hoop((x-1.3,y,z),r*.85,r*.10,1.7,'alloy',n=30)
        for i in range(4):
            self.band((x-1.7,y,z),r*.47,r*.65,i*pi/2+.06,(i+1)*pi/2-.06,1,k,10)
        self.cylinder((x-2.6,y,z),(x-1.1,y,z),r*.27,'lens',18)
        self.cylinder((x-2.8,y,z),(x-2.4,y,z),r*.11,'ice',10)

    def placard(self,base,width,height,cell,axes=(Y,Z),key='display'):
        # Atlas is a two-column by four-row sheet of 4:1 or portrait crops.
        a,b,w,h=cell
        def pt(x,y):return add(base,add(mul(axes[0],x*width*.5),mul(axes[1],y*height*.5)))
        self.surface(key,[pt(-1,-1),pt(-1,1),pt(1,1),pt(1,-1)],
                     [((a+u*w)/2048,(b+v*h)/2048) for u,v in [(0,1),(0,0),(1,0),(1,1)]])

    def fasteners(self,x,y,z,w,h,r=2):
        for s in (-1,1):
            for t in (-1,1):
                self.cylinder((x-1.2,y+s*w*.5,z+t*h*.5),(x+1,y+s*w*.5,z+t*h*.5),r,'gasket',8)
                self.cylinder((x-1.35,y+s*w*.5,z+t*h*.5),(x-1,y+s*w*.5,z+t*h*.5),r*.65,'alloy',6)

    def hazard(self,x,y,z,count,pitch=11,h=24,key='copper'):
        for i in range(count):
            yy=y+(i-.5*(count-1))*pitch
            self.plate([(-.52*pitch,-h*.5),(.0,-h*.5),(.52*pitch,h*.5),(0,h*.5)],(x,yy,z),.6,key)
