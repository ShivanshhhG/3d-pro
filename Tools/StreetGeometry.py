"""Build centimetre-scale meshes for the district. Shared by the vehicle and pedestrian generators."""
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
def save(name, *, keep_faces=False):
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
    if not keep_faces:
        faces.clear()

black=0x131822
chrome=0xa3b5c1
glass=0x213949
