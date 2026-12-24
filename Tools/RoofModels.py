"""Generate sculptural skyscraper crown .street binary meshes (100x100cm footprint, base at Z=0, height=100cm)."""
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


def add_box_between(verts, tris, p0, p1, w, t):
    """Add an oriented rectangular bar/rib between 3D points p0 and p1."""
    dx, dy, dz = p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]
    ln = math.sqrt(dx * dx + dy * dy + dz * dz)
    if ln < 1e-4:
        return
    fx, fy, fz = dx / ln, dy / ln, dz / ln
    # Pick a stable up reference not parallel to f
    ux, uy, uz = (0.0, 0.0, 1.0) if abs(fz) < 0.9 else (1.0, 0.0, 0.0)
    # side = normalize(f x u)
    sx, sy, sz = fy * uz - fz * uy, fz * ux - fx * uz, fx * uy - fy * ux
    sl = math.sqrt(sx * sx + sy * sy + sz * sz)
    sx, sy, sz = sx / sl, sy / sl, sz / sl
    # up = s x f
    vx, vy, vz = sy * fz - sz * fy, sz * fx - sx * fz, sx * fy - sy * fx
    hw, ht = w * 0.5, t * 0.5
    base = len(verts)
    for end in (p0, p1):
        for sw in (-1.0, 1.0):
            for st in (-1.0, 1.0):
                verts.append((
                    end[0] + sx * sw * hw + vx * st * ht,
                    end[1] + sy * sw * hw + vy * st * ht,
                    end[2] + sz * sw * hw + vz * st * ht,
                ))
    # Order at each end: 0=(-,-), 1=(-,+), 2=(+,-), 3=(+,+)
    # Faces with outward winding for StreetMesh cross(p2-p0, p1-p0)
    quads = [
        (0, 1, 5, 4),  # -w
        (2, 6, 7, 3),  # +w
        (0, 4, 6, 2),  # -t
        (1, 3, 7, 5),  # +t
        (0, 2, 3, 1),  # start cap
        (4, 5, 7, 6),  # end cap
    ]
    for a, b, c, d in quads:
        tris.append((base + a, base + c, base + b))
        tris.append((base + a, base + d, base + c))


def make_roof_shroud():
    """Slanted elliptical glass/steel crown shroud wrapping a recessed rooftop mechanical well."""
    verts, tris = [], []
    n = 28
    rx, ry = 49.0, 49.0
    thick = 3.2
    ring_bot_out, ring_bot_in = [], []
    ring_top_out, ring_top_in = [], []
    for i in range(n):
        a = 2.0 * math.pi * i / n
        ca, sa = math.cos(a), math.sin(a)
        # Slightly pinched curved-sail oval footprint
        ox = rx * ca
        oy = ry * sa
        ix = (rx - thick) * ca
        iy = (ry - thick) * sa
        # Sweeping diagonal slice rising sharply toward +X (inspired by curved crown skyscraper ref)
        u = 0.5 + 0.5 * ca
        h = 18.0 + 82.0 * (u ** 1.35)
        ring_bot_out.append((ox, oy, 0.0))
        ring_bot_in.append((ix, iy, 0.0))
        ring_top_out.append((ox * (0.94 + 0.06 * (1.0 - u)), oy * (0.86 + 0.14 * (1.0 - u)), h))
        ring_top_in.append((ix * (0.94 + 0.06 * (1.0 - u)), iy * (0.86 + 0.14 * (1.0 - u)), h))

    # Build thick solid sloped crown wall ring (outer, inner, top rim, bottom rim)
    for i in range(n):
        j = (i + 1) % n
        # Outer wall
        b = len(verts)
        verts.extend([ring_bot_out[i], ring_bot_out[j], ring_top_out[j], ring_top_out[i]])
        tris.extend([(b, b + 2, b + 1), (b, b + 3, b + 2)])
        # Inner wall
        b = len(verts)
        verts.extend([ring_bot_in[i], ring_bot_in[j], ring_top_in[j], ring_top_in[i]])
        tris.extend([(b, b + 1, b + 2), (b, b + 2, b + 3)])
        # Top cap rim
        b = len(verts)
        verts.extend([ring_top_out[i], ring_top_out[j], ring_top_in[j], ring_top_in[i]])
        tris.extend([(b, b + 2, b + 1), (b, b + 3, b + 2)])
        # Bottom cap rim
        b = len(verts)
        verts.extend([ring_bot_out[i], ring_bot_out[j], ring_bot_in[j], ring_bot_in[i]])
        tris.extend([(b, b + 1, b + 2), (b, b + 2, b + 3)])

    # Add sleek diagonal architectural louver/diagrid ribs across the open crown top
    for y_frac in (-0.65, -0.35, 0.0, 0.35, 0.65):
        y = ry * 0.90 * y_frac
        x_lim = rx * math.sqrt(max(0.05, 1.0 - (y_frac * 0.90) ** 2))
        p_hi = (x_lim * 0.92, y * 0.88, 18.0 + 82.0 * ((0.5 + 0.5 * (x_lim / rx)) ** 1.35) - 2.0)
        p_lo = (-x_lim * 0.92, y * 0.96, 18.0 + 82.0 * ((0.5 - 0.5 * (x_lim / rx)) ** 1.35) - 2.0)
        add_box_between(verts, tris, p_lo, p_hi, 2.2, 2.6)

    # Cross structural rib bracing at mid-height
    for x_frac in (-0.4, 0.0, 0.4, 0.72):
        x = rx * x_frac
        y_lim = ry * math.sqrt(max(0.05, 1.0 - x_frac * x_frac))
        h = 18.0 + 82.0 * ((0.5 + 0.5 * x_frac) ** 1.35) - 2.0
        add_box_between(verts, tris, (x, -y_lim * 0.9, h), (x, y_lim * 0.9, h), 2.0, 2.4)

    return verts, tris


def make_roof_arch_crown():
    """Open architectural champagne/white finned arch crown wrapping a rooftop helipad/pool terrace."""
    verts, tris = [], []
    hx, hy = 48.0, 48.0
    # Solid lower perimeter parapet walls hugging exact building edges
    par_h = 16.0
    par_t = 4.0
    add_box_between(verts, tris, (-hx, -hy, par_h * 0.5), (hx, -hy, par_h * 0.5), par_t, par_h)
    add_box_between(verts, tris, (-hx, hy, par_h * 0.5), (hx, hy, par_h * 0.5), par_t, par_h)
    add_box_between(verts, tris, (-hx, -hy, par_h * 0.5), (-hx, hy, par_h * 0.5), par_t, par_h)
    add_box_between(verts, tris, (hx, -hy, par_h * 0.5), (hx, hy, par_h * 0.5), par_t, par_h)

    # Four tall chamfered perimeter gable/arch frames rising gracefully to a peaked crown
    for side in (-1.0, 1.0):
        # X-axis sweeping gable frame (front/back edges)
        y = side * hy
        pts = [
            (-hx, y, par_h),
            (-hx, y, 56.0),
            (-hx * 0.45, y, 88.0),
            (0.0, y, 100.0),
            (hx * 0.45, y, 88.0),
            (hx, y, 56.0),
            (hx, y, par_h),
        ]
        for a, b in zip(pts[:-1], pts[1:]):
            add_box_between(verts, tris, a, b, 3.2, 4.2)
        # Vertical slim architectural fins inside the gable screen
        for k in range(-4, 5):
            fx = k * (hx * 0.20)
            t = abs(fx) / hx
            if t < 0.45:
                top_z = 100.0 - (t / 0.45) * 12.0
            else:
                top_z = 88.0 - ((t - 0.45) / 0.55) * 32.0
            add_box_between(verts, tris, (fx, y, par_h), (fx, y, top_z), 1.6, 2.0)

    # Side horizontal tie beams joining front and back arch frames cleanly at corners & peak shoulders
    for cx, cz in [(-hx, 56.0), (hx, 56.0), (-hx * 0.45, 88.0), (hx * 0.45, 88.0)]:
        add_box_between(verts, tris, (cx, -hy, cz), (cx, hy, cz), 2.8, 3.2)

    return verts, tris


for name, fn in [
    ("RoofShroud", make_roof_shroud),
    ("RoofArchCrown", make_roof_arch_crown),
]:
    v, t = fn()
    write_street(name, v, t)
