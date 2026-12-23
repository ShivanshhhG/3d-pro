"""Bake layered street foliage. Positions are in cm, the high byte is leaf flexibility."""
from math import cos, sin, tau, sqrt
from pathlib import Path
from random import Random
import struct

DISTRICT = Path(__file__).resolve().parents[1] / 'Content' / 'District'
ROSE = (0x812947, 0xBD3868, 0xEC6381, 0xFFABB0, 0xFFE2C9)
JADE = (0x164044, 0x1A6C58, 0x459958, 0x89C455, 0xD7E973)
BARK = (0x493340, 0x6A4140, 0x955B46, 0xBB7859)


def offset(p, heading, reach, lift, side=0.):
    x, y, z = p
    return (x + reach*cos(heading) - side*sin(heading),
            y + reach*sin(heading) + side*cos(heading), z + lift)


def between(p, q, t):
    return tuple(a*(1.-t)+b*t for a, b in zip(p, q))


class Plant:
    def __init__(self, name, palette):
        self.name = name
        self.r = Random(name)
        self.palette = palette
        self.vertices, self.indices = [], []

    def point(self, p, rgb, flex=0):
        self.vertices.append((*p, rgb | (flex << 24)))
        return len(self.vertices) - 1

    def bough(self, joints, radii, sides=6):
        # Joined rings make a continuous taper around each elbow.
        first = len(self.vertices)
        for i, (p, radius) in enumerate(zip(joints, radii)):
            a, b = joints[max(0, i-1)], joints[min(len(joints)-1, i+1)]
            x, y, z = (end-start for start, end in zip(a, b))
            length = sqrt(x*x+y*y+z*z)
            x, y, z = x/length, y/length, z/length
            # Rotate the section normal from vertical onto the branch tangent.
            for j in range(sides):
                angle = tau*j/sides
                s, t = radius*cos(angle), radius*sin(angle)
                u = x*s+y*t
                pos = (p[0]+s-u*x/(1.+z), p[1]+t-u*y/(1.+z), p[2]-u)
                self.point(pos, BARK[j % len(BARK)])
            if i:
                start = first+(i-1)*sides
                for j in range(sides):
                    a, b = start+j, start+(j+1) % sides
                    self.indices.extend((a, a+sides, b, b, a+sides, b+sides))

    def blade(self, p, heading, reach, lift, width, tone, palette=None):
        # A shallow midrib and two folded faces catch different cel bands.
        colors = palette or self.palette
        r = self.r
        low, mid, high = colors[tone-1:tone+2]
        curl = width*r.uniform(.14, .32)
        root = self.point(p, low)
        left = self.point(offset(p, heading, reach*.42, lift*.46, width), mid, 88)
        ridge = self.point(offset(p, heading, reach*.55, lift*.55+curl), high, 128)
        tip = self.point(offset(p, heading, reach, lift, width*r.uniform(-.36, .36)), high, 255)
        right = self.point(offset(p, heading, reach*.53, lift*.44, -width), mid, 94)
        self.indices.extend((root, left, ridge, ridge, left, tip,
                             tip, right, ridge, ridge, right, root))

    def spray(self, centre, heading, size, layer):
        r = self.r
        # Each painted spray has a shared, shaded interior. Small asymmetric
        # fans break up the silhouette where adjacent sprays overlap.
        tone = max(1, min(3, 2+layer+r.choice((-1, 0, 0, 1))))
        low, mid, high = self.palette[tone-1:tone+2]
        centre_id = self.point(centre, mid)
        inner, notches, tips = [], [], []
        lobes = 11
        for k in range(lobes):
            angle = heading+tau*k/lobes
            slope = (.14*layer-.28)+.23*sin(angle+heading)
            inner.append(self.point(offset(centre, angle, size*.46, size*(slope*.29+.12)), high, 65))
            a = angle+.27
            reach = size*r.uniform(.82, 1.21)
            notch = offset(centre, angle, size*r.uniform(.54, .78), size*slope*.63)
            tip = offset(centre, a, reach, reach*(slope+r.uniform(-.32, .14)))
            notches.append(self.point(notch, mid, 123))
            tips.append(self.point(tip, low if r.random()<.28 else mid, 245))
            if k % 3 == 0:
                self.blade(notch, angle+.41, size*r.uniform(.36, .62),
                           size*r.uniform(-.34, .23), size*.115, tone)
        for i, a in enumerate(inner):
            j = (i+1) % lobes
            b, left, right, c = inner[j], notches[i], notches[j], tips[i]
            self.indices.extend((centre_id, b, a, a, b, c, a, c, left, c, b, right))

    def tree(self):
        r = self.r
        pink = self.palette == ROSE
        joints = [(0., 0., -6.), (-4., 6., 70.), (6., -3., 144.),
                  (1., -9., 208.), (-18., 4., 280.), (-11., 12., 333.), (6., 8., 378.)]
        radii = (18., 13., 11., 9., 6., 3.9, 1.8)
        self.bough(joints, radii, 10)
        for j in range(12):
            t = j/11.
            index = min(5, 2+j//3)
            base = between(joints[index], joints[index+1], (j % 3)/3.)
            angle = 2.39996*j+r.uniform(-.16, .16)
            width = (102.+52.*sin(4.3*t))*(1. if pink else .91)
            elbow = offset(base, angle-.21, width*.5, 56.-32.*t)
            branch = offset(base, angle, width, 83.-41.*t)
            self.bough((base, elbow, branch), (6.4-3.1*t, 3.8-1.6*t, 1.6))
            for k in range(4):
                a = angle+(k-1.5)*.98
                fork = between(elbow, branch, (.29, .63, .97, .51)[k])
                end = offset(fork, a, r.uniform(24., 47.), r.uniform(18., 41.))
                self.bough((fork, end), (2.2, 1.2), 5)
                # Offset tiers of darker hanging leaves, broad mid-tones and
                # sunlit crown tips. Leave windows of sky between the forks.
                size = r.uniform(32., 51.)*(1.05 if pink else 1.)
                self.spray(between(fork, end, .37), a, size*.92, -1)
                self.spray(end, a+.51, size, 0)
                self.spray(offset(end, a, -4., 8.), a, size*.69, 1)

    def vines(self):
        for k in range(10):
            angle = k*2.4
            centre = (3.*sin(k*.81), 3.*cos(k*.81), -k*9.2)
            self.blade(centre, angle, 12., -16., 7.4, 1+k % 2)
            self.blade(centre, angle+1.12, 6., -17., 4.6, 1)
            self.blade(centre, angle+2.7, 16., -9., 6.4, 2)
        self.spray((0., 0., 0.), 0., 20., 0)
        for k in range(6):
            self.blade((0., 0., 3.), k*tau/6, 11., 9., 5., 2, ROSE)

    def save(self):
        with (DISTRICT / (self.name+'.street')).open('wb') as stream:
            stream.write(struct.pack('<II', len(self.vertices), len(self.indices)))
            for v in self.vertices:
                stream.write(struct.pack('<fffI', *v))
            stream.write(struct.pack(f'<{len(self.indices)}I', *self.indices))


if __name__ == '__main__':
    for name, colors in [('Blossom', ROSE), ('Maple', JADE), ('Vines', JADE)]:
        plant = Plant(name, colors)
        if name == 'Vines':
            plant.vines()
        else:
            plant.tree()
        plant.save()
