"""Field electronics. The local -X face looks out of the wearer's back."""
from geometry import Kit, X,Y,Z,pi,tau,cos,sin
from station import BRAND,INSIGNIA,NUMBER

def battery():
    m=Kit()
    def plate(x,z,w,h,d,k,r=1):
        m.pad((x,0,z),w,h,d,k,r,min(.21,d*.22))
    # Contoured base nests against the issued hydration pack. Outer latches clamp
    # the inner float assembly. Mesh dimensions are real centimetres.
    plate(2.5,-.5,21,31,7.6,'gasket',3.5)
    plate(-.24,0,18.6,30,4.9,'alloy',2.2)
    plate(-2.5,1,15.4,26,.94,'carbon',2)
    plate(-3.1,2,12.1,25.8,.74,'tool',1.4)
    plate(-3.53,8.55,9.62,10.7,.64,'carbon',1.11)
    for s in (-1,1):
        def side(x,y,z,w,h,d,k,r=.8):
            m.pad((x,s*y,z),w,h,d,k,r,min(.115,d*.2))
        side(-1.7,8.45,1,2.2,23,2.9,'tool')
        side(-2.42,8.65,2,2.54,17.2,2.3,'shell')
        side(-3.69,8.65,3.95,1.52,11.8,.31,'carbon',.31)
        side(-3.88,8.65,6.3,.47,6.41,.17,'arc',.14)
        side(-3.96,8.65,1.03,.47,1.71,.17,'fire',.14)
        for i in range(4):
            side(-3.61,8.65,-3.25-i*.59,1.28,.31,.14,'alloy',.1)
        for z in (-11.88,11.69):
            side(-1.64,8.36,z,3.8,4.55,3.57,'carbon',.85)
            side(-3.39,8.31,z,2.92,3.04,.71,'copper',.5)
            m.cylinder((-3.86,8.32*s,z),(-3.99,8.32*s,z),.97,'alloy',10)
            m.cylinder((-3.95,8.32*s,z),(-4.07,8.32*s,z),.54,'gasket',6)
        for z in (-7.6,-4.6,-1.6,1.4):
            side(-3.69,5.01,z,.89,1.7,.39,'edge',.22)
        m.cylinder((.19,10.22*s,-9),(.19,10.22*s,12),1.05,'gasket',18)
        for z in (-8.66,-7.8,10.49,11.35):m.cylinder((.19,10.22*s,z),(.19,10.22*s,z+.39),1.2,'alloy',14)
        m.beam((.19,10.22*s,12),(1.1,8.31*s,14.84),1.21,1.54,'alloy')
    # Four ceramic sections and a recessed dial around the intake mark.
    for j in range(4):
        ang=j*pi/2
        m.band((-3.95,0,8.3),3.1,4.59,ang+.063,ang+pi/2-.032,.78,'alloy',13)
        m.band((-4.39,0,8.3),3.11,3.71,ang+.078,ang+pi/2-.049,.19,'arc' if j!=2 else 'fire',12)
        m.band((-4.37,0,8.3),3.99,4.45,ang+.061,ang+pi/2-.039,.14,'shell',12)
    m.cylinder((-4.043,0,8.3),(-3.72,0,8.3),2.99,'gasket',48)
    m.placard((-4.084,0,8.3),4.54,4.54,INSIGNIA)
    for j in range(32):
        t=tau*j/32
        m.cylinder((-4.54,4.285*sin(t),8.3+4.285*cos(t)),(-4.41,4.285*sin(t),8.3+4.285*cos(t)),.084,'tool',5)
    plate(-3.67,-2.87,8.1,12.3,.68,'alloy',1.16)
    plate(-4.09,-2.87,7.3,11.8,.36,'gasket',.77)
    # UV.x is the width across the instrument. UV.y is the live health threshold.
    m.placard((-4.31,0,-2.87),6.09,10.64,(0,0,2048,2048),key='reserve')
    plate(-3.55,-11.46,10.78,3.34,.87,'copper',.6)
    plate(-4.08,-11.46,9.88,2.36,.39,'carbon',.55)
    for i in range(9):
        yy=(i-4)*.9
        m.beam((-4.39,yy-.29,-11.99),(-4.39,yy+.29,-10.93),.28,.21,'alloy' if i>2 else 'ice')
    for z in (-14,14):
        plate(-2.1,z,9.1,1.47,2.6,'gasket',.47)
        m.cylinder((-2.4,-3.5,z),(-2.4,3.5,z),.51,'alloy',14)
    m.export('Lifeline')

def helmet():
    m=Kit()
    m.pad((1,0,0),13.3,5.7,3.23,'tool',1.03,.14)
    m.pad((-.64,0,0),12.7,5.1,.76,'alloy',.87,.14)
    m.pad((-1,0,0),11.89,3.81,.64,'gasket',.72,.1)
    for s in (-1,1):
        for i in range(3):
            m.pad((-1.39,s*(2.24+i),0),.72,2.43,.24,'ice' if i==0 else 'arc',.16,.04)
        m.cylinder((-1.54,s*5.31,0),(-1.39,s*5.31,0),.365,'copper',8)
        m.pad((.32,6.48*s,0),1.15,3.74,2.77,'gasket',.43,.08)
        m.pad((.32,6.57*s,0),.73,2.91,2.92,'shell',.25,.09)
    m.placard((-1.4,0,0),2.82,2.82,BRAND)
    m.export('VisorLink')

if __name__=='__main__':
    battery()
    helmet()
