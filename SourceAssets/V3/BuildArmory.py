"""Rebuild original reward coffers and weapons. Run in Blender background mode."""
from pathlib import Path
import json
import math
import bpy
import bmesh
import numpy as np
from mathutils import Vector

OUT = Path(__file__).resolve().parent
FBX = OUT / "Meshes"
FBX.mkdir(exist_ok=True)
HINGE = (-30, 0, 45)
# Linear RGB colors, roughness, metalness. The game uses the same palette.
PALETTE = {
    "Wood": ((0.026, 0.145, 0.143), .6, .04),
    "Plank": ((0.041, 0.195, 0.176), .56, .04),
    "Lining": ((0.019, 0.044, 0.054), .83, .02),
    "Iron": ((0.058, 0.086, 0.108), .38, .65),
    "Grip": ((0.105, 0.049, 0.039), .71, .04),
    "Copper": ((0.56, .212, .084), .31, .72),
    "Silver": ((.52, .67, .76), .27, .78),
    "Gold": ((.82, .48, .084), .29, .74),
    "Amber": ((1.0, .418, .055), .22, .18),
    "Jade": ((.065, .81, .69), .25, .26),
    "Steel": ((.29, .45, .56), .29, .80),
    "Edge": ((.67, .82, .86), .22, .77),
    "Lacquer": ((.172, .035, .046), .45, .21),
}
manifest = {"palette": PALETTE, "meshes": {}}

def paint_grain():
    """Paint a tileable, elongated grain map shared by the dark teal planks."""
    size=512
    v,u=np.mgrid[:size,:size]*(2*math.pi/size)
    warp=.32*np.sin(u*2+1.6*np.sin(v))+.14*np.sin(3*u-5*v)+.11*np.sin(5*u+2*v)
    bands=np.sin(12*v+warp*3+.33*np.sin(5*v+u))
    cuts=np.maximum(0,bands-.40)**2
    threads=np.sin(38*v+warp*11+.4*np.sin(7*u+9*v))
    fine=np.maximum(0,threads-.55)**2
    brushed=.83+.05*np.sin(7*v+warp*2)+.024*np.sin(2*u+3*v)-.71*cuts-.37*fine
    rgba=np.ones((size,size,4),dtype=np.float32)
    rgba[:,:,:3]=np.clip(brushed,.40,1)[:,:,None]
    img=bpy.data.images.new("T_V3_Grain",width=size,height=size)
    img.colorspace_settings.name="Non-Color"
    img.pixels.foreach_set(rgba.ravel())
    img.filepath_raw=str(OUT/"T_V3_Grain.png")
    img.file_format="PNG"
    img.save()
    bpy.data.images.remove(img)

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.render.fps = 30
    if not (OUT/"T_V3_Grain.png").exists():
        paint_grain()
    grain=bpy.data.images.load(str(OUT/"T_V3_Grain.png"))
    grain.colorspace_settings.name="Non-Color"
    grain.pack()
    for name, (color, rough, metal) in PALETTE.items():
        mat = bpy.data.materials.new("M_V3_" + name)
        mat.diffuse_color = (*color, 1)
        mat.use_nodes = True
        shader = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        shader.inputs["Base Color"].default_value = (*color, 1)
        shader.inputs["Roughness"].default_value = rough
        shader.inputs["Metallic"].default_value = metal
        if name in {"Wood","Plank"}:
            uv=mat.node_tree.nodes.new("ShaderNodeUVMap")
            uv.uv_map="Grain"
            tex=mat.node_tree.nodes.new("ShaderNodeTexImage")
            tex.image=grain
            mix=mat.node_tree.nodes.new("ShaderNodeMixRGB")
            mix.blend_type="MULTIPLY"
            mix.inputs[0].default_value=1
            mix.inputs[1].default_value=(*color,1)
            mat.node_tree.links.new(uv.outputs["UV"],tex.inputs["Vector"])
            mat.node_tree.links.new(tex.outputs["Color"],mix.inputs[2])
            mat.node_tree.links.new(mix.outputs[0],shader.inputs["Base Color"])

def native(p):
    # Input is in game centimeters. Source meshes are stored in meters.
    return Vector((p[0] * .01, -p[1] * .01, p[2] * .01))

class Geometry:
    def __init__(self, name, pivot=(0,0,0)):
        self.name, self.pivot = name, Vector(pivot)
        self.vertices, self.faces, self.assignments = [], [], []

    def strips(self, loops, sides, caps=True):
        off, count = len(self.vertices), len(loops[0])
        for loop in loops:
            assert len(loop) == count
            self.vertices.extend(native(Vector(p) - self.pivot) for p in loop)
        if isinstance(sides, str):
            sides = [sides] * (len(loops) - 1)
        for j, style in enumerate(sides):
            for k in range(count):
                n = (k + 1) % count
                i = off + j * count
                self.faces.append((i+k, i+n, i+count+n, i+count+k))
                self.assignments.append(style if isinstance(style, str) else style[k])
        if caps:
            for index, style in [(0,sides[0]), (len(loops)-1,sides[-1])]:
                self.faces.append(tuple(off+index*count+k for k in range(count)))
                self.assignments.append(style if isinstance(style, str) else style[0])

    def finish(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.vertices, [], self.faces)
        styles = list(dict.fromkeys(self.assignments))
        for style in styles:
            mesh.materials.append(bpy.data.materials["M_V3_" + style])
        for face, style in zip(mesh.polygons, self.assignments):
            face.material_index = styles.index(style)
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bmesh.ops.triangulate(bm, faces=list(bm.faces))
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        # Put each flat face in its own cell. Constant-color materials need no seams
        # across neighboring faces, and the layout also works as a lightmap UV.
        mesh.uv_layers.new(name="UVMap")
        mesh.uv_layers.new(name="Grain")
        uv,grain = mesh.uv_layers["UVMap"],mesh.uv_layers["Grain"]
        grid = math.ceil(math.sqrt(len(mesh.polygons)))
        for f in mesh.polygons:
            corners = [mesh.vertices[i].co for i in f.vertices]
            tangent = (corners[1] - corners[0]).normalized()
            bitangent = f.normal.cross(tangent)
            points = [(p.dot(tangent), p.dot(bitangent)) for p in corners]
            xmin, ymin = map(min, zip(*points))
            xmax, ymax = map(max, zip(*points))
            scale = .84 / max(xmax-xmin,ymax-ymin,.000001)
            for i, (x,y) in zip(f.loop_indices, points):
                uv.data[i].uv = ((f.index % grid+.08+(x-xmin)*scale)/grid,
                                 (f.index // grid+.08+(y-ymin)*scale)/grid)
            normal=f.normal
            for i,p in zip(f.loop_indices,corners):
                x,y,z=p+native(self.pivot)
                if abs(normal.z)>=max(abs(normal.x),abs(normal.y)):
                    gu,gv=y,x
                elif abs(normal.x)>abs(normal.y):
                    gu,gv=y,z
                else:
                    gu,gv=x,z
                grain.data[i].uv=(gu/.72,gv/.34)
        mesh.uv_layers.active_index=0
        uv.active_render=True
        ob = bpy.data.objects.new(self.name, mesh)
        bpy.context.collection.objects.link(ob)
        return ob

def octagon(rx, ry, cut):
    return [(rx,-ry+cut),(rx,ry-cut),(rx-cut,ry),(-rx+cut,ry),(-rx,ry-cut),
            (-rx,-ry+cut),(-rx+cut,-ry),(rx-cut,-ry)]

def collar(g, center, rx, ry, cut, height, trim, bevel):
    x, y, z = center
    profiles = [(rx-bevel,ry-bevel,0),(rx,ry,bevel),(rx,ry,height-bevel),
                (rx-bevel,ry-bevel,height)]
    g.strips([[(x+a,y+b,z+c) for a,b in octagon(u,v,cut)] for u,v,c in profiles], trim)

def section(g, outline, widths, style):
    """Extrude a side-view outline along Y with symmetric bevel highlights."""
    lo,hi = widths
    center = sum((Vector(p) for p in outline),Vector((0,0)))/len(outline)
    bevel = min((hi-lo)*.16,.48)
    loops=[]
    for y,inset in [(lo,bevel),(lo+bevel,0),(hi-bevel,0),(hi,bevel)]:
        ring=[]
        for p in outline:
            v=Vector(p)
            v+=(center-v).normalized()*inset
            ring.append((v.x,y,v.y))
        loops.append(ring)
    g.strips(loops,style)

def pin(g, center, direction, radius, length, style, count=8):
    o, axis = Vector(center), Vector(direction).normalized()
    u = axis.cross(Vector((0,0,1)) if abs(axis.z)<.8 else Vector((0,1,0))).normalized()
    v = axis.cross(u)
    rings = []
    for t, r in [(-length*.5,radius*.83),(-length*.3,radius),(length*.23,radius),(length*.5,radius*.75)]:
        rings.append([o+t*axis+r*(u*math.cos(2*math.pi*i/count)+v*math.sin(2*math.pi*i/count))
                      for i in range(count)])
    g.strips(rings,style)

def diamond(g, x, y, z, width, height, depth, style):
    levels = [(x-width*.015, .85),(x+depth*.28,1),(x+depth,.69)]
    g.strips([[(a,y+width*s,z),(a,y,z+height*s),(a,y-width*s,z),(a,y,z-height*s)]
              for a,s in levels], style)

def arch_loop(y, r, h, bottom):
    vertices = [(r*math.cos(math.pi*i/10), y, bottom+h*math.sin(math.pi*i/10)) for i in range(11)]
    return vertices

def arch_sleeve(g, ya, yb, r, h, inner_r, inner_h, bottom, inner_bottom, style):
    def arch(y):
        return arch_loop(y,r,h,bottom) + arch_loop(y,inner_r,inner_h,inner_bottom)[::-1]
    side_style = [style[0] if i%2==0 else style[1] for i in range(10)] + [style[0]] + [style[2]]*10 + [style[0]]
    g.strips([arch(ya),arch(yb)],[side_style])

def chest(tier):
    geom = Geometry("SM_Chest"+tier+"Base")
    dimensions = [(25.2,39.2,4),(27.8,42.4,7),(29.0,44.0,12),(29.0,44.0,14.6),
                  (28.7,43.7,15.2),(29.0,44.0,15.85),(29.0,44.0,25.2),
                  (28.7,43.7,25.8),(29.0,44.0,26.4),(29.0,44.0,36.4),
                  (29.75,44.8,37.5),(29.75,44.8,43.65),(25.3,40.1,43.65),
                  (24.1,38,11.2)]
    colors = ["Iron","Wood","Wood","Lining","Lining","Plank","Lining","Lining","Wood",
              "Iron","Iron",tier,"Lining"]
    geom.strips([[(a,b,z) for a,b in octagon(rx,ry,3.1)] for rx,ry,z in dimensions],colors)
    for x in (-23.3,23.3):
        for y in (-36.3,36.3):
            collar(geom,(x,y,0),5.9,7.7,1.9,10.4,tier,1.65)
    for y in (-29.5,29.5):
        for sign in (-1,1):
            outline = [(sign*x,z) for x,z in [(25,6.8),(28.4,6.9),(30.8,12.2),(30.8,42.7),
                                                (29.5,43.4),(28.2,42.3),(28.2,12.4)]]
            section(geom,outline,[y-5.6,y+5.6],tier)
            for z in [15.5,38.6]:
                pin(geom,(sign*30.9,y,z),(sign,0,0),1.2,1.05,"Iron")
        pin(geom,(-30,y,45),(0,1,0),2.7,9.5,"Iron",12)
    for side in (-1,1):
        # Faceted side plaques are visible from both flanks.
        for x in (-15,15):
            pin(geom,(x,side*43.9,26),(0,side,0),2.2,1.8,tier)
    diamond(geom,29.0,0,36.3,5.1,5.8,2.15,"Iron")
    base = geom.finish()
    geom = Geometry("SM_Chest"+tier+"Lid",HINGE)
    arch_sleeve(geom,-43.7,43.7,29.25,18.8,26.4,16.0,45.05,44.5,("Plank","Wood","Lining"))
    for y in (-42.1,42.1):
        # End cheeks make the vault a closed, hollow, readable lid.
        outline = [(a,c) for a,b,c in arch_loop(0,29.42,18.9,45.15)]
        outline += [(-28.0,44.55),(28,44.55)]
        section(geom,outline,[y-1.75,y+1.75],"Wood")
    for y in (-29.5,29.5):
        arch_sleeve(geom,y-5.85,y+5.85,30.65,20.0,28.9,18.1,45.1,44.75,(tier,tier,"Iron"))
        pin(geom,(-30,y-6.25,45),(0,1,0),2.55,3.35,tier,12)
        pin(geom,(-30,y+6.25,45),(0,1,0),2.55,3.35,tier,12)
    # Suspended diamond clasp crosses the seam when closed and lifts with the lid.
    diamond(geom,28.8,0,45.1,10.8,11.8,3.5,tier)
    diamond(geom,32.0,0,45.1,6.8,7.8,2.07,"Iron")
    diamond(geom,33.8,0,45.1,4.65,5.4,1.75,"Amber" if tier!="Silver" else "Jade")
    rank = {"Copper":1,"Silver":2,"Gold":3}[tier]
    for i in range(rank):
        pin(geom,(28.0,(i-(rank-1)/2)*4.6,50.85),(.82,0,.57),1.7,2.65,tier)
    return base, geom.finish()

def melee(name):
    g = Geometry("SM_"+name)
    # Blade cross-sections form a raised center ridge with two real cutting edges.
    profiles = {
        "Greatsword":[(13,0,5.4,1.9),(20,0,7.7,2.25),(29,0,5.95,2.1),
                      (100,0,5.65,1.42),(114,.15,4.1,1.1),(125,.3,.28,.18)],
        "Knife":[(7,0,2.55,.91),(10.2,-.4,3.4,1.02),(22,.3,3.2,.8),
                 (29,1.6,1.93,.49),(34,2.7,.12,.1)],
        "Katana":[(10,0,2.15,.82),(37,-.5,2.11,.71),(61,-2.1,1.94,.64),
                  (79,-4.35,1.82,.52),(91,-6.35,1.53,.43),(97,-8.1,.12,.1)]
    }[name]
    blade = []
    for z,offset,w,t in profiles:
        ridge = offset if name=="Greatsword" else offset-w*.4
        blade.append([(offset+w,0,z),(ridge,t,z),(offset-w,0,z),(ridge,-t,z)])
    g.strips(blade,[["Edge","Steel","Steel","Edge"]]*(len(blade)-1))
    lower,upper = {"Greatsword":(-18.0,13),"Knife":(-6.2,7),"Katana":(-10.5,10)}[name]
    thick = {"Greatsword":2.2,"Knife":1.72,"Katana":1.65}[name]
    pin(g,(0,0,(lower+upper)/2),(0,0,1),thick,(upper-lower)*1.04,"Grip",10)
    for i in range(1,6):
        z = lower+1.9+(upper-lower-3.4)*i/6
        pin(g,(0,0,z),(.14,0,1),thick*1.055,.85,"Iron" if name=="Greatsword" else "Lacquer",10)
    if name=="Greatsword":
        section(g,[(-14.0,8.8),(-12.5,13.2),(-5,17.6),(0,16.7),(5,17.6),(12.5,13.2),
                   (14.0,8.8),(4.3,12.2),(0,10.2),(-4.3,12.2)],[-2.55,2.55],"Copper")
        pin(g,(0,0,14.2),(0,1,0),3.65,5.95,"Jade")
    elif name=="Katana":
        collar(g,(0,0,8.25),5.2,3.55,1.7,2.8,"Gold",.7)
    else:
        section(g,[(-5.1,6.1),(-4.2,8.8),(1.1,8.5),(5.0,10.2),(5.8,8.25),(2,5.7)],[-1.68,1.68],"Iron")
    pin(g,(0,0,lower+.15),(0,0,1),thick*1.32,3.65,"Gold" if name=="Katana" else "Copper")
    return g.finish()

def gun(name):
    # These chunky fantasy props share a palette, with a different silhouette per class.
    g = Geometry("SM_"+name)
    casing = {"Pistol":"Copper","SMG":"Wood","Rifle":"Lacquer"}[name]
    frame = {"Pistol":[(-8,7),(-5.5,13.6),(13.5,14),(20.1,11.9),(18,7.3),(5,6.0),(-4,5.8)],
             "SMG":[(-15,7),(-12.1,14.2),(18.6,14.2),(27.3,11.4),(24,6.0),(3,5.3),(-8,4.4)],
             "Rifle":[(-19.3,6.6),(-14,14.1),(23,14.1),(32,12),(28.2,6.6),(2.6,5.4),(-12,4)]}[name]
    width = {"Pistol":2.05,"SMG":2.7,"Rifle":2.63}[name]
    section(g,frame,[-width,width],"Iron")
    shell = {"Pistol":[(-6.6,10.6),(-4.6,14.6),(15.7,14.9),(20.8,12.2),(18.3,10.1),(3.1,10.7)],
             "SMG":[(-11.8,9),(-7,14.8),(17.2,15.1),(22.9,12.3),(20.3,9.2),(2,8.0)],
             "Rifle":[(-12.4,10.2),(-9.1,14.85),(8.1,15.1),(13.6,12.0),(9,9.5),(1.5,8.9)]}[name]
    section(g,shell,[-width-.43,width+.43],casing)
    section(g,[(-3.3,7.8),(3.1,7.5),(2.4,3.8),(-1.65,-6.2),(-6.2,-5.0),(-5.1,-2.0)],[-1.85,1.85],"Grip")
    for i in range(3):
        pin(g,(-2.7+i*.75,0,-3+i*2.35),(0,1,0),.65,3.95,casing)
    # Open trigger-loop silhouette, machined as a single curved bar.
    section(g,[(1.8,6.8),(11.3,7.3),(10.35,1.1),(7.6,-.65),(-.8,-.42),(-.15,1.1),
               (6.9,1.1),(8.6,2.45),(9.05,5.68),(1.2,5.13)],[-.9,.9],"Iron")
    if name=="Pistol":
        pin(g,(19.45,0,10.7),(1,0,0),2.42,6.6,"Steel",10)
        pin(g,(22.69,0,10.7),(1,0,0),1.30,.7,"Lining",10)
        section(g,[(-5,14.3),(-3.25,16.4),(-1.7,16.4),(-1,14.2)],[-1.2,1.2],"Iron")
    else:
        long = name=="Rifle"
        end = 44.3 if long else 31.5
        stockend = -35.8 if long else -24.7
        section(g,[(-9,12),(-14.1,13.2),(stockend+1.8,11.6),(stockend,9.1),
                   (stockend,-.2),(stockend+3.2,-.3),(-16.0,6.2),(-9.5,6.7)],[-2.07,2.07],"Grip" if long else "Steel")
        section(g,[(stockend-.55,11.7),(stockend+2.9,11.9),(stockend+2.7,-.2),(stockend-.9,-1.6)],
                [-2.41,2.41],"Iron")
        section(g,[(5,7.2),(11.7,7.4),(12.3,.6),(15.2,-5.1),(13.3,-7.95),(8.2,-6.4),(6.2,-.1)],
                [-1.65,1.65],"Steel" if long else "Copper")
        pin(g,((end+22)/2,0,10.4),(1,0,0),1.75,end-21.3,"Steel",10)
        pin(g,(end,0,10.4),(1,0,0),2.95,5.1,"Iron",10)
        pin(g,(end+2.46,0,10.4),(1,0,0),1.47,.88,"Lining",10)
        if long:
            section(g,[(14.8,8.4),(16.3,14.1),(31.7,13.0),(34.3,10.9),(30.2,7.65)],
                    [-2.85,2.85],"Wood")
            for x in (19,23,27):
                pin(g,(x,0,10.8),(0,1,0),1.0,6.0,"Iron")
            section(g,[(-8.2,14.1),(-6.5,17.6),(3.0,17.6),(4.0,14.2)],[-1.4,1.4],"Iron")
            pin(g,(-1.6,0,18.35),(1,0,0),1.95,13.5,"Steel",10)
        else:
            for x in (7.6,11.4,15.2):
                pin(g,(x,0,11.5),(0,1,0),1.08,6.55,"Iron")
            section(g,[(-5.1,14.5),(-3.5,17.3),(1.3,17.3),(3.3,14.5)],[-1.13,1.13],"Steel")
    return g.finish()

def export(ob):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    result = bpy.ops.export_scene.fbx(filepath=str(FBX/(ob.name+".fbx")),use_selection=True,
            object_types={"MESH"},axis_forward="-Z",axis_up="Y",use_mesh_modifiers=True,
            mesh_smooth_type="FACE",apply_scale_options="FBX_SCALE_UNITS",bake_anim=False,
            add_leaf_bones=False, use_triangles=True, use_custom_props=False)
    assert result == {"FINISHED"}
    points = [v.co for v in ob.data.vertices]
    converted = [(v.x*100, -v.y*100, v.z*100) for v in points]
    manifest["meshes"][ob.name] = {"min":list(map(min,zip(*converted))),
                                   "max":list(map(max,zip(*converted))),"tris":len(ob.data.polygons)}

def animate(lid):
    lid.location = native(HINGE)
    ad = lid.animation_data_create()
    for name,keys,start in [
        ("Chest_Open",[(1,0),(4,4),(13,91),(18,105),(22,102)],1),
        ("Chest_Close",[(1,102),(6,98),(14,30),(19,0),(22,0)],32)]:
        ad.action = bpy.data.actions.new(name)
        ad.action.use_fake_user = True
        for frame,deg in keys:
            lid.rotation_euler[1] = -math.radians(deg)
            lid.keyframe_insert(data_path="rotation_euler",index=1,frame=frame)
        action, slot = ad.action, ad.action_slot
        ad.action = None
        track = ad.nla_tracks.new()
        track.name = name
        strip = track.strips.new(name,start,action)
        strip.action_slot = slot
        strip.extrapolation = "NOTHING"
    bpy.context.scene.frame_end = 53
    # Hold fully open between clips and close again by frame 51.
    ad.nla_tracks[0].strips[0].extrapolation = "HOLD_FORWARD"
    bpy.context.scene.frame_set(1)

def configure_view(center,distance):
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                space = area.spaces.active
                space.shading.color_type = "MATERIAL"
                space.region_3d.view_distance = distance
                space.region_3d.view_location = center
                space.region_3d.view_rotation = Vector((1,1,.72)).to_track_quat("Z","Y")
    scene = bpy.context.scene
    scene.world = scene.world or bpy.data.worlds.new("Studio")
    scene.world.color = (.20,.20,.20)

def save(name):
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(name+".blend")),compress=True)

if __name__ == "__main__":
    for tier in ("Copper","Silver","Gold"):
        reset()
        base,lid = chest(tier)
        export(base)
        export(lid)
        animate(lid)
        configure_view((0,0,.36),1.62)
        save("Chest"+tier)
    reset()
    for i, kind in enumerate(("Greatsword","Knife","Katana","Pistol","SMG","Rifle")):
        ob = melee(kind) if i<3 else gun(kind)
        export(ob)
        ob.location = ((i%3-1)*.94,(i//3)*1.10,0)
    configure_view((0,.45,.42),3.9)
    save("Armory")
    (OUT/"MeshManifest.json").write_text(json.dumps(manifest,indent=2))
