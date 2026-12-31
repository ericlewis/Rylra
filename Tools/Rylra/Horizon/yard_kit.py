"""Build the working mill as individual load-bearing parts and reusable Chaos shards."""
from geometry import Kit, X,Y,Z, Mesh, ROOT, PALETTE, cos,sin,tau,pi,add,mul
from pathlib import Path
import json, random, subprocess, math

out = ROOT/'Saved/Fieldworks'
out.mkdir(parents=True,exist_ok=True)
for k,(_,tint,tile) in list(PALETTE.items()): PALETTE[k]=(None,tint,tile)
PALETTE['enamels']=(None,(.16,.135,.11),330)
PALETTE['pane']=(None,(.11,.13,.14),205)
inventory={}
fractures={}

def export(m,name):
    Mesh.export(m,'SM_'+name,out)
    inventory[name]=sum(len(v[3])//3 for v in m.parts.values())

def printed_signs():
    # Enamel faces share a two-by-four atlas. World orientation is set in the kit.
    rng=random.Random(1104)
    rows=[
        ('03','INTAKE','TIDAL WORKS     /     MEADOW REACH','#273c3e','#efb453'),
        ('02','PUMP HALL','WATER AUTHORITY     /     SOUTH BASIN','#184342','#bf7245'),
        ('+','SUPPLIES','FIELD STATION   /   SERVICE ACCESS','#384339','#cc5d31'),
        ('A','EXCHANGE','TRADING POST   /   SOUTH GATE','#583325','#eead48'),
        ('!','PRESSURE','CAUTION    /    STAND CLEAR','#9a361f','#efc573'),
        ('07','WEST TRAIL','WOODLAND ACCESS    /    KEEP RIGHT','#2c4331','#d7d5ad'),
        ('!','DANGER','EXPOSURE RISK    /    FILTER REQUIRED','#343534','#d27a32'),
        ('04','SERVICE','INSTRUMENTS    /    SALVAGE','#313b44','#b1aea1'),
    ]
    svg=['<svg xmlns="http://www.w3.org/2000/svg" width="2048" height="2048">']
    for i,(number,label,top,base,hue) in enumerate(rows):
        svg.append(f'<g transform="translate({1024*(i%2)} {512*(i//2)})">')
        svg.append(f'<path fill="{base}" d="M0 0h1024v512H0z"/><path fill="{hue}" d="M22 23h980v123H22z"/>')
        svg.append('<rect x="20" y="21" width="984" height="470" rx="6" fill="none" stroke="#e9dfca" stroke-width="7"/>')
        svg.append(f'<text font-family="Helvetica Neue" font-weight="bold" x="515" y="102" text-anchor="middle" font-size="46" fill="#191e1c">{top}</text>')
        svg.append(f'<text font-family="Helvetica Neue" font-weight="bold" x="401" y="365" text-anchor="middle" font-size="{min(189,1100/len(label))}" fill="#e6dfc2">{label}</text>')
        svg.append(f'<path stroke="#decdaf" stroke-width="8" d="M780 186v251"/><text x="889" y="361" font-family="Helvetica Neue" font-weight="bold" text-anchor="middle" font-size="144" fill="{hue}">{number}</text>')
        for x,y in [(35,35),(986,35),(35,473),(986,473)]:
            svg.append(f'<path opacity=".56" fill="#673622" d="M{x-12} {y-3}l19 -8 7 17 -6 16 -2 52 -5 -56 -9 10z"/><circle cx="{x}" cy="{y}" r="11" fill="#303028"/>')
        # Pinholes and paint wear are concentrated around the raised lip.
        for j in range(160):
            x=rng.randrange(6,1017)
            y=rng.choice((rng.randrange(512),rng.randrange(10,36),rng.randrange(476,503)))
            svg.append(f'<path opacity=".62" fill="#563b29" d="M{x} {y}l{rng.randrange(3,21)} -3 -4 5 -14 1z"/>')
        svg.append('</g>')
    path=out/'Yard.svg'
    path.write_text(''.join(svg)+'</svg>')
    subprocess.run(['rsvg-convert',str(path),'-o',str(out/'T_Yard.png')],check=True)

def notice(m,cell,pos,width,height,axes=(X,Z)):
    # The first axis points to the viewer's right. Placards in the station
    # face local -Y. The printed quad sits just above the metal backing.
    m.pad(pos,width+3,height+3,2.5,'iron',3,.54,axes=axes)
    m.placard(add(pos,(0,-1.38,0)),width,height,(1024*(cell%2)+1,512*(cell//2)+1,1022,510),axes=axes,key='enamels')

def split_panel(name,w,h,t,finish,inside,seeds):
    # 2-D clipped Voronoi cells are extruded all the way through the part.
    # Each hull has a unique centroid. The intact mesh has no artificial seams.
    seed=random.Random(147+h)
    centres=[((x+seed.uniform(.2,.8))*w/seeds[0]-w/2,(z+seed.uniform(.18,.82))*h/seeds[1]-h/2)
             for x in range(seeds[0]) for z in range(seeds[1])]
    outline=[(-w/2,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2)]
    intact=Kit()
    intact.box(0,0,0,w,t,h,finish)
    export(intact,name)
    total=0.
    parts=[]
    for i,(x,y) in enumerate(centres):
        poly=list(outline)
        for u,v in centres:
            if (x,y)==(u,v):continue
            def side(p):return (p[0]-(x+u)*.5)*(x-u)+(p[1]-(y+v)*.5)*(y-v)
            points=[]
            for a,b in zip(poly,poly[1:]+poly[:1]):
                da,db=side(a),side(b)
                if da>=0:points.append(a)
                if (da<0)!=(db<0):
                    mix=da/(da-db)
                    points.append(tuple(a[j]+mix*(b[j]-a[j]) for j in [0,1]))
            poly=points
        assert len(poly)>=3
        area=sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(poly,poly[1:]+poly[:1]))*.5
        assert area>0
        total+=area
        cx,cz=[sum(p[j] for p in poly)/len(poly) for j in range(2)]
        # Minute clearance prevents coincident convex hulls from kicking out.
        hull=[((a-cx)*.994,(z-cz)*.994) for a,z in poly]
        m=Kit()
        for sign in (-1,1):
            loop=hull if sign==-1 else hull[::-1]
            m.surface(finish,[(a,sign*t*.5,z) for a,z in loop],[((a+cx+w/2)/w,(h/2-cz-z)/h) for a,z in loop])
        for p,q in zip(hull,hull[1:]+hull[:1]):
            m.surface(inside,[(p[0],-t/2,p[1]),(p[0],t/2,p[1]),(q[0],t/2,q[1]),(q[0],-t/2,q[1])])
        key=f'{name}_Cell{i:02d}'
        export(m,key)
        parts.append([key,[cx,0,cz]])
    assert abs(total-w*h)<.001
    fractures[name]=dict(cells=parts,area_cm2=total,thickness_cm=t)

def skins():
    for name,h,k in [('Wainscot',291,'lagoon'),('Cladding',214,'zinc'),('Infill',292,'zinc')]:
        m=Kit()
        m.box(0,0,0,262,3,h,k)
        for n in range(16):
            x=-122.8+16.375*n
            m.box(x,-2.35,0,4.1,3.6,h,k)
            for z in (-h*.5+7,h*.5-7):
                m.cylinder((x,-5.1,z),(x,-4.2,z),.92,'iron',6)
        for z in (-h*.5,h*.5):
            m.box(0,0,z,263,8,6,'slate')
        if name=='Wainscot':m.box(0,-4,h/2-31,262,.7,14,'enamel')
        export(m,name)
    m=Kit()
    for side in (-1,1):m.box(128*side,0,0,8,13,185,'slate')
    for z in (-87,87):m.box(0,0,z,256,11,6,'iron')
    for x in (-74,-24,24,74):m.box(x,0,0,3.5,10,168,'slate')
    m.box(0,0,6,256,8,3.5,'slate')
    m.box(0,-6,-91,271,28,4,'blue')
    export(m,'Casement')
    m=Kit()
    for i in range(2):
        m.box(0,0,i*6,266,599,6,'zinc')
    for i in range(17):m.box(-123+i*15.375,0,7,4,598,6,'slate')
    m.box(0,-293,3,268,14,26,'iron')
    m.box(0,-301,12,268,5,23,'blue')
    export(m,'RoofBay')
    m=Kit()
    m.box(0,0,48,77,77,96,'foot')
    m.girder((0,0,82),(0,0,748),41,38)
    for z in [105,265,473,731]:m.box(0,0,z,47,51,13,'slate')
    for a in (-1,1):
        for b in (-1,1):m.cylinder((a*31,b*31,90),(a*31,b*31,104),3,'iron',6)
    export(m,'MillPost')
    m=Kit()
    m.girder((0,-525,0),(0,525,0),35,30)
    for s in (-1,1):
        m.girder((0,571*s,16),(0,0,209),22,27)
        for j in range(5):
            y=j*103
            m.girder((0,s*y,7),(0,s*y,202-.33*y),11,10)
            m.beam((0,s*(y+103),7),(0,s*y,202-.33*y),11,10,'red')
    m.cable((0,-503,0),(0,498,0),66)
    export(m,'RoofTruss')
    m=Kit()
    m.cylinder((0,0,0),(0,0,690),71,'iron',38)
    for z in (38,145,287,430,546,645):
        m.cylinder((0,0,z),(0,0,z+19),78,'red',38)
    for z in (436,512):
        m.cylinder((0,0,z),(0,0,z+44),72,'enamel',38)
    for x in (-31,31):m.beam((x,-78,2),(x,-78,695),4,4,'signal')
    for i in range(21):m.cylinder((-31,-78,i*31+25),(31,-78,i*31+25),1.8,'slate',8)
    m.hoop((0,0,691),69,9,9,'slate',axes=(X,Y),n=40)
    export(m,'Stack')
    m=Kit()
    for z,k in [(85,'blue'),(181,'lagoon'),(252,'iron')]:m.pipe((-255,0,z),(255,0,z),28,k,3)
    for x in [-175,175]:
        m.box(x,0,145,21,28,290,'iron')
        m.box(x,0,12,57,68,24,'foot')
    export(m,'Circulation')

def intake():
    m=Kit()
    for x in (-198,198):
        m.box(x,0,46,115,115,92,'foot')
        m.box(x,0,98,87,87,12,'slate')
        m.girder((x,0,104),(x,0,749),46,47)
        for z in [126,412,690]:m.box(x,0,z,60,54,19,'iron')
        for i in range(6):m.box(x,0,125+i*24,53,53,10,'signal')
        for i in [-1,1]:
            for j in [-1,1]:m.cylinder((x+34*i,34*j,92),(x+34*i,34*j,110),4,'iron',6)
    for z in [132,405,670]:
        m.girder((-196,0,z),(196,0,z),22,23)
        if z<670:
            for side in [-1,1]:m.beam((side*192,0,z),(-side*192,0,z+261),13,13,'red')
    export(m,'IntakeLeg')
    m=Kit()
    for x in (-198,198):
        for z in (0,114):m.girder((x,-944,z),(x,944,z),31,29)
        for i in range(22):
            y=-935+85*i
            m.beam((x,y,6+102*(i%2)),(x,y+85,6+102*((i+1)%2)),12,13,'signal')
    m.box(0,0,16,390,1850,10,'slate')
    for x,r,k in [(-125,36,'lagoon'),(-44,23,'iron'),(25,29,'blue'),(119,42,'red')]:
        m.pipe((x,-960,64),(x,960,64),r,k,6)
    for y in range(-900,901,150):m.beam((-203,y,127),(205,y,127),17,12,'slate')
    for x in [-203,203]:
        m.rail((x,-883,133),(x,883,133))
        m.cable((x,-833,-15),(x,795,-20),112)
        m.cable((x,-833,-21),(x,588,-21),147,2.6)
    export(m,'IntakeTrestle')
    for i,name in enumerate(['Intake','Plant','Supplies','Exchange','Pressure','Trail','Toxic','Service']):
        m=Kit()
        notice(m,i,(0,0,0),196,97)
        for x in (-90,90):
            for z in (-42,42):m.cylinder((x,-2.5,z),(x,2.5,z),2.1,'slate',8)
        export(m,'Sign'+name)
    m=Kit()
    m.cylinder((0,0,-4),(0,0,89),32,'red',36)
    for z,k,h in ((0,'iron',3),(21,'enamel',5),(29,'iron',2),(61,'iron',2),(79,'enamel',5),(89,'slate',3)):
        m.cylinder((0,0,z),(0,0,z+h),33,k,36)
    m.cylinder((15,5,90),(15,5,95),5,'slate',12)
    for angle in range(0,360,90):
        v=math.radians(angle)
        base=(33*sin(v),-33*cos(v),47)
        direction=(cos(v),sin(v),0)
        m.placard(base,35,18,(1,1025,1022,510),axes=(direction,Z),key='enamels')
    export(m,'PressureDrum')
    m=Kit()
    m.box(0,0,0,204,58,8,'foot')
    for x in (-74,74):
        m.box(x,0,-12,37,72,24,'foot')
        m.box(x,0,4,52,67,4,'slate')
    export(m,'BarrierFeet')
    m=Kit()
    m.box(0,0,0,207,25,10,'slate')
    for j in range(16):
        for dim in (-1,1):
            m.beam((-100+j*12.6,13*dim,-4),(-92+j*12.6,13*dim,4),6.2,1,'signal')
    export(m,'BarrierCap')

if __name__=='__main__':
    printed_signs()
    split_panel('ImpactSlab',204,93,24,'foot','foot',(5,3))
    split_panel('Window',248,165,3.4,'pane','pane',(5,3))
    skins()
    intake()
    summary=dict(triangles=inventory,groups=fractures)
    (out/'yard.json').write_text(json.dumps(summary,indent=2))
    print(len(inventory),'meshes,',sum(inventory.values()),'source triangles')
