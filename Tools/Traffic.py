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
    if x or width==10:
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

# One hub-centred rolling assembly shared by every axle.
wheel(0,0,33,10,0xadb4c2)
faces[:]=[(tuple(np.array(a)-[0,0,33]),tuple(np.array(b)-[0,0,33]),
           tuple(np.array(c)-[0,0,33]),color) for a,b,c,color in faces]
save('RoadWheel')

def sweep(rows,colour):
    for a,b in zip(rows,rows[1:]):
        for k in range(len(a)):
            face(a[k-1],a[k],b[k],colour)
            face(a[k-1],b[k],b[k-1],colour)
    for cap in [rows[0][::-1],rows[-1]]:
        for k in range(1,len(cap)-1):face(cap[0],cap[k],cap[k+1],colour)

def line(points,r,c):
    for a,b in zip(points,points[1:]):rod(a,b,r,c)

# Half length, axle, shoulder, roof, front DRL, paint and cabin outline.
profiles=[
 (231,147,105,183,81,0xdc5219,[-211,-174,-101,30,123]),
 (219,140,88,149,65,0xd2dfeb,[-190,-126,-60,15,125]),
 (226,146,78,114,51,0x465064,[-172,-80,-26,14,118]),
 (252,161,101,211,77,0x294760,[-235,-217,-119,94,187])]
for j,(half,axle,belt,roof,lamp,paint,cabin) in enumerate(profiles):
    radius=37 if j==0 else 33
    rows=[]
    for y in sorted(set(list(range(-half,half,4))+[half,-axle,axle])):
        # Rounded sills cut around each tyre, flared front and rear fenders.
        dist=abs(abs(y)-axle)
        arch=radius+5
        bottom=radius+math.sqrt(arch**2-dist**2) if dist<=arch else 15
        taper=max(0,(abs(y)-half+44)/44)
        width=92+5*math.exp(-(dist/55)**2)-10*taper**2
        top=max(bottom+3,belt-5*taper-(max(y,0)/half)**3*(18 if j==2 else 8))
        side=[(width*.62,top),(width*.88,top-1),(width*.97,top-4),
              (width,max(top-10,bottom+1)),(width-1,bottom+.42*(top-bottom)),
              (width-4,bottom),(width-13,bottom-1)]
        rows.append([(x,y,z) for x,z in side]+[(-x,y,z) for x,z in reversed(side)])
    sweep(rows,paint)
    bar(0,0,31,69,half-9,16,black)
    # Pillars and chrome tracing the side glazing.
    heights=[belt+2,roof-5,roof,roof-3,belt+1]
    widths=[86,75,74,75,85]
    loft([(0,y,(z+belt-6)/2,(z-belt+6)/2,w) for y,z,w in zip(cabin,heights,widths)],glass,40,1,.30)
    loft([(0,y,z,3,71) for y,z in zip(cabin[1:4],heights[1:4])],paint,28,1,.42)
    for s in (-1,1):
        for y in (-axle,axle):
            arc=[(s*96,y+(radius+6)*cos(t),radius+(radius+6)*sin(t)) for t in np.linspace(0,pi,21)]
            line(arc,2,black)
        outline=[(s*w,y,z-2) for y,z,w in zip(cabin,heights,widths)]
        line(outline,3.3,paint)
        line([(s*86,cabin[0],belt),(s*86,cabin[-1],belt)],1.5,chrome)
        for y in ([-20] if j==2 else [-93,-12]):
            rod((s*86,y,belt),(s*74,y,roof-4),4,black)
            rod((s*92,y,20),(s*93,y,belt-5),.7,black)
            bar(s*93,y+13,belt-14,1.5,8,1.3,chrome)
        rod((s*84,73,belt),(s*99,65,belt+9),2.7,black)
        oval(s*101,64,belt+10,11,5,4,paint)
        bar(s*90,0,16,5,axle-43,3,black)
        bar(s*62,half-1,lamp,20,2,5,black)
        bar(s*57,-half,lamp,24,2,5,black)
        bar(s*66,half-1,30,11,2,7,black)
        oval(s*57,-half,20,7,3,4,chrome)
        if j!=3:rod((s*52,123,belt-1),(s*38,half-34,belt-(10 if j==2 else 4)),1.2,paint)
        if j==0:bar(s*63,-70,roof+5,3,95,2,black)
        if j==3:
            bar(s*82,-124,148,5,92,48,paint)
            for k in range(3):rod((s*88,-197+k*30,111),(s*88,-128+k*30,176),4,0xb0e735)
    # Separate grille and lamp assemblies, raised bash plate and front splitters.
    white=0xd5f7ff
    for s in (-1,1):
        bar(s*63,half+2,lamp,17,1,1.6,white)
        bar(s*57,-half-2,lamp,23,1,2,0xee1928)
        if j==0:
            bar(s*78,half+2,lamp-7,2,1,9,white)
            bar(s*64,half+3,lamp-14,15,1,1,white)
            bar(s*71,half+3,32,6,1,2,white)
        if j==1:
            rod((s*77,half+3,lamp),(s*73,half+3,31),1.6,white)
        if j==2:
            rod((s*48,half+3,lamp),(s*70,half-18,lamp+8),1.3,white)
            bar(s*57,half+1,32,25,3,10,black)
            for k in range(3):bar(s*56,half+5,25+k*6,20,1,1,0x536575)
            rod((s*75,half+3,17),(s*94,half-57,15),2,black)
            rod((s*79,-half-3,67),(s*86,-half+28,69),2,black)
        if j==3:bar(s*61,half+2,lamp-7,18,1,1,white)
    if j==0:
        bar(0,half,65,47,3,21,black)
        for k in range(-4,5):bar(9*k,half+4,65,2,2,18,0x606771)
        for z in (46,84):bar(0,half+5,z,47,2,1.5,chrome)
        bar(0,half,25,53,6,6,0x90979e)
    elif j==2:
        oval(0,half,34,28,6,18,black,p=.6)
        bar(0,half+2,15,83,6,2,black)
        bar(0,-half,69,84,8,2,black)
    else:
        bar(0,half,43,44,3,18,black)
        for z in range(27,61,5):bar(0,half+4,z,41,1,.7,chrome if j==3 else 0x545d65)
        bar(0,half+4,19,78,4,2,black)
    oval(0,half+5,53 if j!=0 else 65,5,1,4,chrome)
    bar(0,-half,38,22,2,6,0xece6c8)
    bar(0,-half,17,78,3,3,black)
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
    # All three bikes share a chassis. Keep one without a rider for wrecks.
    if i == 0:
        save('CycleFrame', keep_faces=True)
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
