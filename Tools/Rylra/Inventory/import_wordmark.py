"""Import the packed wordmark masks and refresh the front end in a rendering Unreal editor."""

from pathlib import Path
import unreal as u


root = Path(u.Paths.project_dir()).resolve()
source = root / "Tools/Rylra/Inventory"
destination = "/Game/UI/Menu/Art"
library = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
assert (root / "Rylra.uproject").is_file()

for name, width in (("T_UI_SaltLogo", 1024), ("T_UI_SaltLogo_2K", 2048)):
    path = destination + "/" + name
    task = u.AssetImportTask()
    task.filename = str(source / (name + ".png"))
    task.destination_name = name
    task.destination_path = destination
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    tools.import_asset_tasks([task])
    assert list(task.imported_object_paths) == [path + "." + name], task.imported_object_paths
    texture = library.load_asset(path)
    assert texture.blueprint_get_size_x() == width and texture.blueprint_get_size_y() == width // 2
    texture.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property("lod_group", u.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("address_x", u.TextureAddress.TA_CLAMP)
    texture.set_editor_property("address_y", u.TextureAddress.TA_CLAMP)
    assert library.save_loaded_asset(texture, False), name
    u.log("Rylra wordmark imported " + name)

previews = {}
for relative in (
    "Menu/Art/M_UI_Base_Logo",
    "Menu/Art/MI_UI_Logo",
    "Menu/Art/MI_UI_Logo_Glow",
    "Menu/Art/MI_UI_Logo_DefaultLoadingScreen",
    "Menu/Art/MI_UI_Logo_Glow_DefaultLoadingScreen",
    "Foundation/LoadingScreen/W_SaltLogo_Small",
    "Foundation/LoadingScreen/W_SaltLogo_LoadingScreen",
    "Foundation/LoadingScreen/W_LoadingScreen_DefaultContent",
    "Foundation/LoadingScreen/W_LoadingScreen_Host",
    "Menu/W_SaltStartup",
    "Menu/W_SaltFrontEnd",
    "Credits/W_Credits",
):
    asset = library.load_asset("/Game/UI/" + relative)
    assert asset, relative
    asset.modify()
    if isinstance(asset, u.MaterialInstanceConstant):
        u.MaterialEditingLibrary.update_material_instance(asset)
    if isinstance(asset, u.Blueprint):
        u.BlueprintEditorLibrary.compile_blueprint(asset)
    # The first draw queues shaders for all material instances in the widget.
    assert u.OutlandsWorldBuilder.refresh_menu_thumbnail(asset), relative
    previews[relative] = asset

for relative, asset in previews.items():
    assert u.OutlandsWorldBuilder.refresh_menu_thumbnail(asset), relative
    assert library.save_loaded_asset(asset, False), relative
    u.log("Rylra wordmark refreshed " + relative)
