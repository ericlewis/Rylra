"""Persist shader usage needed by the native game. Editor on-demand compilation masks omissions."""
import unreal as u
assets=u.EditorAssetLibrary
usage=u.MaterialUsage
editing=u.MaterialEditingLibrary
changed=set()
def persist(asset, kinds):
    if not asset or asset.get_path_name() in changed: return
    for kind in kinds:
        if isinstance(asset,u.MaterialInstanceConstant):
            editing.set_material_usage_override(asset,kind,True,True)
        elif isinstance(asset,u.Material):
            editing.set_base_material_usage(asset,kind,True)
        else:
            raise TypeError(asset)
    assert assets.save_loaded_asset(asset,False), asset
    changed.add(asset.get_path_name())

for name in ('coast_land_rocks_03','coast_rocks_05','sand_rocks_small_01','dry_branches_medium_01',
             'tree_stump_01','dead_tree_trunk_02','pine_tree_01','pine_sapling_medium'):
    for path in assets.list_assets('/Game/Rylra/Scans/'+name,True,False):
        if '/Materials/' in path:
            persist(assets.load_asset(path),[usage.MATUSAGE_INSTANCED_STATIC_MESHES])
persist(assets.load_asset('/Game/Characters/Heroes/Mannequin/Materials/M_Mannequin'),[usage.MATUSAGE_SKELETAL_MESH,usage.MATUSAGE_NANITE])
for path in assets.list_assets('/Game/Characters/Heroes/Mannequin/Materials/Instances',True,False):
    if not path.endswith('_SMEAR'):
        persist(assets.load_asset(path),[usage.MATUSAGE_SKELETAL_MESH,usage.MATUSAGE_NANITE])
u.log('Rylra material usages saved: '+str(len(changed)))
