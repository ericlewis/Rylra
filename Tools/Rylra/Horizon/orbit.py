"""Geometry for the gas giant, its two belts and the polar lights."""
from geometry import Kit, pi, tau, sin, cos, mul

def planet():
    sphere=Kit()
    # Longitude seam faces away from the station. Radius is in metres times 100.
    lon,lat=144,80
    def p(u,v):
        a,b=tau*u,(.5-v)*pi
        return (cos(a)*cos(b),sin(a)*cos(b),sin(b))
    for j in range(lat):
        for i in range(lon):
            quad=[(i/lon,(j+1)/lat),((i+1)/lon,(j+1)/lat),((i+1)/lon,j/lat),(i/lon,j/lat)]
            if j==lat-1:del quad[1]
            if j==0:del quad[-1]
            normals=[p(u,v) for u,v in quad]
            sphere.surface('gas',[mul(n,10000) for n in normals],quad,normals)
    sphere.export('Pelagos')
    ring=Kit()
    for i in range(252):
        a,b=tau*i/252,tau*(i+1)/252
        ring.surface('rings',[(r*cos(t),r*sin(t),0) for t,r in ((a,12100),(a,21300),(b,21300),(b,12100))],
                     [(0,0),(1,0),(1,1),(0,1)])
    ring.export('Belts')

def aurora():
    m=Kit()
    for j in range(18):
        for i in range(144):
            p=[];uv=[]
            for a,b in ((i,j),(i,j+1),(i+1,j+1),(i+1,j)):
                az=a*tau/144
                alt=(b/18)**1.38*1.53
                p.append((cos(az)*cos(alt)*10000,sin(az)*cos(alt)*10000,10000*sin(alt)))
                uv.append((a/144,alt))
            m.surface('aurora',p,uv)
    m.export('PolarSky')

if __name__=='__main__':
    planet();aurora()
