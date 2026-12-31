"""Field tools and energy cases for the station. Tool origin is the axis of its rotating head."""
from geometry import Kit, X,Y,Z, cos,sin,tau,pi
from station import BRAND, INSIGNIA, DASH

def grip(m):
    # Woven grip, protective sleeve, recessed charge indicator and tether at the heel.
    m.cylinder((0,0,-54),(0,0,4.4),1.63,'tool',24,1.80)
    m.cylinder((0,0,-51),(0,0,-22),1.83,'gasket',28)
    for i in range(27):
        z=-50+i*1.03
        m.cylinder((0,0,z),(0,0,z+.74),1.89,'tool' if i%6==0 else 'gasket',22,1.96)
    for z in (-53,-50,-24,-20,-12,-7,-4,4.2):
        m.cylinder((0,0,z),(0,0,z+.63),2.06,'copper' if z in [-53,-24,-12,-4,4.2] else 'alloy',12)
    for side in [-1,1]:
        s=side
        m.pad((0,1.54*s,-14.1),2.2,14,.81,'shell',.45,.09,(X,Z))
        m.pad((0,1.99*s,-14.1),1,10,.17,'carbon',.3,.06,(X,Z))
        m.pad((0,2.12*s,-12.5),.32,6,.11,'arc',.15,.04,(X,Z))
        m.pad((1.61*s,0,-13),2.72,13,.64,'alloy',.71,.14)
        m.pad((1.98*s,0,-13),1.93,11,.25,'gasket',.44,.12)
        for i in range(6):m.pad((2.17*s,0,-10.7-i*.75),1.05,.46,.15,'arc' if i<5 else 'lens',.11,.04)
        for z in (-8.7,-17.4):
            m.cylinder((2.03*s,0,z),(2.22*s,0,z),.39,'edge',8)
            m.cylinder((2.22*s,0,z),(2.25*s,0,z),.24,'gasket',6)
    m.hoop((0,0,-55.3),1.6,.7,1.4,'alloy',n=18)

def head(m):
    m.pad((0,0,0),6.2,9.7,5.2,'tool',1.4,.37,trim='edge')
    for s in [-1,1]:
        m.pad((2.64*s,.03,-.3),5.6,8.6,.77,'copper',.87,.16,trim='alloy')
        m.pad((3.14*s,.12,.36),4.7,6.6,.49,'carbon',1.06,.10)
        for i in range(4):
            m.cylinder((s*3.3,0,.30),(s*3.49,0,.30),1.96,'gasket',36)
            m.band((s*3.51,0,.3),1.32,1.70,i*pi/2+.115,(i+1)*pi/2-.115,.12,'arc',14)
        m.hoop((s*3.51,0,.3),2.01,.18,.21,'edge',n=36)
        m.cylinder((s*3.44,0,.30),(s*3.65,0,.30),1.12,'alloy',16)
        m.cylinder((s*3.64,0,.30),(s*3.70,0,.30),.79,'gasket',6)
        m.cylinder((s*3.70,0,.30),(s*3.75,0,.30),.31,'fire',8)
        for i in (-1,1):
            for z in (-3.46,3.14):
                m.cylinder((3*s,1.81*i,z),(3.53*s,1.81*i,z),.26,'edge',8)
                m.cylinder((3.5*s,1.81*i,z),(3.56*s,1.81*i,z),.13,'gasket',6)
    m.pad((0,0,4.61),5.8,4.9,1.,'alloy',.75,.18,(X,Y))
    m.pad((0,0,5.15),3.81,2.55,.25,'gasket',.34,.10,(X,Y))
    for i in (-1,0,1):m.box(i*.94,0,5.36,.56,1.6,.18,'arc')

def hatchet():
    m=Kit()
    grip(m)
    # Split shell around a narrow open truss. The front bevel is a separate reflective insert.
    m.plate([(-18.1,7.8),(-12.9,6.5),(-9.9,3.2),(-9.4,-5.7),(-13,-9.1),(-18.6,-10.4),(-19.9,-3.2)],
            (0,0,0),1.72,'edge',edge=.42)
    for sign in (-1,1):
        def plate(profile,x,d,k,bevel=.08):
            m.plate(profile,(x*sign,0,0),d,k,edge=bevel)
        plate([(-16.9,7.05),(-9.7,5.7),(-4.7,4.4),(-6,-3.4),(-12.8,-8.71),(-17.35,-9.73),(-18.41,-3.18)],.87,.57,'tool')
        plate([(-15.7,5.78),(-8.5,4.82),(-4.9,3.5),(-6.26,-2.82),(-12.6,-7.78),(-16.09,-8.4),(-17.4,-3.23)],1.19,.35,'shell')
        plate([(-14.42,4.42),(-7.26,3.35),(-7.03,-5.1),(-14.9,-5.65),(-16.1,-3.)],1.43,.31,'carbon')
        plate([(-15.45,-5.64),(-11.9,-5.23),(-12.4,-6.5),(-14.1,-7.1)],1.45,.17,'copper')
        for a,b in [((-16.7,5.8),(-18.03,-3.21)),((-18.03,-3.21),(-17.15,-8.72))]:
            m.beam((sign*1.24,*a),(sign*1.24,*b),.19,.28,'arc')
        for j in range(4):
            m.beam((sign*1.65,-8.8+j*.76,1.34),(sign*1.65,-9.5+j*.76,-1),.29,.4,'gasket')
        m.plate([(-10.23,4.23),(-2,4.1),(-2,1.86),(-9.,1.86)],(sign*1.89,0,0),.93,'alloy',edge=.15)
        m.plate([(-10.25,-4.91),(-2,-2.63),(-2,-1.73),(-11.52,-2.23)],(sign*1.85,0,0),1.21,'copper',edge=.18)
        for j in range(4):
            m.box(sign*2.44,-8.91+j*1.27,3,.18,.69,.21,'ice')
        m.box(sign*2.51,-6.07,-2.86,.21,3,.31,'gasket')
    m.placard((-1.72,-12.2,.42),4.49,4.49,BRAND)
    m.pad((0,-5.7,2.6),7,3.17,3.4,'carbon',.6,.27)
    m.pad((0,-6.24,-3.2),7.4,2.0,3.54,'tool',.57,.21)
    m.pad((0,4.63,.3),6.6,6.8,4.27,'carbon',1.3,.34,trim='edge')
    m.pad((0,7.57,.32),1.25,6.88,5.23,'shell',.36,.18)
    m.pad((0,8.51,.32),1.16,6,4.63,'gasket',.36,.14)
    for j in range(4):m.box(-2.22,4.9,2.21-j*1.2,.22,2.44,.45,'fire' if j==0 else 'alloy')
    head(m)
    m.export('Hatchet')

def borer():
    m=Kit()
    grip(m)
    for s in [-1,1]:
        def side(poly):return [(y*s,z) for y,z in poly]
        length=1.04 if s<0 else .78
        m.plate(side([(1,3.56),(10*length,3.5),(18*length,1.53),(16*length,-1.52),(1,-2.64)]),
                (0,0,0),3.8,'carbon',edge=.34,trim='edge')
        m.plate(side([(13*length,2.35),(20*length,.96),(24*length,-1.3),(28*length,-4.88),(17*length,-1.62),(13*length,-1.44)]),
                (0,0,0),2.15,'edge',edge=.38)
        for q in [-1,1]:
            m.plate(side([(3,3.15),(11*length,3.01),(15*length,1.72),(13*length,-1.37),(4,-1.71)]),
                    (q*1.96,0,0),.75,'shell',edge=.14)
            m.pad((2.4*q,7*s,.76),5.42,2.61,.63,'gasket',.73,.11)
            for i in range(3):
                m.box(2.75*q,s*(5.4+i*1.52),.76,.14,.82,1.18,'arc')
            m.beam((1.19*q,s*16*length,.2),(1.19*q,s*23*length,-1.55),.22,.32,'arc')
        m.pad((0,13*length*s,.44),1.81,5.65,5.15,'copper',.47,.22)
        m.pad((0,15*length*s,.32),.62,5.1,4.6,'alloy',.18,.16)
    head(m)
    m.export('Borer')

if __name__=='__main__':
    hatchet();borer()
