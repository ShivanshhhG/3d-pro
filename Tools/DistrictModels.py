"""Build centimetre-scale meshes for the district. Run with Python, numpy and the CC0 base.obj as argument."""
import math,sys,struct
from pathlib import Path
import numpy as np
from math import sin,cos,pi
out=Path(__file__).resolve().parents[1]/'Content/District'
faces=[]
def face(a,b,c,color):
    faces.append((a,b,c,color))
def loft(rows,col,n=16,axis=2,power=1):
    # rows describe an ellipse swept along a principal axis
    rings=[]
    for x,y,z,a,b in rows:
        def f(v):return math.copysign(abs(v)**power,v)
        rings.append([np.array((x,y,z))+np.roll([a*f(cos(2*pi*i/n)),b*f(sin(2*pi*i/n)),0],axis+1) for i in range(n)])
    for l,h in zip(rings,rings[1:]):
        for i in range(n):
            face(l[i-1],l[i],h[i],col);face(l[i-1],h[i],h[i-1],col)
    for r in [rings[0][::-1],rings[-1]]:
        for i in range(1,n-1):face(r[0],r[i],r[i+1],col)
def oval(x,y,z,a,b,c,col,n=12,p=1):
    loft([(x,y,z+c*sin(t),a*cos(t),b*cos(t)) for t in np.linspace(-1.48,1.48,8)],col,n,power=p)
def bar(x,y,z,a,b,c,col):
    loft([(x,y,z-c,a,b),(x,y,z+c,a,b)],col,12,power=.12)
def save(name):
    v={}
    idx=[]
    for a,b,c,col in faces:
        for p in (a,c,b):
            k=tuple(np.round(p,4))+(col,)
            idx.append(v.setdefault(k,len(v)))
    with open(out/(name+'.street'),'wb') as file:
        file.write(struct.pack('<II',len(v),len(idx)))
        for x,y,z,col in v:file.write(struct.pack('<fffI',x,y,z,col))
        file.write(np.array(idx,'<u4').tobytes())
    faces.clear()

black=0x131822
chrome=0xa3b5c1
glass=0x213949
for j,color in enumerate([0xe4ecef,0xf4a018,0xb61730,0x195485]):
    high=[0,8,-8,20][j]
    # Car travels along +Y. Subtle shoulder line, rocker panels and separate glasshouse.
    loft([(0,y,z,r,w) for y,z,r,w in [(-213,63,19,71),(-206,63,31,88),(-165,64,35,92),(-100,62,35,90),(70,63,34,90),(139,61,33,93),(188,56,27,89),(212,51,17,78)]],color,32,1,.42)
    loft([(0,-21,89,86,151),(0,-22,99,82,143),(0,-31,131+high,69,84),(0,-30,135+high,63,74)],glass,28,2,.37)
    loft([(0,-30,132+high,70,85),(0,-30,138+high,65,80),(0,-28,141+high,53,68)],color,28,2,.4)
    bar(0,211,49,54,2,11,black)
    for z in [44,50,56]:bar(0,214,z,48,1,.65,chrome)
    bar(0,-215,59,22,1,6,0xdfdfd5)
    for s in (-1,1):
        loft([(s*85,-25,91,3,6),(s*69,-25,135+high,3,6)],black)
        bar(s*89,0,34,3,91,4,black)
        bar(s*87,0,92,2,117,1.5,chrome)
        oval(s*93,70,103,11,9,5,color)
        for y in (-89,0):bar(s*90,y,79,1.5,10,1.6,chrome)
        for y in (-135,135):
            def wheel(r,w,mat,offset):
                loft([(s*offset-w,y,34,r,r),(s*offset+w,y,34,r,r)],mat,32,0)
            wheel(34,12,0x101218,85);wheel(24,1,chrome,97);wheel(20,1,black,98);wheel(7,1,chrome,99)
            for k in range(7):
                t=k*2*pi/7
                oval(s*100,y+13*cos(t),34+13*sin(t),1,4,4,chrome,8)
        oval(s*65,206,65,20,8,7,0xccfaff)
        oval(s*65,-209,76,21,6,6,0xff161e)
    if j==3: bar(0,-173,101,72,7,4,black)
    if j==1:bar(0,-25,153,23,12,6,0xffe4ad)
    save('Car'+str(j))
v=[]; head=[]
for l in open(sys.argv[1]):
    if l.startswith('v '):
        x,z,y=map(float,l.split()[1:]);v.append((x*10,y*10,160+(z-7.28)*10))
    if l.startswith('g '):group=l.split()[1]
    if l.startswith('f ') and group=='body':
        vs=[v[int(i.split('/')[0])-1] for i in l.split()[1:]]
        if min(p[2] for p in vs)>147:
            for i in range(1,len(vs)-1):head.append((vs[0],vs[i+1],vs[i]))
for i,(coat,skin,hair) in enumerate([(0xac4428,0xd69770,0x39251c),(0x14736d,0x854937,0x171420),(0xd7a04c,0xe7b98d,0x653324),(0x414968,0xab7151,0x211925)]):
    for tri in head:face(*tri,skin)
    oval(0,2,145,5,5,10,skin)
    for s in [-1,1]:
        oval(s*3.1,12.6,160,1.18,1.24,1.15,0xfff4ef)
        oval(s*3.1,13.8,160,.59,.24,.64,black)
        oval(s*3.3,13.2,162,2,.5,.38,hair)
    oval(0,14.7,154.6,1.85,.55,.48,0x894742)
    oval(0,1,167,8.3,10,6.9,hair)
    oval(0,-3,162,8.5,7,10,hair)
    if i%2: oval(0,-5,151,9.6,6.8,16,hair)
    if i==2: oval(0,2,169,9,11,6,coat);oval(0,12,166,8,8,1,coat)
    loft([(0,0,74,20,15),(0,0,96,17,13),(0,1,121,20,14),(0,0,133,21,12),(0,0,141,7,8)],coat)
    bar(0,13,109,.6,1,25,black)
    oval(0,-12,114,14,8,21,black if i%2 else 0x605046,p=.6)
    save('Walker'+str(i))
    loft([(0,0,-30,5,6),(0,0,-9,7,7),(0,0,0,6,6),(0,0,4,3,4)],coat,10)
    save('Sleeve'+str(i))
    loft([(0,0,-22,4,4),(0,0,-10,5,5),(0,0,2,5,6)],coat,10)
    bar(0,0,-21,4.3,4.3,1.5,0x222736)
    oval(0,1,-26,3.3,4,7,skin)
    save('Arm'+str(i))
loft([(0,0,-42,6,7),(0,0,-18,9,10),(0,0,4,8,10)],0x283043,12)
save('Jeans')
loft([(0,0,-36,5,6),(0,0,-15,7,8),(0,0,2,6,7)],0x283043,12)
save('Shin')
oval(0,6,-1,6,13,5,black,p=.55)
bar(0,6,-5,6,12,1,0xb2b3bb)
save('Shoes')
