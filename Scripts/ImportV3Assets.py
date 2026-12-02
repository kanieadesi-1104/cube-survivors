"""Import original FBX props into UE and verify bounds, pivot convention and material slots."""
from pathlib import Path
import json
import unreal

PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SOURCE = PROJECT / "SourceAssets" / "V3"
DEST = "/Game/Roguelite/V3"
MAT = DEST + "/Materials"
MANIFEST = json.loads((SOURCE / "MeshManifest.json").read_text())
editor = unreal.EditorAssetLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

def import_grain():
    task=unreal.AssetImportTask()
    for key,val in {"filename":str(SOURCE/"T_V3_Grain.png"),"destination_path":MAT,
                    "automated":True,"replace_existing":True,"save":True}.items():
        task.set_editor_property(key,val)
    assets.import_asset_tasks([task])
    tex=editor.load_asset(MAT+"/T_V3_Grain")
    tex.set_editor_property("srgb",False)
    tex.set_editor_property("compression_settings",unreal.TextureCompressionSettings.TC_DEFAULT)
    editor.save_loaded_asset(tex)
    return tex

def material_library():
    name = "M_V3_Prop"
    parent = editor.load_asset(MAT+"/"+name) if editor.does_asset_exist(MAT+"/"+name) else assets.create_asset(name,MAT,unreal.Material,unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(parent)
    for key,kind,target in [
        ("Roughness",unreal.MaterialExpressionScalarParameter,unreal.MaterialProperty.MP_ROUGHNESS),
        ("Metallic",unreal.MaterialExpressionScalarParameter,unreal.MaterialProperty.MP_METALLIC)]:
        param = mel.create_material_expression(parent,kind,-330,{"Roughness":25,"Metallic":150}[key])
        param.set_editor_property("parameter_name",key)
        mel.connect_material_property(param,"",target)
    # The first UV set packs the faces, the second follows the grain across plank seams.
    uv=mel.create_material_expression(parent,unreal.MaterialExpressionTextureCoordinate,-970,-280)
    uv.set_editor_property("coordinate_index",1)
    tex=mel.create_material_expression(parent,unreal.MaterialExpressionTextureSample,-750,-320)
    tex.set_editor_property("texture",import_grain())
    tex.set_editor_property("sampler_type",unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    mel.connect_material_expressions(uv,"",tex,"UVs")
    grain=mel.create_material_expression(parent,unreal.MaterialExpressionScalarParameter,-740,-75)
    grain.set_editor_property("parameter_name","Grain")
    mix=mel.create_material_expression(parent,unreal.MaterialExpressionLinearInterpolate,-510,-250)
    mix.set_editor_property("const_a",1)
    mel.connect_material_expressions(tex,"R",mix,"B")
    mel.connect_material_expressions(grain,"",mix,"Alpha")
    tint=mel.create_material_expression(parent,unreal.MaterialExpressionVectorParameter,-510,-440)
    tint.set_editor_property("parameter_name","Tint")
    mul=mel.create_material_expression(parent,unreal.MaterialExpressionMultiply,-250,-350)
    mel.connect_material_expressions(mix,"",mul,"A")
    mel.connect_material_expressions(tint,"RGB",mul,"B")
    mel.connect_material_property(mul,"",unreal.MaterialProperty.MP_BASE_COLOR)
    mel.recompile_material(parent)
    editor.save_loaded_asset(parent)
    result={}
    for key,(color,rough,metal) in MANIFEST["palette"].items():
        name="MI_V3_"+key
        mi=editor.load_asset(MAT+"/"+name) if editor.does_asset_exist(MAT+"/"+name) else assets.create_asset(name,MAT,unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi,parent)
        mel.set_material_instance_vector_parameter_value(mi,"Tint",unreal.LinearColor(*color,1.0))
        for p,v in (("Roughness",rough),("Metallic",metal),("Grain",float(key in ("Wood","Plank")))):
            mel.set_material_instance_scalar_parameter_value(mi,p,v)
        mel.update_material_instance(mi)
        editor.save_loaded_asset(mi)
        result["M_V3_"+key] = mi
    return result

def load_geometry(name):
    ui=unreal.FbxImportUI()
    ui.set_editor_property("automated_import_should_detect_type",False)
    ui.set_editor_property("mesh_type_to_import",unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property("import_as_skeletal",False)
    ui.set_editor_property("import_materials",False)
    ui.set_editor_property("import_textures",False)
    ui.set_editor_property("import_mesh",True)
    opts=ui.static_mesh_import_data
    opts.set_editor_property("combine_meshes",True)
    opts.set_editor_property("auto_generate_collision",False)
    opts.set_editor_property("generate_lightmap_u_vs",False)
    opts.set_editor_property("convert_scene",True)
    opts.set_editor_property("convert_scene_unit",True)
    task=unreal.AssetImportTask()
    task.set_editor_property("filename",str(SOURCE/"Meshes"/(name+".fbx")))
    task.set_editor_property("destination_path",DEST)
    task.set_editor_property("destination_name",name)
    task.set_editor_property("replace_existing",True)
    task.set_editor_property("replace_existing_settings",True)
    task.set_editor_property("automated",True)
    task.set_editor_property("save",True)
    task.set_editor_property("options",ui)
    assets.import_asset_tasks([task])
    path=DEST+"/"+name
    asset=editor.load_asset(path)
    if not isinstance(asset,unreal.StaticMesh):
        raise RuntimeError("Mesh import failed: "+path)
    return asset

def run():
    unreal.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
    editor.make_directory(MAT)
    materials=material_library()
    report={}
    issues=[]
    for name,expected in MANIFEST["meshes"].items():
        mesh=load_geometry(name)
        matnames=[]
        for i,slot in enumerate(mesh.get_editor_property("static_materials")):
            slotname=str(slot.get_editor_property("imported_material_slot_name"))
            if slotname not in materials:
                raise RuntimeError(f"{name} unknown FBX slot {slotname}")
            mesh.set_material(i,materials[slotname])
            matnames.append(slotname)
        if not matnames:
            raise RuntimeError(f"{name} has no material slots")
        editor.save_loaded_asset(mesh)
        box=mesh.get_bounding_box()
        low,high=list(box.min.to_tuple()),list(box.max.to_tuple())
        report[name]={"min":low,"max":high,"slots":matnames}
        for label,actual in [("min",low),("max",high)]:
            if any(abs(a-b)>.15 for a,b in zip(actual,expected[label])):
                issues.append(f"{name} {label} = {actual}; expected {expected[label]}")
    report_dir=PROJECT/"Saved"/"V3AssetQA"
    report_dir.mkdir(exist_ok=True,parents=True)
    (report_dir/"UnrealImport.json").write_text(json.dumps({"meshes":report,"issues":issues},indent=2))
    editor.save_directory(DEST,only_if_is_dirty=True,recursive=True)
    if issues:
        raise RuntimeError("V3 axis/pivot checks: "+" | ".join(issues[:5]))
    unreal.log("V3_ASSET_IMPORT_VERIFIED meshes="+str(len(report)))

run()
