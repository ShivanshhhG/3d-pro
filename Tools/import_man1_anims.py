import unreal
from pathlib import Path

unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

tools = Path("/Users/shivanshgoel/Desktop/HOLOGRAMS/H1/3d-pro/Tools")
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
dest = "/Game/HarborGenerated/Humans/MAN1_Rigged"
anim_dest = f"{dest}/Anims"

skeleton = unreal.EditorAssetLibrary.load_asset(f"{dest}/MAN1_Rigged_Skeleton.MAN1_Rigged_Skeleton")
assert skeleton, "Skeleton missing!"

# Clear previous files cleanly
for old in unreal.EditorAssetLibrary.list_assets(anim_dest, recursive=True, include_folder=False):
    unreal.EditorAssetLibrary.delete_asset(old)

# Import ONLY the Mixamo-rigged clips from the zip (matching MAN1_Rigged_Skeleton's mixamorig:* bone names!)
clips = [
    ("MAN1_Walk", tools / "Mocap" / "10-WalkCycle_01_MIXAMO_769.fbx"),
    ("MAN1_WalkCool", tools / "Mocap" / "11-WalkCycle_Cool_MIXAMO_WHS_segment.fbx"),
]

lines = []
for aname, apath in clips:
    at = unreal.AssetImportTask()
    at.filename = str(apath)
    at.destination_path = anim_dest
    at.destination_name = aname
    at.automated = True
    at.replace_existing = True
    at.save = True

    aui = unreal.FbxImportUI()
    aui.automated_import_should_detect_type = False
    aui.import_mesh = False
    aui.import_as_skeletal = False
    aui.import_animations = True
    aui.import_materials = False
    aui.import_textures = False
    aui.create_physics_asset = False
    aui.skeleton = skeleton
    aui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    aui.anim_sequence_import_data.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    aui.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    aui.anim_sequence_import_data.set_editor_property("snap_to_closest_frame_boundary", True)
    at.options = aui
    asset_tools.import_asset_tasks([at])
    lines.append(f"Imported {aname}: {list(at.imported_object_paths)}")
    for op in at.imported_object_paths:
        obj = unreal.EditorAssetLibrary.load_asset(op)
        if obj:
            unreal.EditorAssetLibrary.save_loaded_asset(obj)
            if isinstance(obj, unreal.AnimSequence):
                lines.append(f"  SAVED AnimSequence: {op} len={obj.get_play_length():.2f}s")
            else:
                lines.append(f"  SAVED {type(obj).__name__}: {op}")

with open("/tmp/man1_anims.txt", "w") as f:
    f.write("\n".join(lines) + "\n")
