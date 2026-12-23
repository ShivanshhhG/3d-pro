"""Run once via the Mac launcher in Unreal's editor commandlet."""
import unreal as u
from pathlib import Path

edit = u.MaterialEditingLibrary
folder = '/Game/HarborGenerated'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)


def material(name):
    if assets.does_asset_exist(folder + '/' + name):
        return None
    result = tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    if name in ('CityTint', 'CrowdPaint', 'BoulevardStone', 'MarketLeaves', 'CityGlow', 'CityMetal', 'CityGlass', 'MetroRoad', 'MetroWall', 'CurtainGlass', 'Lacquer'):
        result.set_editor_property('used_with_instanced_static_meshes', True)
    return result


def node(kind, x, y):
    return edit.create_material_expression(mat, kind, x, y)


def output(value, prop):
    assert edit.connect_material_property(value, '', getattr(u.MaterialProperty, 'MP_' + prop))


def save():
    edit.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError('Material save failed')


mat = material('CrowdPaint')
if mat:
    output(node(u.MaterialExpressionVertexColor, -520, -180), 'BASE_COLOR')
    c = node(u.MaterialExpressionConstant, -300, 100)
    c.set_editor_property('r', .36)
    output(c, 'ROUGHNESS')
    save()

for name, metal, rough, glow in [('CityTint', 0, .65, False), ('CityMetal', .54, .32, False),
                                  ('CityGlow', 0, 0, True), ('CityGlass', .26, .25, False), ('Alloy', .65, .23, False), ('Glass', .48, .14, False),
                                  ('Lamp', 0, 0, True)]:
    mat = material(name)
    if not mat:
        continue
    col = node(u.MaterialExpressionVectorParameter, -500, -220)
    col.set_editor_property('parameter_name', 'Color')
    col.set_editor_property('default_value', u.LinearColor(1, 1, 1, 1))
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

mat = material('Eclipse')
if mat:
    mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('is_sky', True)
    shader = node(u.MaterialExpressionCustom, -350, 0)
    shader.set_editor_property('code', Path(__file__).with_name('Eclipse.usf').read_text())
    shader.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for key in ['EyeRay','Seconds']:
        item = u.CustomInput()
        item.set_editor_property('input_name',key)
        inputs.append(item)
    shader.set_editor_property('inputs',inputs)
    for key,kind,y in [('EyeRay',u.MaterialExpressionCameraVectorWS,0),('Seconds',u.MaterialExpressionTime,240)]:
        assert edit.connect_material_expressions(node(kind,-720,y),'',shader,key)
    output(shader,'EMISSIVE_COLOR')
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

# Three bands of painted light on the tree canopies, with sky-coloured shadows.
mat = material('MarketLeaves')
if mat:
    shade = node(u.MaterialExpressionCustom, -340, 0)
    pins = []
    for key in ('Pigment','Facing'):
        item = u.CustomInput()
        item.set_editor_property('input_name', key)
        pins.append(item)
    shade.set_editor_property('inputs', pins)
    shade.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
    shade.set_editor_property('code', '''
float l = dot(Facing,normalize(float3(.35,-.48,.8)));
float band = .48+.38*smoothstep(-.19,-.11,l)+.21*smoothstep(.52,.60,l);
return Pigment * lerp(float3(.68,.78,1.1),float3(1.16,1.,.82),saturate(l+.32))*band;
''')
    for name, kind, y in [('Pigment',u.MaterialExpressionVertexColor,-100),
                          ('Facing',u.MaterialExpressionPixelNormalWS,180)]:
        assert edit.connect_material_expressions(node(kind,-740,y),'',shade,name)
    output(shade,'BASE_COLOR')
    save()

mat = material('Tide')
if mat:
    wave = node(u.MaterialExpressionCustom, -400, 0)
    wave.set_editor_property('code', Path(__file__).with_name('Tide.usf').read_text())
    wave.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
    pins = []
    for key in ('WaterPos', 'Seconds', 'EyeRay'):
        pin = u.CustomInput()
        pin.set_editor_property('input_name', key)
        pins.append(pin)
    wave.set_editor_property('inputs', pins)
    for key, kind, y in [('WaterPos', u.MaterialExpressionWorldPosition, 0),
                         ('Seconds', u.MaterialExpressionTime, 220),
                         ('EyeRay', u.MaterialExpressionCameraVectorWS, 440)]:
        assert edit.connect_material_expressions(node(kind, -740, y), '', wave, key)
    output(wave, 'BASE_COLOR')
    shine = node(u.MaterialExpressionConstant, -310, 260)
    shine.set_editor_property('r', .19)
    output(shine, 'ROUGHNESS')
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
        scalar = node(u.MaterialExpressionConstant, -300, 300+i*120)
        scalar.set_editor_property('r', value)
        output(scalar, key)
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


def custom(prop, code, sources, y):
    target = node(u.MaterialExpressionCustom, -380, y)
    pins = []
    for name in sources:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    target.set_editor_property('inputs', pins)
    target.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT1 if prop in ('ROUGHNESS','OPACITY_MASK')
                               else u.CustomMaterialOutputType.CMOT_FLOAT3)
    target.set_editor_property('code', code)
    for name, source in sources.items():
        assert edit.connect_material_expressions(source, '', target, name)
    output(target, prop)


def tex_object(stem, y):
    sample = node(u.MaterialExpressionTextureObject, -950, y)
    image = scan(stem)
    sample.set_editor_property('texture', image)
    if image.get_editor_property('compression_settings') == u.TextureCompressionSettings.TC_GRAYSCALE:
        sample.set_editor_property('sampler_type', u.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE)
    return sample


for name, shader, pin in [('HarborRain', 'HarborScan', 'Pos'), ('AvenueRain', 'AvenueScan', 'Coord')]:
    mat = material(name)
    if mat:
        mat.set_editor_property('used_with_instanced_static_meshes', True)
        coord = node(u.MaterialExpressionWorldPosition, -950, 0)
        base = Path(__file__).with_name(shader+'.usf').read_text()
        custom('BASE_COLOR', base, {pin:coord, 'Bitumen':tex_object('asphalt_02', 250),
                                     'Slab':tex_object('concrete_pavement', 480)}, 0)
        custom('ROUGHNESS', Path(__file__).with_name('Wet.usf').read_text(),
               {'Coord':coord, 'Wear':tex_object('RoadWear', 720),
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

mat = material('Woodland')
if mat:
    mat.set_editor_property('used_with_instanced_static_meshes', True)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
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
