"""Import the original v7 flight meshes, their shared palette and simple hit shapes."""
import json
from pathlib import Path
import unreal

project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = project / "SourceAssets" / "V7"
dest = "/Game/Roguelite/V7"
library = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
manifest = json.loads((source / "FlightMeshes.json").read_text())
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
library.make_directory(dest + "/Materials")
parent = library.load_asset("/Game/Roguelite/Materials/M_RogueliteTint")
slots = {}
for color, rgb in manifest["palette"].items():
    name = "MI_Air_" + color
    path = dest + "/Materials/" + name
    instance = library.load_asset(path) if library.does_asset_exist(path) else asset_tools.create_asset(
        name, dest + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(instance, parent)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(*rgb, 1))
    unreal.MaterialEditingLibrary.update_material_instance(instance)
    library.save_loaded_asset(instance)
    slots["Air_" + color] = instance

report = {}
for name, design in manifest["meshes"].items():
    ui = unreal.FbxImportUI()
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.import_mesh = True
    options = ui.static_mesh_import_data
    options.combine_meshes = True
    options.auto_generate_collision = True
    options.generate_lightmap_u_vs = False
    options.convert_scene = True
    options.convert_scene_unit = True
    task = unreal.AssetImportTask()
    task.filename = str(source / "Meshes" / (name + ".fbx"))
    task.destination_path = dest
    task.destination_name = name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = True
    task.options = ui
    asset_tools.import_asset_tasks([task])
    mesh = library.load_asset(dest + "/" + name)
    for index, material in enumerate(mesh.static_materials):
        mesh.set_material(index, slots[str(material.get_editor_property("imported_material_slot_name"))])
    library.save_loaded_asset(mesh)
    box = mesh.get_bounding_box()
    bounds = [list(box.min.to_tuple()), list(box.max.to_tuple())]
    for values, expected in zip(bounds,(design["min"],design["max"])):
        if max(abs(a-b) for a,b in zip(values,expected)) > .15:
            raise RuntimeError(f"{name}: wrong bounds, measured {bounds}, expected {design}")
    aggregate = mesh.get_editor_property("body_setup").get_editor_property("agg_geom")
    collision_count = sum(len(aggregate.get_editor_property(shape)) for shape in ("convex_elems","box_elems","sphere_elems","sphyl_elems"))
    tri_count = mesh.get_num_triangles(0)
    if collision_count <= 0 or tri_count != design["triangles"]:
        raise RuntimeError(f"{name}: triangles={tri_count} collision={collision_count}")
    report[name] = {"bounds_cm":bounds,"triangles":tri_count,"material_slots":len(mesh.static_materials),"simple_shapes":collision_count}
path = project / "Saved" / "MapV7" / "FlightMeshImport.json"
path.parent.mkdir(exist_ok=True,parents=True)
path.write_text(json.dumps(report,indent=2))
unreal.log("FLIGHT_MESHES_OK count=" + str(len(report)))
