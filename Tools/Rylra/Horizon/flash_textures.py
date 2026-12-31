"""Keep only the short-lived blast flipbooks fully resident from the first frame.

The camera can cross a mill yard faster than Unreal can stream all the mips of
newly visible effect sheets. Resolve the exact hard dependencies of the two
systems used by ARylraBlast. Edit only project-local M5 effect textures.
"""
from pathlib import Path
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
assert (root/'Rylra.uproject').is_file()
lib=u.EditorAssetLibrary
registry=u.AssetRegistryHelpers.get_asset_registry()
registry.wait_for_completion()
pending=['/Game/M5VFXVOL2/Niagara/Explosion/NFire_Exp_01','/Game/M5VFXVOL2/Niagara/Fire/NFire_04']
opts=u.AssetRegistryDependencyOptions(include_hard_package_references=True,include_soft_package_references=False)
seen=set()
textures=[]
while pending:
    path=pending.pop()
    if path in seen:continue
    seen.add(path)
    if path.startswith('/Game/M5VFXVOL2/Textures/'):
        texture=lib.load_asset(path)
        if isinstance(texture,u.Texture2D) and texture.blueprint_get_size_x()>=256:
            textures.append(texture)
        continue
    pending.extend(str(p) for p in (registry.get_dependencies(path,opts) or []) if str(p).startswith('/Game/M5VFXVOL2/'))
assert 2<=len(textures)<=22,(len(textures),len(seen))
for tex in textures:
    if not tex.get_editor_property('never_stream'):
        tex.set_editor_property('never_stream',True)
        assert lib.save_loaded_asset(tex,False)
    u.log('Arc blast mip '+tex.get_name())
u.log('Arc resident flipbooks '+str(len(textures)))
