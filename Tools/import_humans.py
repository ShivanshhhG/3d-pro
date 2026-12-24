import unreal
from pathlib import Path

root = Path("/Users/shivanshgoel/Desktop/HOLOGRAMS/H1/3d-pro/Tools")
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

for name in ("MAN1", "MAN2"):
    glb = str(root / f"{name}.glb")
    dest = f"/Game/HarborGenerated/Humans/{name}"
    task = unreal.AssetImportTask()
    task.filename = glb
    task.destination_path = dest
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    asset_tools.import_asset_tasks([task])
    assets = unreal.EditorAssetLibrary.list_assets(dest, recursive=True, include_folder=False)
    print(f"Imported {name}: {len(assets)} assets")
    for a in assets:
        print("  ", a)
