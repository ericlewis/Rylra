"""Original tidal transfer station kit. Local X points up the service lane."""
from math import sin,cos,radians,tau,pi
from geometry import Kit, X, Y, Z, add, mul

INTAKE=(2,2,1532,260)
YARD=(2,274,1532,240)
DISTRICT=(2,526,1532,240)
WARNING=(2,782,1532,238)
DASH=(2,1034,1020,500)
BRAND=(1036,1034,492,500)
AD=(1542,4,500,1270)
NUMBER=(1542,1290,500,740)
MARINE=(2,1552,1020,484)
INSIGNIA=(1034,1552,494,484)

def intake():
    m=Kit()
    # A pair of armour shells encloses the existing bridge's open steelwork.
    for sign in (-1,1):
        def side(points):
            return [(sign*y,z) for y,z in points]
        def skin(x,profile,d,k,edge=2):
            m.plate(side(profile),(x,0,0),d,k,edge=edge,trim='alloy' if k=='shell' else k)
        for x in (-196,196):
            skin(x,[(744,15),(919,15),(972,308),(965,795),(711,793),(604,658),(748,426)],145,'carbon',5)
            skin(x,[(723,610),(761,521),(943,550),(932,871),(834,924),(616,893),(572,743)],194,'gasket',5)
            skin(x,[(748,34),(921,34),(951,218),(722,218)],188,'alloy',6)
            skin(x,[(759,224),(951,224),(944,428),(903,480),(786,468),(756,413)],162,'shell',5)
            skin(x,[(730,108),(950,108),(951,189),(743,189)],192,'copper',4)
            skin(x,[(710,469),(826,380),(832,658),(615,750),(576,637)],180,'carbon',3)
            m.beam((x,sign*733,450),(x,sign*557,685),101,84,'alloy')
            m.beam((x,sign*698,432),(x,sign*520,668),92,18,'arc')
            m.box(x,sign*731,310,84,11,210,'arc')
            m.box(x,sign*853,25,241,235,50,'carbon')
            m.box(x,sign*853,55,226,225,13,'copper')
            for a in (-1,1):
                front=x+a*103
                m.pad((front,sign*841,344),136,205,19,'carbon',16,4)
                m.pad((front+a*11,sign*841,358),105,139,13,'gasket',14,3)
                m.pad((front+a*21,sign*841,379),84,64,7,'lens',11,1)
                for j in range(3):m.box(front+a*23,sign*841,317-j*14,4,85,4,'ice' if j==0 else 'alloy')
                m.pad((front,sign*823,689),242,320,37,'shell',45,6,trim='alloy')
                m.pad((front+a*20,sign*793,676),135,211,21,'gasket',27,4)
                m.pad((front+a*35,sign*793,675),96,188,14,'carbon',16,2)
                for j in range(7):m.box(front+a*44,sign*793,609+j*21,7,83,6,'arc' if j in [1,2,3,4,5] else 'alloy')
                m.pad((front+a*27,sign*905,695),26,204,15,'copper',7,1)
                m.box(front+a*37,sign*907,716,5,9,125,'ice')
            for j in range(7):
                m.box(x,sign*973,235+39*j,134,37,18,'carbon')
            m.hazard(x-106,sign*841,147,11,15,38,'gasket')
            m.fasteners(x-123,sign*823,689,189,253,4)
            if x<0:m.placard((-322,sign*841,381),57,57,BRAND)
        m.pad((0,sign*840,805),466,206,252,'carbon',32,8,axes=(X,Z))
        m.pad((0,sign*840,568),288,134,140,'gasket',28,5,axes=(X,Z))
        for dx in [-94,-42,10,62]:
            m.cylinder((dx,sign*795,60),(dx,sign*795,564),18,'copper' if dx==-42 else 'carbon')
            for z in (88,261,456,554):
                m.cylinder((dx,sign*795,z-5),(dx,sign*795,z+5),22,'alloy',12)
        m.pad((0,sign*848,896),566,62,307,'alloy',21,5,(X,Z))
        m.box(0,sign*994,892,490,17,13,'arc')
        # Shoulder fins and scanner bars.
        for j in range(3):
            y=sign*(955+23*j)
            m.beam((-184+j*21,y,620),(27+j*21,y,1020-j*50),19,39,'alloy')
            m.box(27+j*21,y,1015-j*50,32,21,12,'fire')
        skin(-276,[(430,653),(652,610),(936,871),(920,923),(519,923),(362,764)],80,'carbon',4)
        skin(-324,[(482,700),(692,700),(824,858),(797,877),(530,877),(433,799)],28,'alloy',3)
        for k in range(6):
            y=sign*(474+k*30)
            m.beam((-345,y,718),(-345,y+sign*95,847),15,17,'gasket')
        skin(-300,[(450,665),(573,615),(713,433),(754,446),(615,668),(452,699)],42,'shell',3)
        m.beam((-327,sign*468,676),(-327,sign*580,641),7,11,'ice')
        m.beam((-327,sign*580,641),(-327,sign*722,449),7,11,'arc')
        m.box(-302,sign*598,907,38,54,52,'copper')
        m.box(-330,sign*598,907,20,43,13,'fire')
    # Hollow segmented overpass. A large, readable backlit identity is part of the model.
    m.pad((0,0,775),1765,137,544,'carbon',31,5)
    m.pad((-271,0,751),1620,118,50,'gasket',23,6)
    for s in (-1,1):
        for j in range(7):
            y=s*(295+j*79)
            m.pad((-306,y,748),72,97,54,'shell' if j%4 else 'copper',10,2)
            m.box(-335,y,728,5,52,11,'gasket')
            m.box(-338,y,728,3,39,5,'ice')
        m.beam((-304,s*41,674),(-304,s*471,674),15,14,'arc')
        m.beam((-303,s*284,851),(-303,s*601,851),11,10,'fire')
    for j in range(-5,6):
        m.pad((0,120*j,696),110,485,22,'alloy',11,2,(Y,X))
        for xx in [-220,146]:m.box(xx,120*j,682,32,87,6,'ice' if abs(j)<4 else 'arc')
    m.pad((-315,0,774),639,174,62,'alloy',32,6)
    m.pad((-351,0,774),623,160,21,'gasket',28,3)
    m.placard((-363,0,774),568,98,INTAKE)
    for s in [-1,1]:
        for z in (711,837):m.box(-364,260*s,z,4,68,5,'arc')
    m.export('Lock03')

def silo():
    m=Kit()
    for z,r,w,h,k in [(115,327,53,82,'carbon'),(162,337,17,12,'fire'),(563,322,31,48,'carbon'),
                       (875,340,48,144,'carbon'),(984,335,67,56,'shell'),(1019,340,30,12,'arc'),
                       (1043,340,32,27,'carbon'),(914,365,16,14,'fire'),(688,327,22,16,'arc')]:
        m.hoop((0,0,z),r,w,h,k,(X,Y),72)
    for j in range(20):
        a=j*tau/20
        n=(cos(a),sin(a),0);t=(-n[1],n[0],0)
        def pt(r,z):return (n[0]*r,n[1]*r,z)
        for z,h in [(381,358),(774,162)]:
            m.band((0,0,z),318,328,a-.148,a+.148,h,'shell' if j%5<2 else 'alloy',6,(X,Y))
        m.band((0,0,637),311,327,a-.144,a+.144,47,'lens',7,(X,Y))
        if j%4:
            m.pad(pt(330,394),29,306,14,'carbon',9,2,(t,Z))
            m.pad(pt(339,415),11,216,7,'arc' if j%2 else 'gasket',4,1,(t,Z))
        else:
            m.pad(pt(333,460),86,613,34,'carbon',27,4,(t,Z))
            m.pad(pt(355,557),54,359,20,'copper',13,3,(t,Z))
            for k in range(5):m.beam(add(pt(372,421+k*33),mul(t,-21)),add(pt(372,421+k*33),mul(t,21)),7,10,'gasket')
            m.cylinder(pt(324,940),pt(324,1146),9,'alloy')
            m.cylinder(pt(324,1146),pt(324,1166),10,'warning')
        m.band((0,0,922),363,378,a-.13,a+.13,45,'alloy',5,(X,Y))
    m.export('Condenser')

def pylon():
    m=Kit()
    m.pad((0,0,20),87,74,39,'alloy',8,4,(X,Y))
    m.pad((0,0,117),52,184,58,'carbon',15,5)
    m.pad((-29,0,115),39,152,10,'gasket',9,2)
    m.pad((-36,0,149),20,59,6,'arc',7,1)
    m.pad((-35,0,96),22,27,6,'copper',5,1)
    m.dial(-40,0,96,8)
    for i in range(4):m.box(-35,0,68-i*6,3,25,2,'alloy')
    for s in (-1,1):m.pad((0,27*s,119),28,141,9,'shell',9,2,(X,Z))
    m.pad((0,0,209),64,30,69,'copper',7,2)
    m.pad((0,0,225),64,12,68,'arc',5,2)
    m.pad((0,0,237),64,13,69,'alloy',5,2)
    m.hazard(-45,0,24,6,10,17,'gasket')
    m.export('Guidepost')

def road():
    m=Kit()
    for side in (-1,1):
        y=side*170
        m.pad((0,y,0),460,43,2.2,'carbon',8,.8,(X,Y))
        m.box(0,y+side*16,1.4,451,2,.65,'alloy')
        for i in range(5):
            x=-184+92*i
            m.pad((x,y-side*11,1.3),88,6,1,'arc',2,.25,(X,Y))
            m.pad((x,y+side*3,1.4),86,15,1.3,'alloy' if i else 'copper',3,.25,(X,Y))
            for t in (-1,1):
                m.cylinder((x+34*t,y+side*3,1.8),(x+34*t,y+side*3,2.3),1.9,'gasket',6)
        for i in (0,1,2):
            m.beam((-176+i*15,y-side*33,1.1),(-158+i*15,y-side*51,1.1),5.1,.8,'ceramic')
        m.beam((78,y-side*38,1.1),(138,y-side*38,1.1),4,1,'fire')
        for i in range(3):
            m.box(86+20*i,y-side*31,1.1,8,3,1,'ceramic')
    for x in (-200,32):
        for s in (-1,1):m.beam((x,s*9,.85),(x+10,0,.85),2,1,'ice')
    m.export('Lane')

def kiosk():
    m=Kit()
    for z,k,w,d in [(225,'carbon',899,92),(269,'shell',926,28),(252,'arc',892,7),(188,'gasket',882,25)]:
        m.pad((0,0,z),w,d,69,k,min(21,d*.26),2)
    for j in range(-4,5):
        m.pad((-8,93*j,179),88,98,9,'alloy',9,1,(Y,X))
        m.box(-11,93*j,172,16,63,4,'ice')
        for s in [-1,1]:m.box(5,93*j,272,79,6,31,'carbon')
    m.pad((-32,0,227),553,100,34,'gasket',17,3)
    m.placard((-51,0,227),496,79,YARD)
    for s in (-1,1):
        y=385*s
        m.pad((0,y,109),95,220,56,'shell',14,3)
        m.pad((-27,y,116),83,222,26,'carbon',10,2)
        m.pad((-39,y,117),72,169,9,'gasket',9,1)
        m.placard((-45,y,118),61,154,AD)
        m.hazard(-41,y,19,6,10,14,'copper')
        m.pad((-36,y,215),90,53,14,'gasket',4,1)
        m.box(-46,y,214,5,69,6,'fire')
        m.pad((-48,y-49*s,118),7,144,5,'arc',3,.7)
    m.export('Exchange')

def console():
    m=Kit()
    m.pad((0,0,9),111,84,18,'carbon',11,3,(X,Y))
    m.pad((0,0,72),65,125,77,'alloy',17,5)
    m.pad((-38,0,63),47,92,9,'carbon',11,1)
    m.hazard(-45,0,48,5,7,18)
    m.pad((-44,0,91),26,7,6,'fire',3,.5)
    m.pad((0,0,160),145,94,29,'carbon',19,4)
    m.pad((-15,0,160),136,82,8,'shell',12,2)
    m.pad((-22,0,160),121,68,9,'gasket',7,1)
    m.placard((-27,0,160),112,55,DASH)
    m.fasteners(-21,0,160,125,59,2)
    for j in range(8):m.box(-26,-47+j*11,123,5,7,2,'arc' if j<5 else 'alloy')
    for s in (-1,1):
        m.pad((0,71*s,161),13,47,42,'gasket',4,2)
        m.box(-21,71*s,161,5,5,32,'ice')
    m.export('Telemetry')

if __name__=='__main__':
    intake();silo();pylon();road();kiosk();console()
