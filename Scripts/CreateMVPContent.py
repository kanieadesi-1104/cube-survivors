import os

import unreal


PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def import_static_mesh(source_file, destination_path, destination_name):
    object_path = "{}/{}".format(destination_path, destination_name)
    if unreal.EditorAssetLibrary.does_asset_exist(object_path):
        existing = unreal.EditorAssetLibrary.load_asset(object_path)
        if existing:
            return existing

    if not os.path.isfile(source_file):
        raise RuntimeError("Missing source mesh: {}".format(source_file))

    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_materials", True)
    options.set_editor_property("import_textures", True)
    options.static_mesh_import_data.set_editor_property("combine_meshes", True)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source_file)
    task.set_editor_property("destination_path", destination_path)
    task.set_editor_property("destination_name", destination_name)
    task.set_editor_property("options", options)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    asset = unreal.EditorAssetLibrary.load_asset(object_path)
    if not asset:
        raise RuntimeError("Unreal did not import {}".format(object_path))
    unreal.log("Imported {} from {}".format(object_path, source_file))
    return asset


def ensure_tint_material():
    asset_path = "/Game/Roguelite/Materials/M_RogueliteTint"
    if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
        material = unreal.EditorAssetLibrary.load_asset(asset_path)
        if material:
            return material

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    factory = unreal.MaterialFactoryNew()
    material = tools.create_asset("M_RogueliteTint", "/Game/Roguelite/Materials", unreal.Material, factory)
    if not material:
        raise RuntimeError("Could not create M_RogueliteTint")

    tint = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionVectorParameter, -420, 0
    )
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(0.3, 0.35, 0.42, 1.0))
    unreal.MaterialEditingLibrary.connect_material_property(
        tint, "RGB", unreal.MaterialProperty.MP_BASE_COLOR
    )
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(
        ["/Game/Roguelite/Materials"], True
    )
    return material


def create_arena():
    map_path = "/Game/Roguelite/Maps/RogueliteArena"
    if unreal.EditorAssetLibrary.does_asset_exist(map_path):
        unreal.EditorLevelLibrary.load_level(map_path)
    else:
        unreal.EditorLevelLibrary.new_level(map_path)

    world = unreal.EditorLevelLibrary.get_editor_world()
    if not world:
        raise RuntimeError("Editor did not create RogueliteArena")

    player_starts = unreal.EditorLevelLibrary.get_all_level_actors()
    if not any(actor.get_class() == unreal.PlayerStart.static_class() for actor in player_starts):
        start = unreal.EditorLevelLibrary.spawn_actor_from_class(
            unreal.PlayerStart, unreal.Vector(0.0, 0.0, 150.0), unreal.Rotator(0.0, 0.0, 0.0)
        )
        if not start:
            raise RuntimeError("Could not place the player start")
        start.set_actor_label("Start - Cube Survivors")

    world_settings = world.get_world_settings()
    game_mode = unreal.load_class(None, "/Script/TP_ThirdPerson.RogueliteGameMode")
    if game_mode:
        try:
            world_settings.set_editor_property("default_game_mode", game_mode)
        except Exception as error:
            unreal.log_warning("Map override not set; project default GameMode will be used: {}".format(error))

    unreal.EditorLevelLibrary.save_current_level()
    unreal.EditorAssetLibrary.save_directory("/Game/Roguelite", only_if_is_dirty=True, recursive=True)
    unreal.log("Created /Game/Roguelite/Maps/RogueliteArena and M_RogueliteTint")


import_static_mesh(
    os.path.join(PROJECT_ROOT, "SourceAssets", "ThirdParty", "Quaternius", "MedievalWeapons", "Sword_Big.fbx"),
    "/Game/ThirdParty/Quaternius/Sword",
    "Sword_Long",
)
import_static_mesh(
    os.path.join(PROJECT_ROOT, "SourceAssets", "ThirdParty", "Quaternius", "UltimateGun", "AssaultRifle_1.fbx"),
    "/Game/ThirdParty/Quaternius/Rifle",
    "Rifle_Automatic",
)
ensure_tint_material()
create_arena()
