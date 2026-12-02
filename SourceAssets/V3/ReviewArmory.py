"""Check authored pivots, animation clips, geometry and FBX round trips, then render proofs."""
from pathlib import Path
import json
import math
import sys
import bpy
from mathutils import Vector

OUT = Path(__file__).resolve().parent
PROJECT = OUT.parents[1]
QA = PROJECT/"Saved"/"V3AssetQA"
QA.mkdir(parents=True,exist_ok=True)
MEDIA = PROJECT/"Media"/"V3"
MEDIA.mkdir(parents=True,exist_ok=True)

def material_view(scene,position,target,scale,width,height):
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 12
    scene.cycles.use_denoising = True
    scene.render.resolution_x, scene.render.resolution_y = width,height
    scene.render.resolution_percentage = 100
    scene.world = scene.world or bpy.data.worlds.new("Studio")
    scene.world.use_nodes = True
    world = next(n for n in scene.world.node_tree.nodes if n.type=="BACKGROUND")
    world.inputs["Color"].default_value=(.18,.22,.28,1)
    world.inputs["Strength"].default_value=.65
    cam = bpy.data.cameras.new("Review Camera")
    camera = bpy.data.objects.new("Review Camera",cam)
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.location = position
    camera.rotation_euler = (Vector(target)-Vector(position)).to_track_quat("-Z","Y").to_euler()
    cam.type = "ORTHO"
    cam.ortho_scale = scale
    for name,location,power,size,color in [
        ("Key",(1.4,-1.5,2.8),125,1.7,(1,.87,.72)),
        ("Fill",(-1.3,1.3,1.7),95,1.8,(.61,.78,1)),
        ("Rim",(.1,1.8,2.6),143,1.2,(1,.77,.52))]:
        light = bpy.data.lights.new(name,"AREA")
        light.energy=power
        light.shape="DISK"
        light.size=size
        light.color=color
        obj=bpy.data.objects.new(name,light)
        scene.collection.objects.link(obj)
        obj.location=location
        obj.rotation_euler=(Vector(target)-Vector(location)).to_track_quat("-Z","Y").to_euler()
    return camera

def render(scene,path):
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)

def review_geometry():
    manifest = json.loads((OUT/"MeshManifest.json").read_text())
    path = Path.home()/".codex"/"skills"/"blender-asset-qa"/"scripts"
    sys.path.insert(0,str(path))
    import qa_check
    report = {}
    for name,expected in manifest["meshes"].items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(OUT/"Meshes"/(name+".fbx")))
        ob = next(o for o in bpy.context.scene.objects if o.type=="MESH")
        coords=[ob.matrix_world @ v.co for v in ob.data.vertices]
        pts=[(v.x*100,-v.y*100,v.z*100) for v in coords]
        for label,fn in [("min",min),("max",max)]:
            actual=list(map(fn,zip(*pts)))
            assert max(abs(a-b) for a,b in zip(actual,expected[label]))<.005, (name,label,actual,expected)
        assert ob.matrix_world.translation.length < 1e-6
        assert len(ob.data.polygons)==expected["tris"]
        # Check canonical model geometry in Blender coordinates, with object transforms applied.
        ob.data.transform(ob.matrix_world)
        from mathutils import Matrix
        ob.matrix_world=Matrix.Identity(4)
        result=qa_check.run(objects=[ob.name],eps=.00008,tol=.0025)
        report[name]={"pass":result["pass"],"errors":result["errors"],"warnings":result["warnings"],
                      "geometry":result["objects"],"fbx_roundtrip":True}
    (QA/"Geometry.json").write_text(json.dumps(report,indent=2))
    issues=[(n,v["errors"]) for n,v in report.items() if v["errors"]]
    if issues:
        raise RuntimeError("Asset check failed: "+str(issues))
    print("Verified FBX bounds, origin, topology and UVs for",len(report),"meshes")

def chests():
    for tier in ("Copper","Silver","Gold"):
        bpy.ops.wm.open_mainfile(filepath=str(OUT/("Chest"+tier+".blend")))
        scene=bpy.context.scene
        lid=bpy.data.objects["SM_Chest"+tier+"Lid"]
        assert len(lid.animation_data.nla_tracks)==2
        for frame,degrees in ((1,0),(18,105),(22,102),(30,102),(32,102),(53,0)):
            scene.frame_set(frame)
            assert abs(math.degrees(lid.rotation_euler.y)+degrees)<.1,(frame, list(lid.rotation_euler))
            assert (lid.matrix_world.translation-Vector((-.3,0,.45))).length<1e-6
        material_view(scene,(2.22,-1.18,1.26),(0,0,.54),1.66,480,416)
        for frame in ([1,9,18,32,45,53] if tier=="Copper" else [1]):
            scene.frame_set(frame)
            render(scene,QA/f"{tier}_{frame:02d}.png")

def weapons():
    bpy.ops.wm.open_mainfile(filepath=str(OUT/"Armory.blend"))
    scene=bpy.context.scene
    models=[o for o in scene.objects if o.type=="MESH"]
    cam=material_view(scene,(0,-2,0),(0,0,0),1.5,480,416)
    for ob in models:
        for other in models:
            other.hide_render=other!=ob
        ob.location=(0,0,0)
        verts=[v.co for v in ob.data.vertices]
        hi=Vector(list(map(max,zip(*verts))))
        lo=Vector(list(map(min,zip(*verts))))
        center=(hi+lo)*.5
        if ob.name in ("SM_Greatsword","SM_Knife","SM_Katana"):
            ob.rotation_euler.y=math.radians(56)
        bpy.context.view_layer.update()
        center=ob.matrix_world @ center
        cam.location = center+Vector((.32,-1.95,.45))
        cam.rotation_euler = (center-cam.location).to_track_quat("-Z","Y").to_euler()
        cam.data.ortho_scale=max(hi-lo)*1.21
        render(scene,QA/(ob.name+".png"))

if __name__=="__main__":
    if "--geometry" in sys.argv:
        review_geometry()
    else:
        chests()
        weapons()
