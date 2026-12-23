"""Original +Y facing street vehicles. Dimensions in centimetres."""
from StreetGeometry import *

def rod(a,b,r,c,n=8):
    a,b=np.array(a),np.array(b)
    axis=b-a
    axis=axis/np.linalg.norm(axis)
    u=np.cross(axis,[0,0,1] if abs(axis[2])<.95 else [0,1,0])
    u/=np.linalg.norm(u)
    w=np.cross(axis,u)
    ring=[r*(u*cos(t)+w*sin(t)) for t in np.arange(n)*2*pi/n]
    for i,x in enumerate(ring):
        y=ring[i-1]
        face(a+y,a+x,b+x,c);face(a+y,b+x,b+y,c)

def wheel(x,y,r,width,accent):
    def disc(d,w,c):
        loft([(x-w,y,r,d,d),(x+w,y,r,d,d)],c,32,0)
    if x:
        disc(r,width,0x101119)
        disc(.76*r,width+.3,chrome)
        disc(.71*r,width+.6,0x191c26)
    else:
        # Open motorcycle rims. Sweep an elliptical tyre around the axle.
        for radius,depth,thickness,color in [(r-4,width,4,0x101119),(r-9,4,1.4,chrome)]:
            def point(i,k):
                a=i*pi/16
                b=k*pi/5
                d=radius+thickness*cos(b)
                return depth*sin(b),y+d*cos(a),r+d*sin(a)
            for i in range(32):
                for k in range(10):
                    a,b,c,d=point(i,k),point(i+1,k),point(i+1,k+1),point(i,k+1)
                    face(a,b,c,color)
                    face(a,c,d,color)
    disc(.44*r,width+.8,0x53555b)
    disc(.17*r,width+2,accent)
    for side in ([-1,1] if not x else [np.sign(x)]):
        for k in range(10):
            t=k*pi/5
            def at(d,a):return (x+side*(width+1),y+d*cos(a),r+d*sin(a))
            rod(at(4,t),at(.72*r,t+.23),1.15 if x else .72,chrome,5)

# Longitudinal sections specify nose, waist and roof independently.
for j,(paint,roof,half,axle) in enumerate([(0xd45719,183,231,147),(0xf1f4ed,147,219,140),
                                          (0x232332,111,226,146),(0x314256,211,252,161)]):
    low=j==2
    van=j==3
    belt=[102,86,68,99][j]
    def shell(rows,c):
        loft([(0,y,(z+b)/2,(z-b)/2,w) for y,b,z,w in rows],c,28,1,.39)
    shell([(-half,24,belt-12,84),(-half+18,15,belt,94),(0,14,belt,93),
           (axle,15,belt-5,96),(half-12,15,belt-(31 if low else 10),91),(half,23,belt-(36 if low else 17),82)],paint)
    back=-half+9 if van else (-201 if j==0 else -161)
    front=143 if van else 111
    shell([(back,belt-6,belt+5,87),(back+(14 if van else 46),belt-6,roof-4,79),
           (26,belt-6,roof,78),(front,belt-6,belt+1,87)],glass)
    bar(0,(back+44)/2,roof,76,(44-back)/2-8,3,paint if not low else black)
    bar(0,half,34,48,2,12 if not low else 6,black)
    for z in [31,35,39]:bar(0,half+2,z,44,1,.55,chrome)
    bar(0,-half,39,22,2,6,0xf5ead6)
    bar(0,-half,21,83,3,4,black)
    for s in (-1,1):
        for y in (-axle,axle):wheel(91*s,y,37 if j==0 else 33,12,paint)
        bar(90*s,0,18,5,axle-36,4,black)
        bar(88*s,-24,belt+1,2,105,1,chrome)
        rod((s*88,-38,belt),(s*79,-38,roof),4,black)
        oval(s*95,69,belt+7,11,7,4,paint)
        for y in (-83,7):bar(s*94,y,belt-10,1,10,1.5,chrome)
        bar(s*65,half-1,belt-(40 if low else 24),20,4,2,0xd7faff)
        bar(s*60,-half,belt-22,24,3,3,0xff162d)
        if van:
            bar(s*83,-115,148,4,86,49,paint)
            for k in range(3):rod((s*89,-190+k*31,107),(s*86,-132+k*31,177),4,0xb3f329)
        if j==0:bar(s*65,-65,roof+6,3,92,3,black)
    save('Motor'+str(j))

for i,paint in enumerate((0xcc1930,0x135eac,0x272632)):
    for y in [-73,73]:wheel(0,y,32,7,paint)
    for s in [-1,1]:
        rod((s*10,73,32),(s*10,42,103),3,0xe6a23d)
        rod((s*11,-73,32),(s*11,10,43),3,black)
        rod((s*11,-54,76),(s*11,5,37),3,paint)
        rod((s*11,5,37),(s*11,42,86),3,paint)
        rod((s*17,18,41),(s*17,-68,50),4,chrome)
        rod((0,42,99),(s*30,38,103),2,black)
        rod((s*25,38,103),(s*32,46,120),1,chrome)
        oval(s*32,46,120,5,3,3,black)
    oval(0,10,53,16,25,21,black,p=.6)
    for z in range(44,63,4):bar(0,10,z,17,16,1,chrome)
    oval(0,22,83,17,28,14,paint,p=.75)
    oval(0,-33,78,14,32,5,black)
    oval(0,-53,74,14,22,6,paint)
    oval(0,57,89,10,6,10,chrome)
    # Seated rider with bent knees, jacket, gloves and visor.
    oval(0,-19,109,21,15,29,0x262533)
    oval(0,-10,148,14,15,16,paint)
    oval(0,1,149,14,7,8,glass)
    for s in [-1,1]:
        knee=(s*21,13,64)
        rod((s*10,-22,87),knee,9,0x293248)
        rod(knee,(s*21,-7,33),7,0x293248)
        oval(s*21,-4,33,6,12,5,black)
        elbow=(s*26,0,105)
        rod((s*16,-16,128),elbow,7,0x262533)
        rod(elbow,(s*30,38,103),5,black)
    save('Cycle'+str(i))
