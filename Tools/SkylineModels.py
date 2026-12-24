"""Generate sculptural high-rise .street binary meshes (unit height = 100cm, base centered at Z=0, radius ~50cm)."""
import math
import struct
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "Content" / "District"
OUT.mkdir(parents=True, exist_ok=True)


def write_street(name, verts, tris, rgba=(235, 240, 245, 255)):
    col = rgba[0] | (rgba[1] << 8) | (rgba[2] << 16) | (rgba[3] << 24)
    path = OUT / f"{name}.street"
    with open(path, "wb") as f:
        f.write(struct.pack("<ii", len(verts), len(tris) * 3))
        for x, y, z in verts:
            f.write(struct.pack("<fffI", float(x), float(y), float(z), col))
        for a, b, c in tris:
            f.write(struct.pack("<III", int(a), int(b), int(c)))
    print(f"Wrote {path.name}: {len(verts)} verts, {len(tris)} tris")


def loft(rings, cap_top=True, cap_bot=False):
    verts = []
    tris = []
    n = len(rings[0])
    for ring in rings:
        verts.extend(ring)
    for r in range(len(rings) - 1):
        a0 = r * n
        b0 = (r + 1) * n
        for i in range(n):
            j = (i + 1) % n
            tris.append((a0 + i, a0 + j, b0 + j))
            tris.append((a0 + i, b0 + j, b0 + i))
    if cap_top:
        top = rings[-1]
        cx = sum(p[0] for p in top) / n
        cy = sum(p[1] for p in top) / n
        cz = sum(p[2] for p in top) / n
        cidx = len(verts)
        verts.append((cx, cy, cz))
        base = (len(rings) - 1) * n
        for i in range(n):
            j = (i + 1) % n
            tris.append((base + i, base + j, cidx))
    if cap_bot:
        bot = rings[0]
        cx = sum(p[0] for p in bot) / n
        cy = sum(p[1] for p in bot) / n
        cz = sum(p[2] for p in bot) / n
        cidx = len(verts)
        verts.append((cx, cy, cz))
        for i in range(n):
            j = (i + 1) % n
            tris.append((0 + j, 0 + i, cidx))
    return verts, tris


def superellipse(n, rx, ry, power=0.65, twist=0.0, sx=0.0, sy=0.0, z=0.0, z_slant=0.0):
    pts = []
    ct, st = math.cos(twist), math.sin(twist)
    for i in range(n):
        a = 2.0 * math.pi * i / n
        ca, sa = math.cos(a), math.sin(a)
        x = rx * math.copysign(abs(ca) ** power, ca)
        y = ry * math.copysign(abs(sa) ** power, sa)
        xr = x * ct - y * st + sx
        yr = x * st + y * ct + sy
        pts.append((xr, yr, z + x * z_slant))
    return pts


def make_twist():
    # Helical twisting rounded-square glass tower (like Shanghai / Cayan Tower)
    rings = []
    for k in range(15):
        t = k / 14.0
        scale = 1.0 - 0.24 * (t ** 1.3)
        rings.append(superellipse(20, 48 * scale, 38 * scale, power=0.45, twist=t * math.radians(78), z=t * 100.0))
    return loft(rings)


def make_sail():
    # Sweeping curved sail/wing blade tower
    rings = []
    for k in range(16):
        t = k / 15.0
        belly = math.sin(t * math.pi * 0.72 + 0.18)
        rx = 16.0 + 36.0 * (1.0 - t * 0.88)
        ry = 20.0 + 28.0 * belly * (1.0 - t * 0.55)
        sx = -12.0 * t + 8.0 * math.sin(t * math.pi)
        pts = []
        n = 20
        for i in range(n):
            a = 2.0 * math.pi * i / n
            ca, sa = math.cos(a), math.sin(a)
            # Sharpen the leading/trailing edges for a sleek wing blade profile
            x = rx * ca + sx
            y = ry * (abs(sa) ** 1.25) * math.copysign(1.0, sa)
            pts.append((x, y, t * 100.0))
        rings.append(pts)
    return loft(rings)


def make_burj():
    # Tri-wing Y-shaped stepped megatower (like Burj Khalifa)
    rings = []
    n = 24
    tiers = [(0.0, 1.0), (0.20, 1.0), (0.205, 0.84), (0.40, 0.84), (0.405, 0.66),
             (0.60, 0.66), (0.605, 0.48), (0.78, 0.48), (0.785, 0.30), (0.91, 0.24), (1.0, 0.08)]
    for t, sc in tiers:
        pts = []
        for i in range(n):
            a = 2.0 * math.pi * i / n
            lobe = 0.62 + 0.38 * max(0.0, math.cos(3.0 * a)) ** 1.15
            r = 52.0 * sc * lobe
            pts.append((r * math.cos(a), r * math.sin(a), t * 100.0))
        rings.append(pts)
    return loft(rings)


def make_oval():
    # Sleek elliptical glass tower tapering gracefully near the crown
    rings = []
    for k in range(13):
        t = k / 12.0
        sc = 1.0 - 0.16 * (t ** 2.2)
        if t > 0.88:
            sc *= (1.0 - (t - 0.88) * 2.5)
        rings.append(superellipse(22, 48 * sc, 31 * sc, power=1.0, z=t * 100.0))
    return loft(rings)


def make_slant():
    # Chamfered octagonal monolith with a sharp diagonal crown slice
    rings = []
    for k in range(11):
        t = k / 10.0
        sc = 1.0 - 0.10 * t
        slant = 0.42 if k == 10 else (0.24 if k == 9 else 0.0)
        z = min(t * 100.0, 92.0) if k >= 9 else t * 100.0
        rings.append(superellipse(16, 46 * sc, 38 * sc, power=0.35, z=z, z_slant=slant))
    return loft(rings)


def make_diamond():
    # Tapered faceted crystal tower (narrow base, wide shoulder, sharp crown)
    rings = []
    for k in range(12):
        t = k / 11.0
        sc = 0.78 + 0.30 * math.sin(t * math.pi * 0.92) - 0.36 * (t ** 2.6)
        slant = 0.35 if k == 11 else 0.0
        rings.append(superellipse(12, 46 * sc, 46 * sc, power=0.75, twist=math.radians(45 * t * 0.25), z=t * 100.0, z_slant=slant))
    return loft(rings)


def make_arc():
    # Smooth rounded-corner skyscraper with stepped vertical notches
    rings = []
    for k in range(13):
        t = k / 12.0
        sc = 1.0 - 0.12 * t
        if t > 0.82:
            sc *= 0.82
        rings.append(superellipse(20, 48 * sc, 36 * sc, power=0.28, z=t * 100.0))
    return loft(rings)


def make_dome():
    # Grand architectural geodesic dome for waterfront civic plazas
    rings = []
    for k in range(11):
        t = k / 10.0
        ang = t * math.pi * 0.495
        r = 50.0 * math.cos(ang)
        z = 100.0 * math.sin(ang)
        rings.append(superellipse(24, max(r, 1.5), max(r, 1.5), power=1.0, z=z))
    return loft(rings)


for name, fn in [
    ("TowerTwist", make_twist),
    ("TowerSail", make_sail),
    ("TowerBurj", make_burj),
    ("TowerOval", make_oval),
    ("TowerSlant", make_slant),
    ("TowerDiamond", make_diamond),
    ("TowerArc", make_arc),
    ("CivicDome", make_dome),
]:
    v, t = fn()
    write_street(name, v, t)
