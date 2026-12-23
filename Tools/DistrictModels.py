from StreetGeometry import *
import Traffic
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
