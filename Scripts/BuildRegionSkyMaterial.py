"""Author the distant ridge silhouettes seen beyond the v7 regional terrain."""
import unreal

folder = "/Game/Roguelite/V7"
name = "M_RegionSky"
library = unreal.EditorAssetLibrary
graph = unreal.MaterialEditingLibrary
library.make_directory(folder)
material = library.load_asset(folder + "/" + name) if library.does_asset_exist(folder + "/" + name) else (
    unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew()))
graph.delete_all_material_expressions(material)
material.set_editor_property("two_sided",True)
material.set_editor_property("shading_model",unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("is_sky", True)
result = graph.create_material_expression(material, unreal.MaterialExpressionCustom, -200, 0)
parameters = {
    "Horizon":(.66,.72,.52), "Zenith":(.14,.38,.48),
    "DistantRidge":(.32,.44,.35), "NearRidge":(.15,.27,.21),
}
names = ["ViewToCamera", *parameters]
inputs = []
for n in names:
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", n)
    inputs.append(pin)
result.set_editor_property("inputs", inputs)
result.set_editor_property("output_type",unreal.CustomMaterialOutputType.CMOT_FLOAT3)
result.set_editor_property("description", "Two painted ridge lines and the sky beyond")
result.set_editor_property("code", """
float3 ray = normalize(-ViewToCamera);
float a = atan2(ray.y, ray.x);
float skyT = smoothstep(-0.03, 0.72, ray.z);
float3 sky = lerp(Horizon.xyz, Zenith.xyz, skyT);
float farH = 0.085 + 0.032*cos(5*a+0.3) + 0.023*sin(9*a-0.7) + 0.012*cos(21*a);
float nearH = 0.028 + 0.023*cos(4*a-0.9) + 0.015*sin(11*a+0.8) + 0.006*cos(26*a);
float3 back = lerp(DistantRidge.xyz, sky, smoothstep(farH-0.0015, farH+0.0015, ray.z));
return lerp(NearRidge.xyz, back, smoothstep(nearH-0.0015, nearH+0.0015, ray.z));
""")
camera = graph.create_material_expression(material,unreal.MaterialExpressionCameraVectorWS,-600,-110)
assert graph.connect_material_expressions(camera,"",result,"ViewToCamera")
for i,(n, rgb) in enumerate(parameters.items()):
    param = graph.create_material_expression(material, unreal.MaterialExpressionVectorParameter,-650, 50+i*100)
    param.set_editor_property("parameter_name", n)
    param.set_editor_property("default_value", unreal.LinearColor(*rgb,1))
    assert graph.connect_material_expressions(param,"",result,n)
assert graph.connect_material_property(result,"",unreal.MaterialProperty.MP_EMISSIVE_COLOR)
graph.recompile_material(material)
assert library.save_loaded_asset(material, only_if_is_dirty=False)
unreal.log("REGION_SKY_SAVED")

# Regional scenery uses instancing. Give it a dedicated shader permutation that is also
# available to a cooked client, without touching the common material used throughout v1–v6.
tint_name = "M_RegionInstanceTint"
path = folder + "/" + tint_name
tint = library.load_asset(path) if library.does_asset_exist(path) else (
    unreal.AssetToolsHelpers.get_asset_tools().create_asset(tint_name,folder,unreal.Material,unreal.MaterialFactoryNew()))
graph.delete_all_material_expressions(tint)
tint.set_editor_property("automatically_set_usage_in_editor",False)
tint.set_editor_property("used_with_instanced_static_meshes",True)
pigment = graph.create_material_expression(tint, unreal.MaterialExpressionVectorParameter,-320,-55)
pigment.set_editor_property("parameter_name","Tint")
pigment.set_editor_property("default_value",unreal.LinearColor(.32,.43,.27,1))
assert graph.connect_material_property(pigment,"",unreal.MaterialProperty.MP_BASE_COLOR)
rough = graph.create_material_expression(tint,unreal.MaterialExpressionConstant,-320,80)
rough.set_editor_property("r",.83)
assert graph.connect_material_property(rough,"",unreal.MaterialProperty.MP_ROUGHNESS)
graph.recompile_material(tint)
assert tint.get_editor_property("used_with_instanced_static_meshes")
assert library.save_loaded_asset(tint,only_if_is_dirty=False)
unreal.log("REGION_INSTANCE_TINT_SAVED")
