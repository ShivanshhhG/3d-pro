import unreal
from pathlib import Path

tools = Path("/Users/shivanshgoel/Desktop/HOLOGRAMS/H1/3d-pro/Tools")
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
dest = "/Game/HarborGenerated/Humans/MAN1_Rigged"

# 1. Import rigged MAN1 Skeletal Mesh
task = unreal.AssetImportTask()
task.filename = str(tools / "MAN1_Rigged.fbx")
task.destination_path = dest
task.destination_name = "MAN1_Rigged"
task.automated = True
task.replace_existing = True
task.save = True

ui = unreal.FbxImportUI()
ui.import_mesh = True
ui.import_as_skeletal = True
ui.import_animations = False
ui.import_materials = False
ui.import_textures = False
ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
ui.skeletal_mesh_import_data.set_editor_property("import_morph_targets", False)
ui.skeletal_mesh_import_data.set_editor_property("update_skeleton_reference_pose", True)
ui.skeletal_mesh_import_data.set_editor_property("use_t0_as_ref_pose", True)
task.options = ui

asset_tools.import_asset_tasks([task])
assets = unreal.EditorAssetLibrary.list_assets(dest, recursive=True, include_folder=False)
print(f"MAN1_Rigged assets ({len(assets)}):")
for a in assets:
    print("  ", a)

sk_mesh = None
skeleton = None
for a in assets:
    obj = unreal.EditorAssetLibrary.load_asset(a)
    if isinstance(obj, unreal.SkeletalMesh):
        sk_mesh = obj
    elif isinstance(obj, unreal.Skeleton):
        skeleton = obj

if not sk_mesh:
    print("ERROR: SkeletalMesh not found!")
    raise SystemExit(1)

if not skeleton:
    skeleton = sk_mesh.get_editor_property("skeleton")

print(f"Found SkeletalMesh={sk_mesh.get_path_name()}, Skeleton={skeleton.get_path_name()}")

# Print first 10 bone names & bounding box size
b = sk_mesh.get_bounds()
print(f"Bounds origin={b.origin}, box_extent={b.box_extent}")

# 2. Re-apply saved original 4K PBR Material_001 onto ALL material slots
orig_mat = unreal.EditorAssetLibrary.load_asset("/Game/HarborGenerated/Humans/MAN1/MAN1/Materials/Material_001.Material_001")
if orig_mat:
    mats = list(sk_mesh.get_editor_property("materials"))
    print(f"Applying original Material_001 to {len(mats)} slot(s)")
    for i in range(len(mats)):
        mats[i].set_editor_property("material_interface", orig_mat)
    sk_mesh.set_editor_property("materials", mats)
    unreal.EditorAssetLibrary.save_loaded_asset(sk_mesh)
else:
    print("WARNING: original Material_001 not found")

# 3. Import Mixamo mocap clips directly onto the MAN1_Rigged skeleton
anim_dest = f"{dest}/Anims"
clips = [
    ("MAN1_Walk", tools / "Mocap" / "10-WalkCycle_01_MIXAMO_769.fbx"),
    ("MAN1_WalkCool", tools / "Mocap" / "11-WalkCycle_Cool_MIXAMO_WHS_segment.fbx"),
    ("MAN1_Run", tools / "Mocap" / "05-running-treadmill.fbx"),
    ("MAN1_RunInjured", tools / "Mocap" / "06-runninginjured-treadmill.fbx"),
]

for aname, apath in clips:
    at = unreal.AssetImportTask()
    at.filename = str(apath)
    at.destination_path = anim_dest
    at.destination_name = aname
    at.automated = True
    at.replace_existing = True
    at.save = True

    aui = unreal.FbxImportUI()
    aui.import_mesh = False
    aui.import_as_skeletal = False
    aui.import_animations = True
    aui.import_materials = False
    aui.import_textures = False
    aui.skeleton = skeleton
    aui.anim_sequence_import_data.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    aui.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    at.options = aui

    asset_tools.import_asset_tasks([at])
    print(f"Imported anim {aname}: done")

all_anims = unreal.EditorAssetLibrary.list_assets(anim_dest, recursive=True, include_folder=False)
print(f"Final anim assets ({len(all_anims)}):")
for a in all_anims:
    obj = unreal.EditorAssetLibrary.load_asset(a)
    if isinstance(obj, unreal.AnimSequence):
        print(f"  {a}  len={obj.get_play_length():.2f}s  frames={obj.get_number_of_sampled_keys()}")
    else:
        print(f"  {a}")
