import unreal
from pathlib import Path

out_dir = Path("/Users/shivanshgoel/Downloads")
assets = [
    ("IRON", "/Game/HarborGenerated/IronMan/IRON/StaticMeshes/IRON.IRON"),
    ("MAN1", "/Game/HarborGenerated/Humans/MAN1/MAN1/StaticMeshes/MAN1.MAN1"),
    ("MAN2", "/Game/HarborGenerated/Humans/MAN2/MAN2/StaticMeshes/MAN2.MAN2"),
    ("MAN3", "/Game/HarborGenerated/Humans/MAN3/MAN3/StaticMeshes/MAN3.MAN3"),
]

for name, path in assets:
    obj = unreal.EditorAssetLibrary.load_asset(path)
    if not obj:
        print(f"MISSING: {path}")
        continue
    out_path = str(out_dir / f"{name}.fbx")
    task = unreal.AssetExportTask()
    task.object = obj
    task.filename = out_path
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    task.exporter = unreal.StaticMeshExporterFBX()
    opts = unreal.FbxExportOption()
    opts.ascii = False
    opts.collision = False
    opts.level_of_detail = False
    opts.export_preview_mesh = False
    task.options = opts
    ok = unreal.Exporter.run_asset_export_task(task)
    print(f"EXPORT {name} -> {out_path}: ok={ok}, errors={list(task.errors)}")
