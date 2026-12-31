"""Sealed field supplies and the induction beacon visible through the tree line."""
from geometry import Kit,X,Y,Z,pi,tau,cos,sin,mul,add
from station import WARNING,INSIGNIA,BRAND,NUMBER

def cache():
    m=Kit()
    # Origin at the ground. A deep skirt lets the sealed box sit on irregular terrain.
    for z,w,h,d,k in [(-4,104,16,73,'carbon'),(7,116,14,81,'alloy'),(31,105,43,72,'tool'),
                      (52,106,4,74,'gasket'),(56,114,6,79,'copper'),(64,109,12,75,'shell')]:
        m.pad((0,0,z),d,w,h,k,7,min(1.2,h*.3),(X,Y))
    for y in (-44,44):
        m.pad((0,y,41),81,13,65,'alloy',2.1,1.5,(X,Y))
        m.pad((0,y,74),72,9,3,'gasket',2,.7,(X,Y))
        for s in (-1,1):
            m.pad((s*41,y,30),12,35,4,'gasket',1,.5)
            m.pad((s*43,y,53),10,17,6,'carbon',.95,.5)
            m.box(s*46,y,54,1.9,6,6,'fire')
            for dz in range(5):
                m.box(s*44,y,18+dz*5,1,9,2,'edge')
    for s in (-1,1):
        for y in [-52,52]:
            for z in [9,65]:
                m.pad((s*34,y,z),17,17,16,'carbon',3,1.1)
                m.cylinder((s*42,y,z),(s*43,y,z),3,'edge',12)
                m.cylinder((s*43,y,z),(s*43.4,y,z),1.6,'gasket',6)
        m.pad((s*37,0,32),65,34,4,'alloy',3.5,.7)
        m.pad((s*40,0,32),59,29,3,'gasket',3,.5)
        m.placard((s*42,0,32),22,22,BRAND,axes=(mul(Y,-s),Z))
        for t in (-1,1):
            m.placard((s*42,t*19,32),9.5,24,(0,0,2048,2048),axes=(mul(Y,-s),Z),key='reserve')
            m.beam((t*23,s*56,40),(t*19,s*64,41),4,5,'edge')
        m.beam((-19,s*64,41),(19,s*64,41),5,5,'gasket')
        m.pad((0,s*54,23),40,9,3,'carbon',2,.5,(X,Z))
        m.box(0,s*56,23,32,2,4,'arc')
    m.pad((0,0,71),55,60,4,'carbon',4,.8,(X,Y))
    m.placard((0,0,73.1),48,48,INSIGNIA,axes=(Y,X))
    for s in (-1,1):
        m.pad((s*32,0,72),4,56,4,'gasket',1,.45,(X,Y))
        m.pad((s*32,0,74.2),2,49,1,'ice',.4,.1,(X,Y))
    m.export('Supply')

def mast():
    m=Kit()
    m.cylinder((0,0,-109),(0,0,67),102,'carbon',12,83)
    m.cylinder((0,0,52),(0,0,77),98,'copper',12)
    m.cylinder((0,0,75),(0,0,130),86,'alloy',12,57)
    m.cylinder((0,0,111),(0,0,875),25,'tool',16,16)
    for side in (-1,1):
        y=58*side
        m.beam((0,y,90),(0,y,484),32,27,'alloy')
        m.beam((0,y,480),(0,y*.43,544),23,18,'carbon')
        m.beam((-18,y,136),(-18,y,461),7,7,'arc')
        for i in range(5):m.beam((0,y,i*70+155),(0,0,i*70+195),18,13,'gasket')
        m.pad((0,y,227),50,126,55,'shell',11,3)
        m.placard((-30,y,227),49,81,NUMBER)
    for z in [142,460,541,875,930]:
        m.cylinder((0,0,z),(0,0,z+10),42,'edge',12)
        m.cylinder((0,0,z+10),(0,0,z+17),36,'fire',12)
    m.cylinder((0,0,800),(0,0,1380),15,'alloy',12,8)
    m.cylinder((0,0,941),(0,0,1333),18,'arc',10)
    m.cylinder((0,0,1375),(0,0,1400),13,'warning',12)
    for angle in [-.8, .8]:
        a=(cos(angle), sin(angle),0)
        m.hoop((0,0,708),133,22,28,'carbon',(a,Z),64)
        for i in range(3):
            start=tau*i/3
            m.band((0,0,708),139,154,start,start+1.86,31,'shell',22,(a,Z))
            m.band((0,0,708),152,157,start+.07,start+1.81,36,'fire',24,(a,Z))
            m.band((0,0,708),117,123,start+.1,start+1.78,29,'arc',22,(a,Z))
    m.export('LinkMast')

def apron():
    m=Kit()
    # Cast edge under a modular deck. The upper face is 18 cm above the survey point.
    m.pad((132,0,-16),663,686,52,'carbon',142,5,(X,Y))
    m.pad((132,0,9),674,699,12,'alloy',146,3,(X,Y))
    m.pad((132,0,15.1),652,681,4,'gasket',138,1,(X,Y))
    for i in range(-3,4):
        for j in range(-3,4):
            if abs(i)+abs(j)>5:continue
            x,y=132+i*92,j*92
            m.pad((x,y,17.3),90,90,1.4,'tool' if i%2 else 'alloy',4,.4,(X,Y))
            for side in (-1,1):
                m.cylinder((x+36,y+36*side,17.91),(x+36,y+36*side,18.85),1.7,'edge',8)
                m.cylinder((x-36,y+36*side,17.91),(x-36,y+36*side,18.85),1.7,'edge',8)
    for s in (-1,1):
        m.box(130,333*s,17,369,13,3,'fire')
        m.beam((-60,331*s,17),(-185,194*s,17),11,4,'copper')
        m.beam((318,331*s,17),(449,194*s,17),11,4,'copper')
        m.box(-190,125*s,18,9,124,3,'arc')
        for i in range(6):
            m.beam((-174,90*s+i*13*s,19),(-143,(96+i*13)*s,19),4,2,'ceramic')
        # Cable guards and bollards frame the approach.
        for x in [-32,150,331]:
            m.pad((x,s*314,39),40,41,44,'carbon',6,1,(X,Y))
            m.cylinder((x,s*314,58),(x,s*314,107),12,'shell',12)
            m.cylinder((x,s*314,93),(x,s*314,101),12.4,'fire',12)
            m.cylinder((x,s*314,106),(x,s*314,112),13,'alloy',12)
        m.beam((-32,s*314,70),(150,s*314,65),6,6,'copper')
        m.beam((150,s*314,65),(331,s*314,70),6,6,'copper')
        m.beam((-32,s*314,95),(331,s*314,95),8,6,'alloy')
        for i in range(4):
            m.beam((-166+i*26,0,19),(-178+i*26,s*21,19),4,2,'ice')
    m.pad((407,0,94),61,395,152,'alloy',26,2,(X,Y))
    m.pad((400,0,178),80,425,30,'shell',14,2,(X,Y))
    m.box(357,0,170,8,360,11,'arc')
    m.export('Apron')

if __name__=='__main__':
    cache();mast();apron()
