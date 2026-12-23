"""Run once via the Mac launcher in Unreal's editor commandlet."""
import unreal as u
from pathlib import Path

edit = u.MaterialEditingLibrary
folder = '/Game/HarborGenerated'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)


def material(name, *, refresh=False):
    path = folder + '/' + name
    if assets.does_asset_exist(path):
        if not refresh:
            return None
        # Rebuild changed graphs in place, retaining existing asset references.
        result = assets.load_asset(path)
        if not isinstance(result, u.Material):
            raise RuntimeError('Expected a generated material at ' + path)
        edit.delete_all_material_expressions(result)
    else:
        result = tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew())
        if not result:
            raise RuntimeError('Cannot create ' + path)
    if name in ('CityTint', 'CrowdPaint', 'BoulevardStone', 'MarketLeaves', 'CityGlow', 'CityMetal', 'CityGlass', 'MetroRoad', 'MetroWall', 'CurtainGlass', 'Lacquer'):
        result.set_editor_property('used_with_instanced_static_meshes', True)
    return result


def node(kind, x, y):
    return edit.create_material_expression(mat, kind, x, y)


def output(value, prop):
    if not edit.connect_material_property(value, '', getattr(u.MaterialProperty, 'MP_' + prop)):
        raise RuntimeError('Cannot connect ' + prop + ' on ' + mat.get_name())


def save():
    errors = edit.recompile_material(mat)
    if errors:
        raise RuntimeError(f'{mat.get_name()} failed to compile:\n' + '\n'.join(errors))
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError('Material save failed: ' + mat.get_name())


def link(source, target, pin):
    if not edit.connect_material_expressions(source, '', target, pin):
        raise RuntimeError('Cannot connect ' + pin + ' on ' + mat.get_name())


def expression(code, sources, output_type, x, y):
    target = node(u.MaterialExpressionCustom, x, y)
    pins = []
    for name in sources:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    target.set_editor_property('inputs', pins)
    target.set_editor_property('output_type', output_type)
    target.set_editor_property('code', code)
    for name, source in sources.items():
        link(source, target, name)
    return target


def custom(prop, code, sources, y):
    kind = (u.CustomMaterialOutputType.CMOT_FLOAT1 if prop in ('ROUGHNESS', 'OPACITY', 'OPACITY_MASK')
            else u.CustomMaterialOutputType.CMOT_FLOAT3)
    output(expression(code, sources, kind, -380, y), prop)


def color_parameter(x, y):
    color = node(u.MaterialExpressionVectorParameter, x, y)
    color.set_editor_property('parameter_name', 'Color')
    color.set_editor_property('default_value', u.LinearColor(1, 1, 1, 1))
    return color


def scalar(name, value, y):
    parameter = node(u.MaterialExpressionScalarParameter, -980, y)
    parameter.set_editor_property('parameter_name', name)
    parameter.set_editor_property('default_value', value)
    return parameter


def sunlight(x, y):
    sun = node(u.MaterialExpressionSkyAtmosphereLightDirection, x, y)
    sun.set_editor_property('light_index', 0)
    return sun


def shader(name):
    return Path(__file__).with_name(name + '.usf').read_text()


def canopy_wind():
    # StreetMesh puts trunk stiffness and tip flutter in UV1, separate from
    # the cutout atlas in UV0. No per-frame CPU edits to tree transforms.
    weights = node(u.MaterialExpressionTextureCoordinate, -980, 1100)
    weights.set_editor_property('coordinate_index', 1)
    rest = node(u.MaterialExpressionWorldPosition, -980, 1280)
    rest.set_editor_property('world_position_shader_offset',
                             u.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    mat.set_editor_property('max_world_position_offset_displacement', 12.0)
    custom('WORLD_POSITION_OFFSET', shader('CanopyWind'), {
        'BranchUV': weights,
        'TreePos': rest,
        'Seconds': node(u.MaterialExpressionTime, -980, 1460),
    }, 890)


# A single painted lighting model. Emit the final bands directly so PBR
# lighting cannot smooth them back out or crush their cool shadow colours.
cel_code = shader('CelShade')
for name, rim, teal, sheen in [
        ('Alloy',        1.18, 0.12, 1.00),
        ('CrowdPaint',   0.76, 0.24, 0.08),
        ('CityTint',     0.49, 0.55, 0.00),
        ('MarketLeaves', 0.34, 0.65, 0.00)]:
    mat = material(name, refresh=True)
    mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    pigment = (node(u.MaterialExpressionVertexColor, -980, -480)
               if name in ('CrowdPaint', 'MarketLeaves') else color_parameter(-980, -480))
    custom('EMISSIVE_COLOR', cel_code, {
        'Pigment': pigment,
        'SurfaceN': node(u.MaterialExpressionPixelNormalWS, -980, -230),
        'ToEye': node(u.MaterialExpressionCameraVectorWS, -980, -60),
        'SunDir': sunlight(-980, 110),
        'RimStrength': scalar('RimStrength', rim, 280),
        'TealMix': scalar('TealMix', teal, 450),
        'Sheen': scalar('Sheen', sheen, 620),
    }, 0)
    if name == 'MarketLeaves':
        mat.set_editor_property('two_sided', True)
        canopy_wind()
    save()


# Use native scene-texture expressions for the lookups. Unreal handles view
# rects, scene texture binding and linear depth conversion on Metal and DX.
def scene_sample(texture_id, y, uv=None):
    sample = node(u.MaterialExpressionSceneTexture, -830, y)
    sample.set_editor_property('scene_texture_id', texture_id)
    sample.set_editor_property('filtered', False)
    if uv is not None:
        link(uv, sample, '')
    return sample


mat = material('HarborInk', refresh=True)
mat.set_editor_property('material_domain', u.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property('blendable_location', u.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
screen = node(u.MaterialExpressionScreenPosition, -1750, -140)
size = node(u.MaterialExpressionViewSize, -1750, 100)
ink = {'SceneRGB': scene_sample(u.SceneTextureId.PPI_POST_PROCESS_INPUT0, -1240),
       'ViewFrac': screen, 'ViewPixels': size,
       'ScenePos': node(u.MaterialExpressionWorldPosition, -830, 1230),
       'Waterline': scalar('Waterline', -1000000.0, 1430)}
for i, direction in enumerate(('NW', 'N', 'NE', 'W', 'C', 'E', 'SW', 'S', 'SE')):
    dx, dy = i % 3 - 1, i // 3 - 1
    y = (i-4)*245
    uv = None
    if dx or dy:
        # ScreenPosition's first output is ViewportUV. Keep each neighbour
        # inside this viewport, including at the edge of an editor subview.
        offset = ('float2 px = rcp(max(ScreenSize.xy, 1.0));\n'
                  f'return clamp(ScreenUV.xy + float2({dx}, {dy})*px, 0.5*px, 1.0-0.5*px);')
        uv = expression(offset, {'ScreenUV': screen, 'ScreenSize': size},
                        u.CustomMaterialOutputType.CMOT_FLOAT2, -1310, y)
    ink['Depth' + direction] = scene_sample(u.SceneTextureId.PPI_SCENE_DEPTH, y, uv)
custom('EMISSIVE_COLOR', Path(__file__).with_name('HarborInk.usf').read_text(), ink, -100)
save()


for name, metal, rough, glow in [('CityMetal', .54, .32, False),
                                  ('CityGlow', 0, 0, True), ('CityGlass', .26, .25, False),
                                  ('Glass', .48, .14, False), ('Lamp', 0, 0, True)]:
    mat = material(name)
    if not mat:
        continue
    col = color_parameter(-500, -220)
    if glow:
        mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
        output(col, 'EMISSIVE_COLOR')
    else:
        output(col, 'BASE_COLOR')
        for i, (key, val) in enumerate([('METALLIC', metal), ('ROUGHNESS', rough)]):
            c = node(u.MaterialExpressionConstant, -300, 150*i)
            c.set_editor_property('r', val)
            output(c, key)
    save()

mat = material('BoulevardStone')
if mat:
    stone = Path(__file__).with_name('Promenade.usf').read_text()
    pos = node(u.MaterialExpressionWorldPosition, -920, 0)
    for i, (prop, code) in enumerate([
        ('BASE_COLOR', stone),
        ('ROUGHNESS','float2 q=Pos.xy*.014; float wet=sin(q.x+cos(q.y))+sin(q.y*.72+sin(q.x*.6)); return .14+.56*smoothstep(-.6,.55,wet);')]):
        expr = node(u.MaterialExpressionCustom,-440, i*240)
        pin = u.CustomInput()
        pin.set_editor_property('input_name','Pos')
        expr.set_editor_property('inputs',[pin])
        expr.set_editor_property('code',code)
        expr.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT1 if i else u.CustomMaterialOutputType.CMOT_FLOAT3)
        assert edit.connect_material_expressions(pos,'',expr,'Pos')
        output(expr,prop)
    save()

for name in ('DaySky', 'Eclipse'):
    mat = material(name, refresh=True)
    mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('is_sky', True)
    sky = {'EyeRay': node(u.MaterialExpressionCameraVectorWS, -900, 0),
           'Seconds': node(u.MaterialExpressionTime, -900, 180)}
    if name == 'DaySky':
        sky['SunDir'] = sunlight(-900, 360)
    custom('EMISSIVE_COLOR', shader(name), sky, 0)
    save()

# Share a single original painted texture across all four window displays.
atlas_path = folder + '/Arcade'
if not assets.does_asset_exist(atlas_path):
    task = u.AssetImportTask()
    for key, value in dict(filename=str(Path(__file__).with_name('Arcade.png')),
                           destination_path=folder, automated=True, save=True).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
atlas = assets.load_asset(atlas_path)
if atlas:
    mat = material('WindowArt')
    if mat:
        mat.set_editor_property('two_sided', True)
        mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
        tex = node(u.MaterialExpressionTextureSample, -650, -200)
        tex.set_editor_property('texture', atlas)
        scale = node(u.MaterialExpressionMultiply, -250, -200)
        scale.set_editor_property('const_b', 2.2)
        assert edit.connect_material_expressions(tex, 'RGB', scale, 'A')
        output(scale, 'EMISSIVE_COLOR')
        save()

mat = material('Tide', refresh=True)
mat.set_editor_property('blend_mode', u.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property('translucency_pass', u.MaterialTranslucencyPass.MTP_BEFORE_DOF)
mat.set_editor_property('compute_fog_per_pixel', True)
depth_fade = node(u.MaterialExpressionDepthFade, -980, 640)
depth_fade.set_editor_property('fade_distance_default', 160.0)
depth_fade.set_editor_property('opacity_default', 1.0)
scene_depth = node(u.MaterialExpressionSceneDepth, -980, 230)
scene_depth.set_editor_property('input_mode', u.MaterialSceneAttributeInputMode.OFFSET_FRACTION)
custom('EMISSIVE_COLOR', shader('Tide'), {
    'WaterPos': node(u.MaterialExpressionWorldPosition, -980, -500),
    'Seconds': node(u.MaterialExpressionTime, -980, -320),
    'EyeRay': node(u.MaterialExpressionCameraVectorWS, -980, -140),
    'SunDir': sunlight(-980, 40),
    'OpaqueZ': scene_depth,
    'WaterZ': node(u.MaterialExpressionPixelDepth, -980, 435),
}, 0)
custom('OPACITY', 'return lerp(.78, .97, Fade);', {'Fade': depth_fade}, 500)
save()

# RGB goes to zero outside the SDF. Disable vertex fog so the transparent
# corners of a large additive billboard can never form a glowing rectangle.
for name in ('HeatRibbon', 'EnergyGate', 'Shockwave', 'StarSpark', 'EmberFlame', 'SmokePlume'):
    mat = material(name, refresh=True)
    smoke = name == 'SmokePlume'
    mat.set_editor_property('used_with_instanced_static_meshes', True)
    mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('blend_mode', u.BlendMode.BLEND_TRANSLUCENT if smoke else u.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property('translucency_pass', u.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('use_translucency_vertex_fog', False)
    sprite = {'FXUV': node(u.MaterialExpressionTextureCoordinate, -980, -250),
              'Seconds': node(u.MaterialExpressionTime, -980, -60)}
    strength = node(u.MaterialExpressionPerInstanceCustomData, -980, 260)
    strength.set_editor_property('data_index', 0)
    strength.set_editor_property('const_default_value', 1.0)
    interpolated = node(u.MaterialExpressionVertexInterpolator, -680, 300)
    link(strength, interpolated, '')
    if smoke:
        # Smoke absorbs light. Give it a cool, scalloped translucent mask.
        custom('EMISSIVE_COLOR', 'return lerp(float3(.043,.048,.08),float3(.22,.24,.32),FXUV.y);',
               {'FXUV': sprite['FXUV']}, -100)
        custom('OPACITY', '''
float2 p = FXUV.xy*2.-1.;
float a = atan2(p.y,p.x+1.e-7);
float edge = .69+.075*sin(5.*a-Seconds*2.)+.044*sin(9.*a+Seconds*1.5);
return Strength*(1.-smoothstep(.18,edge+.13,length(p)));
''', {**sprite, 'Strength': interpolated}, 300)
    else:
        custom('EMISSIVE_COLOR', shader(name), sprite, -100)
        output(interpolated, 'OPACITY')
    save()

# Instanced tower glass and vehicle clear coat. All inputs are mesh or world data.
for name, metallic, roughness in [('MetroRoad', .04, .61), ('MetroWall', .31, .29), ('CurtainGlass', .52, .23), ('Lacquer', .38, .21)]:
    mat = material(name)
    if not mat:
        continue
    spec = [('ViewDir', u.MaterialExpressionCameraVectorWS), ('Nrm', u.MaterialExpressionPixelNormalWS)]
    if name == 'Lacquer':
        spec.append(('PaintRGB', u.MaterialExpressionVertexColor))
    else:
        spec.append(('Coord', u.MaterialExpressionWorldPosition))
    surface = node(u.MaterialExpressionCustom, -380, 0)
    pins = []
    for key, kind in spec:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', key)
        pins.append(pin)
    surface.set_editor_property('inputs', pins)
    surface.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
    surface.set_editor_property('code', Path(__file__).with_name(name+'.usf').read_text())
    for i, (key, kind) in enumerate(spec):
        assert edit.connect_material_expressions(node(kind, -820, i*230), '', surface, key)
    output(surface, 'BASE_COLOR')
    for i, (key, value) in enumerate([('ROUGHNESS', roughness), ('METALLIC', metallic)]):
        constant = node(u.MaterialExpressionConstant, -300, 300+i*120)
        constant.set_editor_property('r', value)
        output(constant, key)
    save()

# Versioned assets let an existing installation adopt the scans without removing user content.
def scan(stem):
    path = folder + '/' + stem
    if not assets.does_asset_exist(path):
        task = u.AssetImportTask()
        for key, value in dict(filename=str(Path(__file__).with_name('Surfaces') / (stem + ('.png' if stem == 'Bough' else '.jpg'))),
                               destination_path=folder, automated=True, save=True).items():
            task.set_editor_property(key, value)
        tools.import_asset_tasks([task])
    image = assets.load_asset(path)
    if not image:
        raise RuntimeError('Surface import failed: ' + stem)
    return image


def tex_object(stem, y):
    sample = node(u.MaterialExpressionTextureObject, -950, y)
    image = scan(stem)
    sample.set_editor_property('texture', image)
    if image.get_editor_property('compression_settings') == u.TextureCompressionSettings.TC_GRAYSCALE:
        sample.set_editor_property('sampler_type', u.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE)
    return sample


for name, road_scan, pin in [('HarborRain', 'HarborScan', 'Pos'), ('AvenueRain', 'AvenueScan', 'Coord')]:
    mat = material(name, refresh=True)
    if mat:
        mat.set_editor_property('used_with_instanced_static_meshes', True)
        coord = node(u.MaterialExpressionWorldPosition, -950, 0)
        base = shader(road_scan)
        custom('BASE_COLOR', base, {pin:coord, 'Bitumen':tex_object('asphalt_02', 250),
                                     'Slab':tex_object('concrete_pavement', 480)}, 0)
        custom('ROUGHNESS', Path(__file__).with_name('Wet.usf').read_text(),
               {'Coord':coord, 'Wear':tex_object('RoadWear', 720), 'SunDir':sunlight(-950, 1090),
                'ClockS':node(u.MaterialExpressionTime, -950, 910)}, 470)
        save()

for name in ('RidgeStone','Tenement','Masonry'):
    mat = material(name)
    if mat:
        mat.set_editor_property('used_with_instanced_static_meshes', True)
        feeds = {'Coord':node(u.MaterialExpressionWorldPosition, -950, 0),
                 'Nrm':node(u.MaterialExpressionPixelNormalWS, -950, 240),
                 'SurfaceTex':tex_object('rock_wall_02' if name=='RidgeStone' else 'brick_wall_001', 510)}
        if name == 'Tenement':
            feeds['ViewDir'] = node(u.MaterialExpressionCameraVectorWS,-950,730)
            custom('BASE_COLOR', Path(__file__).with_name('TowerScan.usf').read_text(),feeds,0)
            display = node(u.MaterialExpressionTextureObject,-950,840)
            display.set_editor_property('texture', atlas)
            custom('EMISSIVE_COLOR', Path(__file__).with_name('Offices.usf').read_text(),
                   {'Coord':feeds['Coord'],'Nrm':feeds['Nrm'],'DisplayTex':display},390)
        else:
            custom('BASE_COLOR', '''
float3 w=pow(abs(Nrm),4.);
w/=max(.001,w.x+w.y+w.z);
float3 p=Coord/SIZE_CM;
return 1.45*(w.x*Texture2DSample(SurfaceTex,SurfaceTexSampler,p.yz).rgb+
 w.y*Texture2DSample(SurfaceTex,SurfaceTexSampler,p.xz).rgb+
 w.z*Texture2DSample(SurfaceTex,SurfaceTexSampler,p.xy).rgb);
'''.replace('SIZE_CM','1650.' if name=='RidgeStone' else '310.'),feeds,0)
        save()

mat = material('Woodland', refresh=True)
if mat:
    mat.set_editor_property('used_with_instanced_static_meshes', True)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
    canopy_wind()
    uv = node(u.MaterialExpressionTextureCoordinate,-950,-310)
    spray = tex_object('Bough',-80)
    custom('OPACITY_MASK', '''
float cut=Texture2DSample(Spray,SpraySampler,CardUV.xy).a;
return CardUV.x>1.5 ? 1. : cut;
''', {'CardUV':uv,'Spray':spray},-420)
    custom('BASE_COLOR','''
float3 bark=Texture2DSample(Bark,BarkSampler,float2(Coord.x+Coord.y*.67,-Coord.z)/162.).rgb;
float3 leaf=Texture2DSample(Spray,SpraySampler,CardUV.xy).rgb;
return CardUV.x>1.5 ? bark*1.24 : leaf*Pigment*1.75;
''', {'CardUV':uv,'Spray':spray,'Bark':tex_object('bark_brown_02',130),
      'Coord':node(u.MaterialExpressionWorldPosition,-950,340),
      'Pigment':node(u.MaterialExpressionVertexColor,-950,540)},0)
    save()

for name, stem in [('Dunes','sand_01'), ('Meadow','leafy_grass')]:
    mat = material(name)
    if mat:
        mat.set_editor_property('used_with_instanced_static_meshes', True)
        custom('BASE_COLOR','''
float3 detail=Texture2DSample(GroundTex,GroundTexSampler,Coord.xy/330.).rgb;
float3 macroTint=Texture2DSample(GroundTex,GroundTexSampler,Coord.yx/2700.).rgb;
return detail*(.88+macroTint*1.6);
''',{'Coord':node(u.MaterialExpressionWorldPosition,-950,0),'GroundTex':tex_object(stem,210)},0)
        save()

mat = material('Parkland')
if mat:
    custom('BASE_COLOR', Path(__file__).with_name('Parkland.usf').read_text(),
           {'Coord':node(u.MaterialExpressionWorldPosition,-950,0),
            'RouteUV':node(u.MaterialExpressionTextureCoordinate,-950,180),
            'Lawn':tex_object('leafy_grass',360),'Soil':tex_object('forest_floor',540),
            'Dune':tex_object('sand_01',720),'Tar':tex_object('asphalt_02',900)},0)
    save()
