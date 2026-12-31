"""Reconstruct two-sided surfaces using Poly Haven's separate source masks."""
from pathlib import Path
import json
import unreal as u

root = Path(u.Paths.project_dir()).resolve()
catalog = json.loads((root / "Saved/Scans.json").read_text())
lib, mat = u.EditorAssetLibrary, u.MaterialEditingLibrary
art = '/Game/Rylra/Materials'
tools = u.AssetToolsHelpers.get_asset_tools()

def material(asset, prefix, plant):
    name = 'M_' + prefix
    path = art + '/' + name
    if lib.does_asset_exist(path):
        return lib.load_asset(path)
    files = list(lib.list_assets('/Game/Rylra/Scans/' + asset, True, False))
    m = tools.create_asset(name, art, u.Material, u.MaterialFactoryNew())
    m.set_editor_property('two_sided', True)
    m.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
    m.set_editor_property('opacity_mask_clip_value', .36 if plant else .5)
    if plant:
        m.set_editor_property('shading_model', u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    def sample(needle, y, kind):
        path = next(p for p in files if needle in p and ('/Textures/' in p or '/Mask/' in p))
        tex = u.load_asset(path)
        if kind == "mask":
            tex.set_editor_property('srgb', False)
            tex.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_MASKS)
            lib.save_loaded_asset(tex)
        node = mat.create_material_expression(m,u.MaterialExpressionTextureSample,-640,y)
        node.set_editor_property("texture", tex)
        node.set_editor_property("sampler_type", {"color": u.MaterialSamplerType.SAMPLERTYPE_COLOR,
            "mask": u.MaterialSamplerType.SAMPLERTYPE_MASKS, "normal":u.MaterialSamplerType.SAMPLERTYPE_NORMAL}[kind])
        return node
    color = sample(prefix + "_diff", -450, "color")
    normal = sample(prefix + "_nor_gl", -90, "normal")
    mask = sample("/Mask/", 300, "mask")
    for node,pin,prop in [(color,"RGB",u.MaterialProperty.MP_BASE_COLOR),(normal,"RGB",u.MaterialProperty.MP_NORMAL),(mask,"R",u.MaterialProperty.MP_OPACITY_MASK)]:
        assert mat.connect_material_property(node,pin,prop)
    if plant:
        assert mat.connect_material_property(color,"RGB",u.MaterialProperty.MP_SUBSURFACE_COLOR)
    rough = mat.create_material_expression(m,u.MaterialExpressionConstant,-320,50)
    rough.set_editor_property("r",.76 if plant else .52)
    mat.connect_material_property(rough,"",u.MaterialProperty.MP_ROUGHNESS)
    mat.set_base_material_usage(m,u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    mat.set_base_material_usage(m,u.MaterialUsage.MATUSAGE_NANITE)
    mat.recompile_material(m)
    assert lib.save_loaded_asset(m)
    return m

for asset, suffix in [('pine_tree_01','_twig'), ('pine_sapling_medium','_twig'), ('nettle_plant',''),
                      ('grass_medium_01',''), ('shrub_02',''), ('modular_chainlink_fence','_wire')]:
    slot = asset + suffix
    m = material(asset, slot, suffix!='_wire')
    total = 0
    for desc in catalog[asset]:
        obj = lib.load_asset(desc['path'])
        for i, name in enumerate(desc['slots']):
            if name == slot:
                obj.set_material(i,m)
                total += 1
                lib.save_loaded_asset(obj)
    assert total
    u.log("Rylra masked %s on %d meshes" % (slot, total))

ore='/Game/Outlands/Presentation/Harvest/M_CoastalIronOre'
for p in lib.list_assets(art,True,False)+[ore]:
    obj=lib.load_asset(p)
    if isinstance(obj,u.Material):
        mat.set_base_material_usage(obj,u.MaterialUsage.MATUSAGE_NANITE)
        mat.set_base_material_usage(obj,u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
        lib.save_loaded_asset(obj,False)
