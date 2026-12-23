"""Build cutout sprays and branching woodland meshes in centimetres."""
from math import sin,cos,pi
from pathlib import Path
from random import Random
import struct
from PIL import Image, ImageDraw

root=Path(__file__).resolve().parents[1]
rng=Random(813)
img=Image.new('RGBA',(1024,1024))
draw=ImageDraw.Draw(img)
def twig(x,y,a,length,depth):
    dx,dy=length*cos(a),length*sin(a)
    draw.line((x,y,x+dx,y+dy),(129,118,71,255),width=2+depth*3)
    for j in range(1,10):
        f=j*.1
        b=a+(-1)**j*rng.uniform(.48,1.21)
        u,v=x+dx*f,y+dy*f
        if depth:
            twig(u,v,b,length*(.48-.24*f),depth-1)
        else:
            w=rng.uniform(34,73)
            l=rng.randint(122,254)
            draw.polygon([(u+w*(s*cos(b)-t*sin(b)),v+w*(s*sin(b)+t*cos(b)))
                          for s,t in [(0,0),(.28,.26),(.65,.24),(1,0),(.6,-.22),(.24,-.2)]],(l,l,round(.82*l),255))
            draw.line((u,v,u+w*.8*cos(b),v+w*.8*sin(b)),(l,l,147,255),2)
twig(511,1010,-pi/2,748,2)
img.resize((512,512),Image.Resampling.LANCZOS).save(root/'Tools/Surfaces/Bough.png')

for species in range(4):
    r=Random(143+species)
    verts=[]; ids=[]
    pine=species==3
    def limb(p,q,w):
        first=len(verts)
        for (x,y,z),rad in [(p,w),(q,.86*w)]:
            for j in range(6):
                a=j*pi/3
                verts.append((x+cos(a)*rad,y+sin(a)*rad,z,0x875736))
        for j in range(6):
            i,k=first+j,first+(j+1)%6
            ids.extend([i,k+6,k,i,i+6,k+6])
    def spray(p,a,size,lift):
        x,y,z=p
        tint=r.choice([[0x68943b,0x48702a,0x84a645],[0x40692c,0x6b932b,0x608437],
                       [0xa88327,0xbf5c22,0x9f4625],[0x35573a,0x244632,0x476438]][species])
        i=len(verts)
        for corner,(s,t) in enumerate([(-.49,0),(.49,0),(.49,1),(-.49,1)],1):
            verts.append((x+size*(t*cos(a)-s*sin(a)),y+size*(t*sin(a)+s*cos(a)),
                          z+size*(t*lift+s*.32),tint+(corner<<24)))
        ids.extend([i,i+2,i+1,i,i+3,i+2])
    p=(0,0,-47)
    for level in range(9):
        q=(p[0]+r.uniform(-14,14),p[1]+r.uniform(-13,13),145+level*(91 if pine else (64,78,68)[species]))
        limb(p,q,31-level*3)
        p=q
        if level==0: continue
        for j in range(6 if pine else 4):
            a=level*2.4+j*(pi/3 if pine else pi/2)+r.uniform(-.34,.34)
            reach=(272-26*level if pine else 139+186*sin(level*.43))*r.uniform(.69,1.19)
            b=(q[0]+reach*cos(a),q[1]+reach*sin(a),q[2]+(24 if pine else r.uniform(90,210)))
            limb(q,b,11-level*.81)
            for side in (-1,1):
                c=a+side*.83
                fork=(b[0]+60*cos(c),b[1]+60*sin(c),b[2]+34)
                limb(b,fork,4)
                for k in range(3):
                    spray(fork,c+k*2.1,r.uniform(149,224) if not pine else r.uniform(107,163),r.uniform(-.66,.21) if pine else r.uniform(-.25,1.16))
            spray(b,a,154,.6)
            spray(tuple((u+v)*.5 for u,v in zip(q,b)),a+.45,197,.61 if not pine else -.32)
    with (root/f'Content/District/Wood{species}.street').open('wb') as f:
        f.write(struct.pack('<II',len(verts),len(ids)))
        for v in verts:f.write(struct.pack('<fffI',*v))
        f.write(struct.pack('<%dI'%len(ids),*ids))
