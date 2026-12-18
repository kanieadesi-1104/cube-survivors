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
    "SunDirection":(-.62,.47,.63), "Sunlight":(1.,.7,.31), "CloudLight":(.68,.75,.78),
}
names = ["ViewToCamera", *parameters]
inputs = []
for n in names:
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", n)
    inputs.append(pin)
result.set_editor_property("inputs", inputs)
result.set_editor_property("output_type",unreal.CustomMaterialOutputType.CMOT_FLOAT3)
result.set_editor_property("description", "Stepped foothills, mountain haze and ribbons of cloud")
result.set_editor_property("code", """
float3 ray = normalize(-ViewToCamera);
float a = atan2(ray.y, ray.x);
// A continuous sky, evaluated on the view ray so wide screens have no seam.
// Quantise the silhouettes rather than the whole sky. Do not posterise the
// gradient: the long pan over the camp makes banding particularly obvious.
float skyT = smoothstep(-0.07, 0.48, ray.z);
float3 sky = lerp(Horizon.xyz, Zenith.xyz, skyT);
float towards = saturate(dot(ray, normalize(SunDirection.xyz)));
float march = towards*towards;
float soft = pow(march, 9.0);
sky += Sunlight.xyz * (0.23*soft + 0.48*pow(march, 78.0) + 2.2*smoothstep(0.9992,0.99936,towards));
float cloudZ = floor(ray.z*98.0)/98.0;
float bands = cloudZ + 0.026*sin(a*3.0) + 0.011*sin(a*7.0+0.2) + 0.004*cos(21.0*a);
float sheets = 0.0;
[unroll] for (int i=0;i<3;i++)
{
    float h = 0.16 + 0.09*i + 0.026*cos(a*4.0+2.0*i);
    float span = 0.013 + 0.014*sin(7.0*a+1.8*i) + 0.008*cos(19.0*a-i);
    float d = abs(bands-h) - floor(span*132.0)/132.0;
    sheets = max(sheets, (1.0-smoothstep(0.0,0.003,d)) * (0.32+0.28*step(h,bands)));
}
sky = lerp(sky,CloudLight.xyz+0.16*soft*Sunlight.xyz,sheets);
float farH = 0.102 + 0.045*cos(5*a+0.3) + 0.03*sin(9*a-0.7) + 0.017*cos(21*a) + 0.008*sin(61*a);
float nearH = 0.05 + 0.023*cos(4*a-0.9) + 0.022*sin(11*a+0.8) + 0.009*cos(26*a);
farH = floor(98.0*farH)/98.0;
nearH = floor(84.0*nearH)/84.0;
float3 farColor = lerp(DistantRidge.xyz,Horizon.xyz, 0.26*saturate((farH-ray.z)*8.0));
float3 nearColor = lerp(NearRidge.xyz, DistantRidge.xyz, 0.37*saturate((nearH-ray.z)*8.0));
float3 back = lerp(farColor, sky, smoothstep(farH-0.001, farH+0.001, ray.z));
return lerp(nearColor, back, smoothstep(nearH-0.001, nearH+0.001, ray.z));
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

if "-skyonly" not in unreal.SystemLibrary.get_command_line().lower():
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
