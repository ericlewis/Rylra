"""Seaward district, orbital current collector and unmanned survey craft."""
from geometry import Kit, X, Y, Z, add, mul, cos, sin, tau, pi
from station import AD, BRAND, NUMBER, INTAKE, DISTRICT, WARNING, MARINE, INSIGNIA
from random import Random

def collector():
    m=Kit()
    def collar(x,r,w,d,k,n=168):
        m.hoop((x,0,0),r,w,d,k,n=n)
    def polar(a,r,x=0):
        return (x,r*cos(a),r*sin(a))
    def segment(x,r0,r1,a,b,t,k,n=6):
        m.band((x,0,0),r0,r1,a,b,t,k,n)
    # Outer frame: four service gaps reveal the tension chords through the ceramic shell.
    for x in (-271,281):
        collar(x,5680,218,215,'carbon')
        collar(x,5838,55,82,'copper')
        collar(x,5365,87,124,'alloy')
    collar(0,5690,54,488,'warning')
    collar(0,5230,183,504,'gasket')
    collar(-283,5160,67,54,'arc')
    collar(252,5160,67,54,'arc')
    for i in range(72):
        a=tau*i/72
        m.beam(polar(a,5430,-207),polar(a+.076,5760,207),68,62,'alloy')
        m.beam(polar(a,5760,-207),polar(a+.076,5430,207),68,62,'carbon')
        if i%9 not in (7,8):
            segment(0,5806,6045,a+.004,a+.081,808,'shell' if i%9 in (0,1,4) else 'alloy')
            segment(-416,5810,5989,a+.008,a+.072,48,'carbon')
            segment(-447,5847,5932,a+.015,a+.069,22,'fire' if i%9==5 else 'gasket')
        if i%3!=1:
            segment(-226,4900,5250,a+.003,a+.082,335,'alloy')
            segment(-420,4938,5199,a+.01,a+.076,76,'carbon')
            segment(-468,5050,5117,a+.014,a+.073,32,'arc')
        if i%9==0:
            # Radial clamps, brass hoist lugs, twin running lights.
            def pack(r,x,w,h,d,k,corner=62):
                m.pad(polar(a,r,x),w,h,d,k,corner,10,((0,-sin(a),cos(a)),(0,cos(a),sin(a))))
            pack(5560,0,768,1732,1026,'carbon')
            pack(5490,-486,542,1400,289,'shell')
            pack(5320,-665,371,833,149,'gasket')
            pack(5360,-749,161,667,41,'arc')
            pack(6360,-277,460,560,544,'copper')
            pack(6610,-297,338,185,571,'carbon')
            for s in (-1,1):
                m.cylinder(polar(a+s*.023,6420),polar(a+s*.022,7130),34,'alloy',12)
                m.cylinder(polar(a+s*.022,7130),polar(a+s*.022,7190),52,'warning',10)
            for s in (-1,1):m.beam(polar(a+s*.035,5800,-675),polar(a+s*.035,6030,-675),43,45,'ice')
    m.export('Collector')
    rotor=Kit()
    rotor.hoop((0,0,0),4560,101,132,'carbon',n=168)
    rotor.hoop((0,0,0),4420,33,62,'arc',n=168)
    for i in range(6):
        a=i*tau/6
        rotor.band((0,0,0),4514,4715,a,a+.70,305,'alloy',18)
        rotor.band((-167,0,0),4569,4634,a+.02,a+.59,46,'ice',14)
        rotor.band((-117,0,0),4294,4780,a+.63,a+.70,428,'copper',4)
        rotor.band((-345,0,0),4350,4716,a+.647,a+.68,55,'fire',4)
        for j in range(6):
            b=a+.746+j*.041
            rotor.beam(polar(b,4458),polar(b+.03,4775),73,56,'gasket')
    rotor.export('Inductor')

def anchor():
    m=Kit()
    m.cylinder((0,0,-3800),(0,0,112),2210,'carbon',16,1572)
    m.cylinder((0,0,110),(0,0,300),1815,'shell',16,1720)
    m.cylinder((0,0,250),(0,0,309),1590,'fire',16)
    for side in [-1,1]:
        a=(0,side*1010,307)
        b=(0,side*1715,3120)
        m.beam(a,b,915,762,'alloy')
        for s in [-1,1]:
            m.beam(add(a,(s*378,0,0)),add(b,(s*378,0,0)),232,961,'carbon')
            m.beam(add(a,(s*510,0,0)),add(b,(s*510,0,0)),45,96,'arc')
        m.beam((0,side*1040,500),(0,-side*1460,2016),224,304,'copper')
    m.pad((0,0,3110),4830,662,1360,'carbon',220,46)
    m.pad((-719,0,3110),2320,483,140,'gasket',141,30)
    m.placard((-799,0,3110),2031,331,DISTRICT)
    for i in (-1,1):
        m.pad((-694,1600*i,3120),676,409,254,'shell',80,28)
        m.box(-836,i*1645,3216,42,511,45,'fire')
    m.export('Cradle')

def tower():
    m=Kit()
    # Towers use the same 24 m footprint as the modular Fab curtain wall groups.
    m.pad((0,0,4450),2190,2220,9750,'carbon',217,42,(X,Y))
    m.pad((0,0,8940),1940,2610,1570,'alloy',226,34,(X,Y))
    m.pad((0,0,9580),1850,2540,220,'gasket',203,30,(X,Y))
    m.pad((0,0,9500),1865,2560,62,'arc',210,8,(X,Y))
    m.pad((0,0,9850),1580,2120,320,'shell',196,17,(X,Y))
    for j in range(4):
        a=j*tau/4
        n,t=(cos(a),sin(a),0),(-sin(a),cos(a),0)
        def at(x,y,z):return (x*n[0]+y*t[0],x*n[1]+y*t[1],z)
        for s in (-1,1):
            hi=9750 if j%2 else 10800
            m.pad(at(1126,s*1013,hi*.5),262,hi,224,'alloy',86,23,(t,Z))
            m.pad(at(1270,s*1013,hi*.5),155,hi-162,110,'shell',64,21,(t,Z))
            m.pad(at(1331,s*1013,hi*.5+300),55,hi-940,25,'carbon',15,5,(t,Z))
            for h in [2120,6900,8780]:
                m.box(*at(1348,s*1013,h),45,45,1003 if h==6900 else 588,'arc')
            m.cylinder(at(1137,s*1013,hi-152),at(1137,s*1013,hi+240),24,'carbon',8)
            m.cylinder(at(1137,s*1013,hi+240),at(1137,s*1013,hi+312),33,'warning',8)
        for z in (2820,5200,8390):
            m.pad(at(1160,0,z),2046,258,285,'carbon',80,20,(t,Z))
            m.pad(at(1301,0,z),1570,128,110,'alloy',50,11,(t,Z))
            for y in (-620,0,620):m.beam(at(1380,y-122,z),at(1380,y+122,z),44,30,'fire')
        # Backlit windows between the structural bands.
        for floor in range(1,28):
            z=floor*296
            if min(abs(z-k) for k in (2820,5200,8390))<213:continue
            m.pad(at(1123,0,z),1810,224,58,'glass',32,4,(t,Z))
            for t1 in (-580,0,580):m.beam(at(1158,t1,z-112),at(1158,t1,z+112),16,32,'gasket')
        if j%2==0:
            m.pad(at(1220,-390,7175),748,1930,198,'carbon',113,9,(t,Z))
            m.placard(at(1327,-390,7175),674,1719,AD,axes=(mul(t,-1),Z))
        m.box(*at(1175,0,9316),142,142,130,'fire')
        m.pad(at(1327,0,9030),1870,310,63,'gasket',75,13,(t,Z))
        m.placard(at(1365,0,9030),1510,245,DISTRICT,axes=(mul(t,-1),Z))
    m.cylinder((0,0,9733),(0,0,11179),180,'carbon',12,89)
    for s in (-1,1):
        for j in range(4):
            x=s*(170+81*j)
            m.cylinder((x,141,9890),(x,141,11430-j*421),19,'alloy',9)
            m.cylinder((x,141,11430-j*421),(x,141,11479-j*421),24,'warning',8)
    m.export('BreakwaterTower')

def transit():
    m=Kit()
    m.pad((0,0,0),565,294,4000,'carbon',79,18)
    for s in (-1,1):
        m.beam((-2000,s*269,44),(2000,s*269,44),67,102,'alloy')
        m.beam((-2000,s*297,22),(2000,s*297,22),47,26,'arc')
        m.beam((-2000,s*82,-145),(2000,s*82,-145),78,70,'gasket')
        for j in range(10):
            x=-1790+j*400
            m.pad((x,s*276,-42),390,97,98,'shell',21,7,(X,Z))
            m.box(x,s*327,-35,279,14,21,'gasket')
            if j%2==1:m.box(x,s*337,-35,138,7,10,'ice')
            m.box(x-168,s*332,-35,24,21,87,'copper')
        for j in range(21):
            m.box(-1990+j*199,s*239,211,12,12,158,'alloy')
        m.beam((-2000,s*239,285),(2000,s*239,285),17,12,'alloy')
    m.export('Skyway')
    m=Kit()
    m.pad((0,0,-105),1388,264,844,'alloy',82,30)
    for i in (-1,1):
        m.beam((0,0,-1250),(0,i*564,-163),365,164,'alloy')
        m.beam((-208,0,-1091),(-208,i*519,-163),55,44,'fire')
        m.pad((0,i*607,22),90,502,807,'carbon',28,11)
        m.box(-420,i*611,123,56,52,172,'arc')
    m.pad((0,0,-4265),488,8050,456,'alloy',185,39)
    m.box(-213,0,-4210,99,214,7920,'gasket')
    m.box(-267,0,-4030,31,46,7070,'arc')
    for z in range(-7200,-1380,680):m.box(0,0,z,568,568,88,'carbon')
    m.export('SkyPier')

def surveyor():
    m=Kit()
    # Forward sensor block and two ducted rotors. Rotor axis is local Z.
    m.pad((0,0,0),91,56,141,'carbon',15,6)
    m.pad((-19,0,14),82,118,52,'shell',16,6,(Y,X))
    m.pad((-12,0,-28),95,22,92,'copper',8,3)
    m.pad((-69,0,2),83,41,37,'gasket',13,3)
    m.dial(-92,0,2,19)
    for s in [-1,1]:
        m.pad((-87,s*29,2),8,21,5,'arc',3,.8)
        c=(0,s*105,0)
        m.beam((5,s*35,0),c,20,23,'alloy')
        m.hoop(c,58,14,24,'alloy',(X,Y))
        m.hoop((0,s*105,-12),57,12,7,'arc',(X,Y))
        m.hoop((0,s*105,12),57,13,7,'carbon',(X,Y))
        for j in range(5):
            a=j*tau/5
            m.beam((0,s*105,0),(52*cos(a),105*s+52*sin(a),1),6,5,'carbon')
            m.band(c,64,69,a,a+.36,16,'copper',6,(X,Y))
        m.cylinder((0,s*105,-16),(0,s*105,15),13,'gasket',18)
        m.cylinder((0,s*105,-19),(0,s*105,-16),8,'ice',18)
        m.beam((38,s*26,9),(90,s*39,49),10,19,'carbon')
        m.box(88,s*39,51,8,12,7,'warning')
        m.beam((24,s*18,-24),(52,s*48,-58),7,6,'alloy')
        m.beam((19,s*48,-58),(67,s*48,-58),8,6,'gasket')
        m.box(67,s*25,1,13,19,21,'lens')
        m.box(74,s*25,1,4,13,14,'fire')
    m.placard((-10,0,42),50,50,BRAND,axes=(X,Y))
    m.export('Surveyor')

if __name__=='__main__':
    collector();anchor();tower();transit();surveyor()
