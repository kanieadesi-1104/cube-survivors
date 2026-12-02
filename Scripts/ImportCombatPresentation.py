"""Run with UE Python; imports project-owned WAVs and creates the combat effect material."""
import os
import unreal

PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(PROJECT_ROOT, "SourceAssets", "CombatAudio")
CUES = ("Swing", "Hit", "Kill", "Hurt", "Dash", "Telegraph", "Upgrade")


def effect_material():
    directory = "/Game/Roguelite/Materials"
    path = directory + "/M_CombatEffect"
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if material is None:
        material = tools.create_asset("M_CombatEffect", directory, unreal.Material, unreal.MaterialFactoryNew())
    if material is None:
        raise RuntimeError("Could not create " + path)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("disable_depth_test", False)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    unreal.MaterialEditingLibrary.delete_all_material_expressions(material)
    tint = unreal.MaterialEditingLibrary.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -320, -100)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(0.3, 0.85, 1.0, 1.0))
    opacity = unreal.MaterialEditingLibrary.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -320, 100)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 0.65)
    unreal.MaterialEditingLibrary.connect_material_property(tint, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    unreal.log("MVP_PRESENTATION material ready: " + path)


def import_audio():
    tasks = []
    for cue in CUES:
        source = os.path.join(SOURCE, "SFX_" + cue + ".wav")
        if not os.path.isfile(source):
            raise RuntimeError("Missing " + source + "; run GenerateCombatAudio.py first")
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", source)
        task.set_editor_property("destination_path", "/Game/Roguelite/Audio")
        task.set_editor_property("destination_name", "SFX_" + cue)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for cue in CUES:
        path = "/Game/Roguelite/Audio/SFX_" + cue
        asset = unreal.EditorAssetLibrary.load_asset(path)
        if asset is None or not isinstance(asset, unreal.SoundWave):
            raise RuntimeError("Missing imported SoundWave " + path)
        unreal.EditorAssetLibrary.save_loaded_asset(asset)
        unreal.log("MVP_PRESENTATION audio ready: " + path)


effect_material()
import_audio()
unreal.EditorAssetLibrary.save_directory("/Game/Roguelite", only_if_is_dirty=True, recursive=True)
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game/Roguelite/Audio", "/Game/Roguelite/Materials"], True)
unreal.log("MVP_PRESENTATION IMPORT COMPLETE")
