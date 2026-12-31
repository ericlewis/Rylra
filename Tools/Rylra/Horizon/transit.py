"""An enclosed double-ended inspection carriage and its weather shelters."""
from geometry import Kit, X,Y,Z,mul
from station import BRAND,DISTRICT,INSIGNIA,NUMBER,WARNING

def carriage():
    k=Kit()
    # Wide continuous fender, belly and insulated roof around three articulated cabins.
    for z,w,h,key in [(15,244,48,'carbon'),(39,297,23,'gasket'),(60,302,31,'shell'),
                       (213,301,37,'alloy'),(236,282,42,'shell'),(261,214,18,'gasket')]:
        k.pad((0,0,z),1870,w,h,key,76,4,(X,Y))
    for car in [-1,0,1]:
        x=car*584
        k.pad((x,0,145),568,301,163,'carbon',36,7,(X,Y))
        k.pad((x,0,140),553,316,113,'lens',44,5,(X,Y))
        for side in [-1,1]:
            y=side*158
            for j in [-2,-1,0,1,2]:
                cx=x+98*j
                k.pad((cx,y,141),88,101,9,'alloy',11,1.2,(X,Z))
                k.pad((cx,y+side*4,142),79,88,8,'glass',10,1,(X,Z))
                k.pad((cx,y+side*9,178),67,6,2,'ice',2,.4,(X,Z))
                k.pad((cx,y+side*9,107),76,8,2,'gasket',2,.4,(X,Z))
                k.box(cx,y+side*10,125,71,3,4,'alloy')
                k.pad((cx,y+side,77),94,10,8,'fire' if car==0 else 'arc',3,.5,(X,Z))
            k.pad((x,y+side*1.6,207),523,8,10,'arc',3,.8,(X,Z))
            k.placard((x,y+side*13,59),206,33,DISTRICT,axes=(mul(X,side),Z))
            for end in (-1,1):
                dx=x+end*272
                k.pad((dx,y,142),39,211,15,'shell',8,2,(X,Z))
                k.pad((dx,y+side*8,141),19,166,5,'carbon',3,.8,(X,Z))
                k.box(dx,y+side*11,119,8,4,73,'fire')
        k.pad((x,0,264),370,164,33,'alloy',24,4,(X,Y))
        for j in range(-3,4):k.box(x+46*j,0,283,23,129,7,'gasket')
    for e in (-1,1):
        k.pad((893*e,0,145),123,285,170,'shell',50,12,(X,Y))
        k.pad((925*e,0,164),95,264,86,'lens',38,4,(X,Y))
        k.pad((966*e,0,160),153,67,15,'carbon',11,2)
        k.placard((975*e,0,164),48,48,BRAND,axes=(mul(Y,-e),Z))
        for s in (-1,1):
            k.pad((954*e,s*84,80),78,31,18,'gasket',5,2)
            k.pad((964*e,s*84,80),58,15,9,'ice' if e==1 else 'fire',5,1)
            for x in (-870,-816,-751,751,816,870):
                k.box(x,136*s,5,53,58,51,'tool')
                k.box(x,167*s,12,45,5,10,'arc')
    k.export('Shuttle')

def platform():
    m=Kit()
    # Local zero is the guideway surface. The enclosure has a clear bore.
    m.pad((0,0,-146),3960,1220,166,'carbon',139,27,(X,Y))
    for side in (-1,1):
        y=side*566
        m.pad((0,y,-42),3710,530,74,'alloy',80,13,(X,Y))
        m.pad((0,side*845,-84),3880,124,104,'shell',21,8,(X,Y))
        m.pad((0,side*908,-62),3600,8,22,'arc',3,1,(X,Z))
        for x in range(-1650,1651,330):
            m.beam((x,745*side,-14),(x,616*side,504),91,116,'carbon')
            m.beam((x,805*side,-14),(x,676*side,504),43,63,'shell')
            m.beam((x,842*side,0),(x,716*side,491),17,22,'ice')
            m.box(x,832*side,-109,120,193,86,'copper')
        m.pad((0,y,490),3800,301,94,'carbon',73,9,(X,Y))
        m.pad((0,y,548),3975,414,63,'alloy',76,11,(X,Y))
        m.pad((0,769*side,522),3811,33,43,'fire',9,2,(X,Z))
        m.pad((0,792*side,417),1294,207,61,'gasket',31,6,(X,Z))
        m.placard((0,825*side,417),1164,183,DISTRICT,axes=(mul(X,side),Z))
        for e in (-1,1):
            m.pad((e*1540,774*side,190),183,436,33,'carbon',27,5,(X,Z))
            m.placard((e*1540,792*side,190),169,265,NUMBER,axes=(mul(X,side),Z))
            m.box(e*1540,791*side,39,143,12,25,'arc')
    for x in range(-1760,1761,320):
        m.pad((x,0,498),156,1330,68,'shell',27,5,(X,Y))
        m.box(x,0,457,46,1287,17,'ice')
    for x in [-1680,1680]:
        m.pad((x,0,-201),290,185,873,'alloy',42,8)
        for side in (-1,1):m.beam((x,0,-1120),(x,746*side,-144),125,84,'alloy')
    m.export('Terminal')

def trailhead():
    # A sight line from the intake to the timber trail. The light wells and
    # decals are visible from both sides of the opening.
    m=Kit()
    for s in (-1,1):
        y=286*s
        m.pad((0,y,18),86,90,36,'alloy',11,3,(X,Y))
        m.pad((0,y,137),57,269,58,'carbon',9,2)
        m.pad((0,y,129),63,159,69,'shell',9,2)
        m.pad((0,y,238),60,52,60,'copper',6,1.7)
        m.pad((0,y,257),64,20,64,'ice',5,1.1)
        for w in (-1,1):
            m.pad((36*w,y,133),41,125,7,'gasket',8,1.3)
            for i in range(4):
                z=100+23*i
                for q in (-1,1):
                    m.beam((w*40,y+14*q,z),(w*40,y,z+9),3.3,6,'fire' if i==3 else 'arc')
            m.cylinder((w*38,y,64),(w*40,y,64),3.45,'edge',6)
        m.beam((0,y,210),(0,s*183,289),27,22,'alloy')
        m.beam((0,y,223),(0,s*196,289),10,17,'ice')
    m.pad((0,0,295),653,35,62,'carbon',9,2.4)
    m.pad((0,0,313),670,12,77,'shell',5,1.5)
    m.pad((0,0,276),614,6,34,'arc',2,.5)
    for sign in (-1,1):
        m.pad((33*sign,0,287),170,72,14,'alloy',9,2.6)
        m.pad((42*sign,0,287),161,64,6,'gasket',8,1.3)
        for x,z,w in [(0,311,18),(0,301,27),(0,291,39)]:
            m.plate([(-w*.5,-16),(0,0),(w*.5,-16)],(46*sign,x,z),1.3,'arc',edge=.2)
        m.box(sign*46,0,270,1.5,5,18,'arc')
        for s in (-1,1):
            for i in range(3):
                m.beam((47*sign,s*(32+10*i),271),(47*sign,s*(40+10*i),302),1,4,'ice')
            m.pad((34*sign,s*194,300),132,5,8,'fire',1,.3)
    m.export('Trailhead')

if __name__=='__main__':
    carriage()
    platform()
    trailhead()
