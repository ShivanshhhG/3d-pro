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
    return tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew())


def node(kind, x, y):
    return edit.create_material_expression(mat, kind, x, y)


def output(value, prop):
    assert edit.connect_material_property(value, '', getattr(u.MaterialProperty, 'MP_' + prop))


def save():
    edit.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError('Material save failed')


for name, metal, rough, glow in [('Alloy', .65, .23, False), ('Glass', .48, .14, False),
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
