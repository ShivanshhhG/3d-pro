"""Offscreen pixel and vertex checks for daylight, water, wind and effects.

Run with the same dependencies as StyleShaders.py. The test uses the material
custom-node code directly. Rendering in Unreal still requires the engine.
"""
from pathlib import Path
import struct
import subprocess
import tempfile

import moderngl
import numpy as np

from StyleShaders import TOOLS, shader


SUN = [.40087, .5518, .73135]


def grid(n=192):
    y, x = np.mgrid[:n, :n]
    return (x+.5)/n, (y+.5)/n


def check_daylight(ctx):
    sky = shader(ctx, 'DaySky', 2, """
        float3 EyeRay=tex0.Load(ij).xyz;
        float3 SunDir=tex1.Load(ij).xyz; float Seconds=tex1.Load(ij).w;
    """)
    x, y = grid(256)
    a, h = x*2.*np.pi, y*1.65-.09
    ray = np.stack([np.cos(a)*np.cos(h), np.sin(a)*np.cos(h), np.sin(h)], 2)

    def at(t):
        return sky(-ray, np.broadcast_to(SUN+[t], x.shape+(4,)))

    start, later = at(0.), at(4.)
    # Both sides of the seam meet below the horizon. There should be clear
    # sky as well as bright sunlit cloud banks and slow independent drift.
    assert np.ptp(start[0], axis=0).max() < 1.e-4
    assert (start[:, :, 0] > 1.2).mean() > .06
    assert ((start[:, :, 2] - start[:, :, 0]) > .48).mean() > .2
    assert np.abs(start-later).mean() > .01


def check_effects(ctx):
    x, y = grid()
    radius = np.hypot(x*2.-1., y*2.-1.)
    for name in ('HeatRibbon', 'EnergyGate', 'Shockwave', 'StarSpark', 'EmberFlame'):
        render = shader(ctx, name, 1, """
            float2 FXUV=tex0.Load(ij).xy; float Seconds=tex0.Load(ij).z;
        """)
        image = render(np.stack([x, y, x*0.], 2))
        moved = render(np.stack([x, y, x*0.+.38], 2))
        assert image.min() >= 0. and image.max() > 1.
        assert np.abs(image-moved).max() > .05, name
        # A black additive border contributes no visible rectangle.
        assert image[[0, -1], :, :].max() < .01
        if name == 'HeatRibbon':
            assert image[abs(y-.5)<.02].min() > 2.
            red, _, blue = image.transpose(2, 0, 1)
            flank = (abs(y-.5) > .09) & (abs(y-.5) < .24)
            assert (red-blue)[flank].max() > 1. and (blue-red)[flank].max() > 1.
        elif name in ('EnergyGate', 'Shockwave'):
            assert image[radius < .17].max() == 0.
            assert image[radius > 1.].max() == 0.
            if name == 'EnergyGate':
                assert image[abs(radius-.78)<.005, 2].min() > 1.5
        elif name == 'StarSpark':
            assert image[radius < .06].mean() > image[radius > .65].mean()+2.
            assert image[95, 143].mean() > 3.*image[130, 130].mean()


def check_tide(ctx):
    tide = shader(ctx, 'Tide', 3, """
        float3 WaterPos=tex0.Load(ij).xyz; float Seconds=tex0.Load(ij).w;
        float3 EyeRay=tex1.Load(ij).xyz; float3 SunDir=float3(.40087,.5518,.73135);
        float OpaqueZ=tex2.Load(ij).r; float WaterZ=tex2.Load(ij).g;
    """)
    x, y = grid()
    # A rectangular bridge footing and a sloped shoreline in the same frame.
    # Changing only scene depth must move the foam to the new contact point.
    footing = np.maximum(abs(x-.56)-.15, abs(y-.48)-.12)*800.
    gap = np.minimum(x*360., np.maximum(footing, 0.))
    zero = x*0.

    def render(depth, t=0., slope=1.):
        eye = np.broadcast_to([np.sqrt(1.-slope*slope), 0., slope], x.shape+(3,))
        return tide(np.stack([x*800.+124000., y*800., zero-2100., zero+t], 2),
                    eye, np.stack([5000.+depth/slope, zero+5000.], 2))

    shore = render(gap)
    assert shore[gap < 1.].min() > 1.45
    assert (shore[gap > 45., 0] < 1.3).all()
    assert (np.abs(shore-render(gap, 1.2))[gap < 42.]).mean() > .06
    shallow, deep = render(zero+58.), render(zero+940.)
    assert deep[:, :, 2].mean() > deep[:, :, 1].mean()
    assert shallow[:, :, 1].mean() > deep[:, :, 1].mean()+.54
    assert deep[gap < 1., 0].mean() < .15
    assert render(gap, slope=.32)[gap < 1.].min() > 1.45


def check_wind(ctx):
    # Compile the actual vertex stage as well as evaluating it over a grid.
    with tempfile.TemporaryDirectory() as tmp:
        hlsl = Path(tmp)/'sway.vert.hlsl'
        spirv = hlsl.with_suffix('.spv')
        hlsl.write_text('float3 wind(float3 TreePos, float2 BranchUV, float Seconds){\n'
                        +(TOOLS/'CanopyWind.usf').read_text()+
                        '}\nfloat4 main(float3 p:POSITION,float3 w:TEXCOORD0):SV_Position'
                        '{return float4(p+wind(p,w.xy,w.z),1.);}')
        subprocess.run(['glslangValidator', '-D', '-e', 'main', '-V', hlsl, '-o', spirv], check=True)
        subprocess.run(['spirv-cross', spirv, '--msl', '--msl-version', '20100'],
                       stdout=subprocess.DEVNULL, check=True)
    wind = shader(ctx, 'CanopyWind', 2, """
        float3 TreePos=tex0.Load(ij).xyz;
        float2 BranchUV=tex1.Load(ij).xy; float Seconds=tex1.Load(ij).z;
    """)
    x, y = grid(72)
    xyz = np.stack([x*90000., y*33000., y*800.], 2)
    zero = x*0.
    roots = wind(xyz, np.stack([zero, zero, y*70.], 2))
    assert not np.any(roots)
    tips = np.stack([zero+1., zero+1., x*90.], 2)
    delta = wind(xyz, tips)
    assert np.linalg.norm(delta, axis=2).max() < 12.
    assert np.abs(delta-wind(xyz, tips+[0., 0., .7])).mean() > .5

    for name in ('Maple', 'Blossom', 'Vines', 'Wood0', 'Wood1', 'Wood2', 'Wood3'):
        data = (TOOLS.parent/'Content'/'District'/(name+'.street')).read_bytes()
        size, count = struct.unpack_from('<II', data)
        assert len(data) == 8+size*16+count*4
        pos = np.frombuffer(data, '<f4', size*4, 8).reshape(size, 4)[:, :3]
        tag = np.frombuffer(data, 'u1', size*16, 8).reshape(size, 16)[:, 15]
        tris = np.frombuffer(data, '<u4', count, 8+size*16).reshape(-1, 3)
        a, b, c = pos[tris].transpose(1, 0, 2)
        assert np.isfinite(pos).all() and np.linalg.norm(np.cross(b-a, c-a), axis=1).min() > .001
        if name.startswith('Wood'):
            assert set(tag) == {0, 1, 2, 3, 4}
        else:
            assert tag.max() == 255 and tag.min() == 0
            if name != 'Vines':
                assert tag[pos[:, 2] < 115.].max() == 0


if __name__ == '__main__':
    context = moderngl.create_standalone_context(backend='egl', require=430)
    for test in (check_daylight, check_effects, check_tide, check_wind):
        test(context)
        print(test.__name__, 'passed')
