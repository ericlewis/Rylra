"""Print the station sign atlas at native texture resolution using librsvg."""
from pathlib import Path
import subprocess
from math import cos,sin,tau

out=Path(__file__).resolve().parents[3]/'Saved/Horizon'
out.mkdir(parents=True,exist_ok=True)
navy='#071523'
cyan='#54ebff'
white='#eefbff'
amber='#ff8643'
blue='#1e5b79'
items=['<svg xmlns="http://www.w3.org/2000/svg" width="2048" height="2048" viewBox="0 0 2048 2048">']
def rect(x,y,w,h,c):
    items.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="{c}"/>')
def path(d,c,width=0):
    style=f'fill="none" stroke="{c}" stroke-width="{width}"' if width else f'fill="{c}"'
    items.append(f'<path d="{d}" {style}/>')
def txt(x,y,s,size,c,space=0,face='Avenir Next',weight=700):
    items.append(f'<text x="{x}" y="{y}" fill="{c}" font-size="{size}" font-weight="{weight}" letter-spacing="{space}" font-family="{face}">{s}</text>')
def circle(x,y,r,col,w=3):
    items.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="none" stroke="{col}" stroke-width="{w}"/>')
def logo(x,y,r,c):
    items.append(f'<g transform="translate({x},{y}) scale({r/100})">')
    path('M-87 52 L-34 -66 Q-30 -74 -19 -74 L35 -74 L-22 52Z M9 52 L46 -32 L83 52 H56 L46 32 L36 52Z',c)
    path('M-78 66 L85 66 M-91 78 L88 78',c,5)
    items.append('</g>')
def chevs(x,y,c,n):
    for i in range(n):
        a=x+28*i
        path(f'M{a},{y} l23,-43 h15 l-23,43Z',c)
def ring(x,y,R,accent):
    for r in (R,R*.71,R*.53,R*.23):
        circle(x,y,r,blue,4)
    for i in range(96):
        a=tau*i/96
        b=R*(1.14 if i%6==0 else 1.06)
        path(f'M{x+R*cos(a)} {y+R*sin(a)} L{x+b*cos(a)} {y+b*sin(a)}',accent if i%6==0 else blue,5 if i%6==0 else 3)
    for i in (0,1,2):
        a=i*tau/3
        u=a+.18
        v=a+1.88
        rad=R*.85
        path(f'M{x+rad*cos(u)} {y+rad*sin(u)} A{rad} {rad} 0 0 1 {x+rad*cos(v)} {y+rad*sin(v)}',amber if i==1 else accent,10)
    logo(x,y,R*.52,accent)
def sign(top,title,tag,code,accent):
    rect(6,top+4,1518,244,navy)
    rect(15,top+9,195,225,accent)
    logo(110,top+109,89,navy)
    rect(250,top+28,60,9,accent)
    txt(337,top+46,tag,32,accent,7)
    txt(249,top+203,title,135,white,3)
    rect(1225,top+26,6,195,blue)
    txt(1262,top+198,code,174,accent,-4)
    chevs(968,top+53,accent,7)
rect(0,0,2048,2048,navy)
sign(4,'INTAKE','SALT REACH    •    TIDAL ARRAY','03',cyan)
sign(268,'EXCHANGE','RELAY   /   TRADE DEPOT','01',amber)
sign(522,'HORIZON','UPLINK    /    TRANSMISSION','08',cyan)
sign(776,'QUAYSIDE','DEEP WATER   /   BERTH','02',amber)
# A calibrated tide gauge and analog plots, readable on larger foreground panels.
for top,title in [(1035,'HEAD PRESSURE'),(1550,'SALINITY')]:
    ring(260,top+248,192,cyan)
    txt(522,top+67,title,38,cyan,3)
    txt(510,top+188,'88.4' if top<1500 else '34.8',122,white)
    txt(822,top+174,'kPa' if top<1500 else 'PPT',48,amber)
    for i in range(26):
        h=63+round(37*sin(i*.38)+25*sin(i*.76))
        rect(520+17*i,top+351-h,11,h,cyan if i<18 else amber)
    txt(519,top+402,'LOCAL  /  INSTRUMENT  030',26,white,1)
    txt(519,top+453,'FEED    1  2  3    •    AUTO',25,cyan,2)
    rect(522,top+211,425,3,blue)
# Tracking insignia, sector number, short vertical fascia.
rect(1044,1044,468,469,amber)
logo(1278,1248,213,navy)
txt(1094,1472,'SALT REACH',47,navy,4)
ring(1277,1788,171,cyan)
rect(1550,8,483,1255,'#0b3446')
rect(1550,8,483,44,cyan)
txt(1580,136,'HORIZON',79,white)
txt(1585,197,'FIELD SERVICES',34,cyan,5)
for i in range(25):
    a=237+29*i
    path(f'M1550 {a} l170 -44 l313 88',blue,4)
ring(1791,576,194,cyan)
txt(1602,948,'TIDE',132,white,3)
txt(1602,1085,'NET',140,amber,5)
rect(1602,1132,370,7,cyan)
txt(1598,1209,'03  /  EAST PIER',35,cyan,2)
rect(1552,1290,480,740,amber)
txt(1590,1399,'ZONE',58,navy,22)
txt(1568,1750,'03',309,navy,-14)
rect(1591,1804,383,8,navy)
chevs(1591,1909,navy,13)
txt(1594,1983,'SALT REACH',43,navy,4)
items.append('</svg>')
(out/'Horizon.svg').write_text('\n'.join(items))
subprocess.run(['rsvg-convert',str(out/'Horizon.svg'),'-o',str(out/'T_Horizon.png')],check=True)
