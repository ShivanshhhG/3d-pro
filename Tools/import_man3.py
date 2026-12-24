import unreal

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
dest = "/Game/HarborGenerated/Humans/MAN3"
task = unreal.AssetImportTask()
task.filename = "/Users/shivanshgoel/Desktop/HOLOGRAMS/H1/3d-pro/Tools/MAN3.glb"
task.destination_path = dest
task.destination_name = "MAN3"
task.automated = True
task.replace_existing = True
task.save = True
asset_tools.import_asset_tasks([task])
assets = unreal.EditorAssetLibrary.list_assets(dest, recursive=True, include_folder=False)
print(f"Imported MAN3: {len(assets)} assets")
for a in assets:
    print("  ", a)
