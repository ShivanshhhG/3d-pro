"""Headless shader checks. Requires glslangValidator, spirv-cross, NumPy and ModernGL/EGL.

Use the actual custom-node HLSL, substituting texture inputs for Unreal's graph pins.
This checks pixels in isolation and does not build UE or emulate its tone mapper.
"""
from pathlib import Path
import subprocess
import tempfile

import moderngl
import numpy as np

TOOLS = Path(__file__).resolve().parents[1] / 'Tools'
VERTEX = """#version 430
void main() {
    vec2 p = vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position = vec4(p*2.-1.,0.,1.);
}"""


def shader(ctx, name, count, inputs):
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / (name + '.frag.hlsl')
        spirv = path.with_suffix('.spv')
        declarations = [f'Texture2D<float4> tex{i} : register(t{i});' for i in range(count)]
        path.write_text('\n'.join(declarations + [
            'float3 main(float4 pos:SV_Position):SV_Target {',
            'int3 ij = int3(pos.xy,0);', inputs, (TOOLS / (name + '.usf')).read_text(), '}']))
        subprocess.run(['glslangValidator', '-D', '-e', 'main', '-V', path, '-o', spirv], check=True)
        subprocess.run(['spirv-cross', spirv, '--msl', '--msl-version', '20100'],
                       stdout=subprocess.DEVNULL, check=True)
        glsl = subprocess.check_output(['spirv-cross', spirv, '--version', '430',
                                        '--combined-samplers-inherit-bindings'], text=True)
    program = ctx.program(vertex_shader=VERTEX, fragment_shader=glsl)
    quad = ctx.vertex_array(program, [])

    def render(*arrays):
        h, w = arrays[0].shape[:2]
        targets = []
        frame = ctx.simple_framebuffer((w, h), components=4, dtype='f4')
        try:
            for i, array in enumerate(arrays):
                data = np.ascontiguousarray(array, dtype='f4')
                assert data.shape[:2] == (h, w)
                texture = ctx.texture((w, h), data.shape[2], data.tobytes(), dtype='f4')
                targets.append(texture)
                texture.use(i)
            frame.use()
            quad.render(vertices=3)
            result = np.frombuffer(frame.read(components=3, dtype='f4'), 'f4').reshape(h, w, 3)
            assert np.isfinite(result).all()
            return result
        finally:
            frame.release()
            for texture in targets:
                texture.release()
    return render


def check_surface(ctx):
    surface = shader(ctx, 'CelShade', 5, """
        float3 Pigment=tex0.Load(ij).rgb, SurfaceN=tex1.Load(ij).rgb;
        float3 ToEye=tex2.Load(ij).rgb, SunDir=tex3.Load(ij).rgb;
        float RimStrength=tex4.Load(ij).r, TealMix=tex4.Load(ij).g, Sheen=tex4.Load(ij).b;
    """)
    # Face the camera squarely at each normal to isolate the diffuse bands.
    z = np.linspace(-1., 1., 1024)
    normals = np.stack([np.sqrt(1.-z*z), np.zeros_like(z), z], axis=1)
    n = np.broadcast_to(normals, (4, len(z), 3))
    eye = np.broadcast_to([0., 1., 0.], n.shape)
    sun = np.broadcast_to([0., 0., 1.], n.shape)
    pigment = np.full(n.shape, 0.35)
    for mix in (0.12, 0.93):
        params = np.broadcast_to([0.8, mix, 0.], n.shape)
        bands = surface(pigment, n, n, sun, params)
        _, counts = np.unique(bands[0].round(4), axis=0, return_counts=True)
        assert sum(counts > 20) == 3 and sum(counts[counts > 20]) > 1000
        low, mid, high = bands[0, [0, 512, -1]]
        assert low.mean() < mid.mean() < high.mean()
        assert low[2] > low[0] and high[0] > high[2]
        assert surface(pigment*0, n, n, sun, params).min() > 0.
        assert (surface(pigment, n, eye, sun, params) - bands).mean() > 0.35


def check_ink(ctx):
    offsets = ('NW', 'N', 'NE', 'W', 'C', 'E', 'SW', 'S', 'SE')
    inputs = ['float3 SceneRGB=tex0.Load(ij).rgb;', 'uint w,h; tex1.GetDimensions(w,h);']
    inputs.append('float2 ViewPixels=float2(w,h), ViewFrac=pos.xy/ViewPixels;')
    inputs.append('float3 ScenePos=float3(0,0,tex0.Load(ij).a); float Waterline=-2100.;')
    for i, direction in enumerate(offsets):
        offset = f'int2({i%3-1},{i//3-1})'
        inputs.append(f'float Depth{direction}=tex1.Load(int3(clamp(ij.xy+{offset},'
                      'int2(0,0),int2(w-1,h-1)),0)).r;')
    ink = shader(ctx, 'HarborInk', 2, '\n'.join(inputs))
    rgb = np.random.default_rng(78).uniform(.4, 1., (32, 40, 3)).astype('f4')
    depth = np.ones((32, 40, 1), 'f4')
    # Neither texture detail nor perspective on a continuous plane is an edge.
    assert np.array_equal(ink(rgb, depth*300), rgb)
    plane = 10000. / np.linspace(1., 6., 32)[:, None, None]
    assert np.array_equal(ink(rgb, depth*plane), rgb)
    # Against a nearby building, ink the character, leaving background and
    # flat interior unchanged. Cross-check horizontal and vertical gradients.
    depth[:, :20] = 300.
    depth[:, 20:] = 1450.
    rgb[:16] = [.9, .45, .4]
    rgb[16:] = [.4, .45, .9]
    edged = ink(rgb, depth)
    assert np.array_equal(edged[:, 20:], rgb[:, 20:])
    assert np.array_equal(edged[:, :19], rgb[:, :19])
    assert np.allclose(ink(rgb.transpose(1, 0, 2), depth.transpose(1, 0, 2)),
                       edged.transpose(1, 0, 2))
    assert (edged[1:-1, 19] < rgb[1:-1, 19]).all()
    assert edged[4, 19, 0] > edged[4, 19, 2] and edged[20, 19, 2] > edged[20, 19, 0]
    # A column continues underwater. Ink stops where its base meets the sea.
    xyz_height = np.full_like(depth, -2099.)
    xyz_height[16:] = -2101.
    pier = ink(np.concatenate((rgb, xyz_height), axis=2), depth)
    assert np.array_equal(pier[:16], edged[:16])
    assert np.array_equal(pier[16:], rgb[16:])
    for sky in (0., 725000., 1.e8):
        loss = []
        for distance in (300., 5500., 15000., 28000., 42000., 90000.):
            depth.fill(sky)
            depth[6:26, 7:33] = distance
            out = ink(rgb, depth)
            assert np.array_equal(out[depth[..., 0] == sky], rgb[depth[..., 0] == sky])
            assert np.array_equal(out[7:25, 8:32], rgb[7:25, 8:32])
            loss.append((rgb - out).sum())
        assert loss[0] == loss[1] > loss[2] > loss[3] > loss[4] == loss[5] == 0.


if __name__ == '__main__':
    context = moderngl.create_standalone_context(backend='egl', require=430)
    check_surface(context)
    check_ink(context)
    print('Cel bands, colour, rim, sky, flat planes and outline falloff passed.')
