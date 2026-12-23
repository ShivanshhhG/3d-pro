"""Generate two seeded, layered flowering tree meshes in centimetres."""
from math import sin,cos,tau
from pathlib import Path
from random import Random
import struct

for name,colors in [('Blossom',[0x862e60,0xcc4e79,0xf58393,0xffbec3,0xffe0ca]),('Maple',[0x155055,0x20816e,0x63b768,0xb4ce54,0xe6db68])]:
    r=Random(name)
    verts=[];indices=[]
    def trunk(x,y,z,u,v,w,rad):
        start=len(verts)
        for a,b,c,s in [(x,y,z,rad),(u,v,w,rad*.60)]:
            for i in range(8):
                verts.append((a+s*cos(i*tau/8),b+s*sin(i*tau/8),c,0x664043))
        for i in range(8):
            a=start+i;b=start+(i+1)%8
            indices.extend([a,b+8,b,a,a+8,b+8])
    trunk(0,0,0,8,-2,178,14)
    for j in range(10):
        t=j*2.4; d=128-10*j
        x,y,z=cos(t)*d,sin(t)*d,232+j*18
        trunk(7,-2,158,x*.45,y*.45,210+8*j,7)
        trunk(x*.45,y*.45,210+8*j,x,y,z+22,4)
        for k in range(9):
            a,b,c=x+r.uniform(-47,47),y+r.uniform(-50,50),z+r.uniform(-20,32)
            width=r.uniform(29,62)
            start=len(verts)
            for layer in range(5):
                f=[.14,.83,1,.74,.12][layer]
                for i in range(9):
                    p=i*tau/9+.15*layer
                    rad=width*f*r.uniform(.86,1.15)
                    verts.append((a+rad*cos(p),b+rad*sin(p),c+(layer-2)*width*.34+r.uniform(-4,4),colors[min(4,max(0,layer+r.choice([-1,0,0,0])))]))
            for layer in range(4):
                for i in range(9):
                    m=start+9*layer+i;n=start+9*layer+(i+1)%9
                    indices.extend([m,n+9,n,m,m+9,n+9])
            for i in range(1,8):
                indices.extend([start,start+i,start+i+1,start+36,start+37+i,start+36+i])
    with open(Path(__file__).resolve().parents[1]/'Content/District'/(name+'.street'),'wb') as f:
        f.write(struct.pack('<II',len(verts),len(indices)))
        for v in verts:f.write(struct.pack('<fffI',*v))
        f.write(struct.pack('<%dI'%len(indices),*indices))
