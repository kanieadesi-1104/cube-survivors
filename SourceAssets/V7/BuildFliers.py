"""Build articulated flight creatures. Design coordinates are Unreal centimeters (+X faces forward)."""
import json
import math
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "Meshes"
OUT.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.render.film_transparent = False
palette = {
    "Petrol": (0.028, .17, .17), "Jade": (.065, .47, .34), "Cream": (.96, .71, .34),
    "Cinnabar": (.87, .18, .055), "Night": (.030, .037, .085), "Indigo": (.15, .075, .35),
    "Iris": (.43, .24, .65), "Ice": (.27, .86, .90), "Gold": (1., .49, .065),
}
materials = {}
for name, rgb in palette.items():
    mat = bpy.data.materials.new("Air_" + name)
    mat.diffuse_color = (*rgb, 1)
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Roughness"].default_value = .56
    materials[name] = mat

def native(p):
    return (p[0] * .01, -p[1] * .01, p[2] * .01)

def make_part(name, sections, face_color):
    """Stitch equal-size closed sections. Each local origin is a gameplay attachment pivot."""
    n = len(sections[0])
    count = len(sections)
    vertices = [native(v) for row in sections for v in row]
    faces = [tuple(reversed(range(n)))]
    colors = [face_color(0, 0)]
    for i in range(count - 1):
        for j in range(n):
            k = (j + 1) % n
            faces.append((i*n+j, i*n+k, (i+1)*n+k, (i+1)*n+j))
            colors.append(face_color(i,j))
    faces.append(tuple(range((count-1)*n,count*n)))
    colors.append(face_color(count-2,0))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    used = list(dict.fromkeys(colors))
    for col in used:
        mesh.materials.append(materials[col])
    for poly, col in zip(mesh.polygons, colors):
        poly.material_index = used.index(col)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    uv = mesh.uv_layers.new(name="UVMap")
    dim = math.ceil(math.sqrt(len(mesh.polygons)))
    for poly in mesh.polygons:
        ox, oy = poly.index % dim, poly.index // dim
        for loop, (u,v) in zip(poly.loop_indices, ((.06,.06),(.93,.06),(.06,.93))):
            uv.data[loop].uv = ((ox+u)/dim,(oy+v)/dim)
    ob = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(ob)
    return ob

def hull(stations):
    # Eight facets across each shoulder; additional longitudinal rings shape the eyes, chest and beak.
    return [[(x, ry*math.cos(j*math.tau/12), z+rz*math.sin(j*math.tau/12))
             for j in range(12)] for x,ry,rz,z in stations]

def wing(stations, archer):
    # Airfoil sections with a cambered leading edge and a thin scalloped trailing edge.
    # The buried root keeps the wing attached throughout folded and raised poses.
    stations = [(-12,7,-9,-1,5)] + stations
    sections = []
    for y, fore, aft, elevation, thick in stations:
        fractions = (0,.14,.44,.70,1,.70,.44,.14)
        heights = (0,.68,1,.66,0,-.37,-.55,-.54)
        sections.append([(fore + (aft-fore)*u, y, elevation + thick*h)
                         for u,h in zip(fractions, heights)])
    def color(i,j):
        i = max(0, i-1)
        if archer:
            if i in (3,4,5) and j in (1,2,5,6):
                return "Ice" if i == 4 and j in (2,5) else "Night"
            if i in (0,8) or j in (0,7):
                return "Ice"
            return "Indigo" if j in (3,4) else "Iris"
        if j in (0,7):
            return "Cream" if i in (1,2,3) else "Cinnabar"
        if i in (4,6,8) and j in (2,3,4,5):
            return "Cream" if i != 8 else "Cinnabar"
        return "Petrol" if j in (3,4) else "Jade"
    return sections,color

def falcon_body(i,j):
    if i <= 1: return "Cinnabar" if j in (0,5,6,11) else "Petrol"
    if j in (7,8,9,10): return "Cream"
    if j in (1,2,3,4): return "Petrol"
    return "Jade"

def falcon_head(i,j):
    if i >= 4: return "Night" if i == 5 else "Cream"
    if i == 3 and j in (0,5): return "Gold"
    if i in (2,3) and j in (0,1,4,5,6,11): return "Night"
    return "Cinnabar" if j in (1,2,3,4) else "Cream"

def archer_body(i,j):
    if i in (1,3) and j not in (2,3): return "Ice"
    if j in (7,8,9,10): return "Night"
    return "Iris" if i <= 4 else "Indigo"

def archer_head(i,j):
    if i in (2,3,4) and j in (0,1,4,5,6,11):
        return "Ice" if j in (0,5) else "Night"
    return "Indigo" if j in (2,3,8,9) else "Iris"

assemblies = {}
for species in ("Diver","Archer"):
    if species == "Diver":
        body = [(-48,3,2,3),(-34,12,4,5),(-22,10,9,3),(-8,17,16,1),(6,22,20,1),(19,20,17,2),(30,11,12,4)]
        head = [(-16,9,9,0),(-10,15,15,2),(-3,18,16,2),(4,17,14,1),(11,12,10,-1),(17,8,6,-3),(25,2,2,-8)]
        spans = [(0,9,-10,0,6),(10,19,-17,4,9),(26,24,-23,9,10),(43,19,-29,13,9),(53,11,-42,14,7),(60,6,-23,13,7),(68,2,-44,11,5),(74,-1,-23,8,4),(82,-5,-40,5,3),(96,-19,-21,0,1)]
        color_body, color_head = falcon_body, falcon_head
    else:
        body = [(-39,4,4,-3),(-33,10,9,-5),(-26,15,15,-3),(-18,17,17,-1),(-10,14,14,0),(0,18,18,2),(12,22,19,3),(24,15,14,5),(32,8,8,6)]
        head = [(-17,7,8,0),(-11,14,14,1),(-5,18,17,1),(2,20,16,0),(9,18,12,0),(15,9,8,-2),(19,4,3,-6)]
        spans = [(0,8,-8,0,5),(10,21,-22,2,7),(22,30,-42,3,7),(36,34,-51,4,7),(51,34,-48,6,6),(62,30,-36,8,5),(69,23,-14,9,4),(77,21,-13,12,4),(85,16,-5,15,3),(93,7,3,20,1)]
        color_body, color_head = archer_body, archer_head
    prefix = "SM_" + species
    sections, mark_wing = wing(spans, species=="Archer")
    assemblies[species] = [
        make_part(prefix+"Body",hull(body),color_body),
        make_part(prefix+"Head",hull(head),color_head),
        make_part(prefix+"Wing",sections,mark_wing)
    ]

manifest = {"palette":palette, "meshes":{}}
for species, pieces in assemblies.items():
    for ob in pieces:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=str(OUT/(ob.name+".fbx")),use_selection=True,
            object_types={"MESH"},axis_forward="-Z",axis_up="Y",mesh_smooth_type="FACE",
            apply_scale_options="FBX_SCALE_UNITS",bake_anim=False,add_leaf_bones=False,use_triangles=True)
        cm = [(p.co.x*100,-p.co.y*100,p.co.z*100) for p in ob.data.vertices]
        manifest["meshes"][ob.name] = {"min":list(map(min,zip(*cm))),"max":list(map(max,zip(*cm))),"triangles":len(ob.data.polygons)}
(ROOT/"FlightMeshes.json").write_text(json.dumps(manifest,indent=2))
# Open the blend to find both models assembled in their neutral pose.
for species, (body, face, right) in assemblies.items():
    yoff = -1.28 if species=="Diver" else 1.28
    body.location.y = yoff
    face.location = Vector(native((28,0,15))) + Vector((0,yoff,0))
    right.location = Vector(native((-6,20,5))) + Vector((0,yoff,0))
    left = right.copy()
    left.name = right.name + "_Mirrored"
    scene.collection.objects.link(left)
    left.location = Vector(native((-6,-20,5))) + Vector((0,yoff,0))
    left.scale.y = -1
scene.render.engine = "BLENDER_WORKBENCH"
scene.display.shading.color_type = "MATERIAL"
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/"FlightCreatures.blend"))
