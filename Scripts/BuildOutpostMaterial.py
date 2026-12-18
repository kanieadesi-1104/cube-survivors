"""Run with UE Python. Opaque voxel pigment and emission share two ISM RGB channels."""
import unreal

folder = "/Game/Roguelite/Materials"
name = "M_OutpostVoxel"
path = folder + "/" + name
library = unreal.EditorAssetLibrary
graph = unreal.MaterialEditingLibrary
library.make_directory(folder)
material = library.load_asset(path) if library.does_asset_exist(path) else (
    unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew()))
if not material:
    raise RuntimeError("Cannot prepare " + path)
material.set_editor_property("automatically_set_usage_in_editor", False)
material.set_editor_property("used_with_instanced_static_meshes", True)
graph.delete_all_material_expressions(material)


def channel(index, y, dest):
    node = graph.create_material_expression(material, unreal.MaterialExpressionPerInstanceCustomData3Vector, -740, y)
    node.set_editor_property("data_index", index)
    vary = graph.create_material_expression(material, unreal.MaterialExpressionVertexInterpolator, -400, y)
    if not graph.connect_material_expressions(node, "", vary, "") or not graph.connect_material_property(vary, "", dest):
        raise RuntimeError("Missing ISM pigment channel " + str(index))


channel(0, -210, unreal.MaterialProperty.MP_BASE_COLOR)
channel(3, 210, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
finish = graph.create_material_expression(material, unreal.MaterialExpressionConstant, -400, 0)
finish.set_editor_property("r", 0.83)
assert graph.connect_material_property(finish, "", unreal.MaterialProperty.MP_ROUGHNESS)
graph.recompile_material(material)
assert material.get_editor_property("used_with_instanced_static_meshes")
assert library.save_loaded_asset(material, only_if_is_dirty=False)
unreal.log("OUTPOST_MATERIAL COMPLETE " + path)
