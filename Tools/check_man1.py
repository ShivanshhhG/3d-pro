import unreal

out = []
dest = "/Game/HarborGenerated/Humans/MAN1_Rigged"
sk = unreal.EditorAssetLibrary.load_asset(f"{dest}/MAN1_Rigged.MAN1_Rigged")
skel = unreal.EditorAssetLibrary.load_asset(f"{dest}/MAN1_Rigged_Skeleton.MAN1_Rigged_Skeleton")
out.append(f"SK: {sk.get_path_name() if sk else None} | SKEL: {skel.get_path_name() if skel else None}")
if sk:
    b = sk.get_bounds()
    out.append(f"BOUNDS: origin={b.origin} extent={b.box_extent}")
    mats = list(sk.get_editor_property("materials"))
    for i, m in enumerate(mats):
        mi = m.get_editor_property("material_interface")
        out.append(f"MAT[{i}]: {mi.get_path_name() if mi else None}")
for p in unreal.EditorAssetLibrary.list_assets(f"{dest}/Anims", recursive=True, include_folder=False):
    obj = unreal.EditorAssetLibrary.load_asset(p)
    cls = type(obj).__name__ if obj else "None"
    extra = f" len={obj.get_play_length():.2f}s" if isinstance(obj, unreal.AnimSequence) else ""
    out.append(f"ASSET: {cls} {p}{extra}")
with open("/tmp/man1_info.txt", "w") as f:
    f.write("\n".join(out) + "\n")
