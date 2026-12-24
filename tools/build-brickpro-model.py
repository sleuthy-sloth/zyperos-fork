#!/usr/bin/env python3
"""Build the website's TrimUI Brick Pro (TG4040) in Blender, beside the Brick.

blender --background --python tools/build-brickpro-model.py -- [--render]

Source dimensions: TrimUI's dimension picture (86 wide x 130 tall x 22 deep
mm) and the places measured on TrimUI's six straight views of it at one
scale, the same numbers src/device/brickpro_measures.h gives the launcher's
own drawing of it (src/device/brickpro_model.c), each with where it comes
from. The pictures are reference only: nothing is traced from them, and
none of TrimUI's marks is on the model. This is a visual reconstruction,
not manufacturer CAD or a printable part. Every number below marked GUESS
is in the measures' GUESSED block, or not measured at all.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/brickpro-model/;
the deployment asset goes in design/handhelds/models/brickpro.glb.

The poster is drawn at the Pixel 2 poster's scale (8.807 px a millimetre:
its 109 mm frame over 960 px), in the same pose, light and camera, so the
page can stand them side by side, true to size, with the Brick's home on
its screen (the same 1024x768 screen and words), or BRICKPRO_SCREEN.
--render also draws the music section's picture the same way.
"""
import math
import sys
import os
from pathlib import Path
import bpy
from mathutils import Vector, Matrix

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/brickpro-model'
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = 0.001
objects = []
# The studio light's strength; the area lights below draw the clean highlights
STUDIO = float(os.environ.get('STUDIO', '1.0'))

def linear(c):
    return c / 12.92 if c < .04045 else ((c + .055) / 1.055) ** 2.4

def material(name, color, metal=0, rough=.4):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes.get('Principled BSDF')
    rgb = tuple(linear(int(color[i:i+2],16)/255) for i in (0,2,4))
    p.inputs['Base Color'].default_value = (*rgb,1)
    p.inputs['Metallic'].default_value = metal
    p.inputs['Roughness'].default_value = rough
    m.diffuse_color = (*rgb,1)
    return m

# The light grey Brick Pro of TrimUI's views: the shell light grey, the
# keys a darker grey with their letters moulded in them, F1 and F2 lit
# white, the sticks' caps dark on a light ring. Plastic, so no metal: a satin
# finish under a light clear coat.
def coated(m, weight=.6, rough=.12):
    p=m.node_tree.nodes.get('Principled BSDF')
    p.inputs['Coat Weight'].default_value=weight
    p.inputs['Coat Roughness'].default_value=rough
    return m
shell = coated(material('Light grey plastic shell', os.environ.get('BRICKPRO_SHELL','c9c8c4'), 0, .38), .35)
ledge = coated(material('Light grey plastic, shaded', 'bdbcb8', 0, .42), .35)
plastic = coated(material('Grey plastic keys', '7f7d7e', 0, .3), .5)
pills = material('Lit pills', 'f2f2ee', 0, .3)
engraved = material('Key markings', '4f4e4d', 0, .45)
rubber = material('Stick caps', '2a2a2c', 0, .65)
ring = coated(material('Stick rings', 'efefeb', 0, .35), .4)
black = material('Port and socket interiors', '0b0c10', 0, .75)
silver = material('Steel port rims', 'b9bfc0', .9, .24)
glass = material('Black glass', '07080b', .05, .12)
lightbar = material('Frosted light bar', 'f4f3f0', 0, .35)

# Rounded rectangles in x/z, counterclockwise. Radii: one value or (upper, lower).
def outline(w,h,r,n=8):
    pts=[]
    top,bottom=r if isinstance(r,tuple) else (r,r)
    for cx,cz,start,radius in [(w/2-top,h/2-top,0,top),(-w/2+top,h/2-top,90,top),(-w/2+bottom,-h/2+bottom,180,bottom),(w/2-bottom,-h/2+bottom,270,bottom)]:
        for j in range(n+1):
            a=math.radians(start+j*90/n)
            pts.append((cx+radius*math.cos(a),cz+radius*math.sin(a)))
    return pts

def mesh(name, verts, faces, mat):
    me=bpy.data.meshes.new(name)
    me.from_pydata(verts,[],faces); me.update()
    ob=bpy.data.objects.new(name,me); scene.collection.objects.link(ob)
    if mat: me.materials.append(mat)
    objects.append(ob)
    return ob

def consistent(ob):
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode='OBJECT'); ob.select_set(False)

def normals(ob):
    bpy.context.view_layer.objects.active=ob
    ob.select_set(True)
    mod=ob.modifiers.new('Weighted corner normals','WEIGHTED_NORMAL')
    mod.keep_sharp=True; mod.weight=50
    bpy.ops.object.modifier_apply(modifier=mod.name)
    ob.select_set(False)

def profile(name,rings,mat,cx=0,cz=0):
    # Each ring is (depth y,width,height,corner radius).
    verts=[]
    for y,w,h,r in rings: verts.extend((x+cx,y,z+cz) for x,z in outline(w,h,r))
    n=len(verts)//len(rings)
    faces=[tuple(reversed(range(n))), tuple(range((len(rings)-1)*n,len(rings)*n))]
    for k in range(len(rings)-1):
        for j in range(n):
            a=k*n+j; b=k*n+(j+1)%n
            faces.append((a,b,b+n,a+n))
    ob=mesh(name,verts,faces,mat)
    consistent(ob)
    return ob

def rounded(name,w,h,depth,r,loc,mat,bevel=0):
    x,y,z=loc
    if bevel:
        b=min(bevel,depth/3,(min(r) if isinstance(r,tuple) else r)/2)
        inset=tuple(max(.05,radius-b) for radius in r) if isinstance(r,tuple) else max(.05,r-b)
        rings=[(-depth/2,w-2*b,h-2*b,inset),(-depth/2+b,w,h,r),(depth/2-b,w,h,r),(depth/2,w-2*b,h-2*b,inset)]
    else: rings=[(-depth/2,w,h,r),(depth/2,w,h,r)]
    return profile(name,[(yy+y,ww,hh,rr) for yy,ww,hh,rr in rings],mat,x,z)

def cut(ob,cutter):
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Cut','BOOLEAN'); mod.operation='DIFFERENCE'; mod.solver='EXACT'; mod.object=cutter
    bpy.ops.object.modifier_apply(modifier=mod.name)
    objects.remove(cutter); bpy.data.objects.remove(cutter,do_unlink=True)

def joined(name,parts):
    # One cutter from many, so a row of holes is one boolean
    bpy.ops.object.select_all(action='DESELECT')
    for p in parts: p.select_set(True)
    bpy.context.view_layer.objects.active=parts[0]
    bpy.ops.object.join()
    for p in parts[1:]:
        if p in objects: objects.remove(p)
    parts[0].name=name
    parts[0].select_set(False)
    return parts[0]

def text(name,body,size,loc,mat,rot=(math.pi/2,0,0)):
    curve=bpy.data.curves.new(name,'FONT'); curve.body=body; curve.size=size
    curve.align_x='CENTER'; curve.align_y='CENTER'; curve.resolution_u=3
    ob=bpy.data.objects.new(name,curve); scene.collection.objects.link(ob)
    ob.location=loc; ob.rotation_euler=rot; curve.materials.append(mat)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.convert(target='MESH'); ob.select_set(False); objects.append(ob)
    return ob

def cylinder(name,r,depth,loc,mat,axis='Y',bevel=.12):
    bpy.ops.mesh.primitive_cylinder_add(vertices=48,radius=r,depth=depth,location=loc)
    ob=bpy.context.object; ob.name=name
    if axis=='Y': ob.rotation_euler[0]=math.pi/2
    elif axis=='X': ob.rotation_euler[1]=math.pi/2
    bpy.ops.object.transform_apply(location=False,rotation=True,scale=True)
    if mat: ob.data.materials.append(mat)
    objects.append(ob)
    if bevel:
        mod=ob.modifiers.new('Cap edge','BEVEL'); mod.width=bevel; mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name)
    for p in ob.data.polygons: p.use_smooth=len(p.vertices)==4
    ob.select_set(False)
    return ob

# The measures, from the body's middle (brickpro_measures.h's)
W,H=86.0,130.0
DEPTH=22.0           # to the grip's back (the sheet)
FRONT=-DEPTH/2       # the face
THIN_BACK=FRONT+12.0 # the thin part's back (the views)
THICK_BACK=DEPTH/2   # the grip's back
LEDGE=5.3            # GUESS: the grip's top, where the shoulders stand
STICK_OUT=4.0        # GUESS: the sticks' caps over the face

# One body, full depth, then the thin part's back cut away above the ledge.
# Front corners: top a rounded edge (1.0), bottom 7.0, as the views have
# them.
body=rounded('Plastic shell',W,H,THICK_BACK-FRONT,(1.0,7.0),(0,(FRONT+THICK_BACK)/2,0),shell,.9)
step=rounded('Ledge cutter',W+4,H,24,.1,(0,THIN_BACK+12,LEDGE+H/2),None)
cut(body,step)
bpy.context.view_layer.objects.active=body; body.select_set(True)
mod=body.modifiers.new('Moulded edges','BEVEL'); mod.width=.45; mod.segments=3
mod.limit_method='ANGLE'; mod.angle_limit=math.radians(40)
bpy.ops.object.modifier_apply(modifier=mod.name); body.select_set(False)

# The black glass, 84.0 x 65.9 about (0, 31.2), its top 0.8 under the top
# edge
gw,gh,gx,gz=84.0,65.9,0.0,31.2
cut(body,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,(.6,1.0),(gx,FRONT,gz),None))
rounded('Black glass',gw,gh,.5,(.55,.95),(gx,FRONT+.3,gz),glass,.08)
# The lit screen, 80.3 x 60.2 (3.95 in, 4:3), centred in the glass (GUESS,
# as the Brick's). A separate named mesh, so site/pixel2.js can draw the
# launcher on it.
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh=80.3,60.2; sy=FRONT+.04
screen=mesh('Screen',[(gx-sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz+sh/2),(gx-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad: centre (-25.7, -17.3), span 20.6, arms 7.8 wide
dx,dz=-25.7,-17.3
DH,DA=10.3,3.9
def crossmesh(name,half,arm,front,rear,mat,bevel=.35):
    pts=[(-arm,half),(arm,half),(arm,arm),(half,arm),(half,-arm),(arm,-arm),(arm,-half),(-arm,-half),(-arm,-arm),(-half,-arm),(-half,arm),(-arm,arm)]
    verts=[(dx+x,y,dz+z) for y in [front,rear] for x,z in pts]
    n=len(pts); faces=[tuple(range(n)),tuple(reversed(range(n,2*n)))]
    for i in range(n): faces.append((i,(i+1)%n,(i+1)%n+n,i+n))
    ob=mesh(name,verts,faces,mat)
    consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active=ob; ob.select_set(True)
        mod=ob.modifiers.new('Rounded cross','BEVEL'); mod.width=bevel; mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob
cut(body,crossmesh('D-pad socket cutter',DH+.45,DA+.45,FRONT-1,FRONT+1.6,None))
crossmesh('D-pad socket',DH+.43,DA+.43,FRONT+1.2,FRONT+1.5,black,.2)
crossmesh('D-pad',DH,DA,FRONT-1.3,FRONT+1.3,plastic,.6)
for i in range(4):
    a=i*math.pi/2; pts=[(-1.2,6.0),(1.2,6.0),(0,7.8)]
    verts=[(dx+x*math.cos(a)-z*math.sin(a),FRONT-1.32,dz+x*math.sin(a)+z*math.cos(a)) for x,z in pts]
    mesh('D-pad arrow %d'%i,verts,[(0,1,2)],engraved)

# A B X Y: the diamond about (25.8, -17.0), each key 7.45 from it, 7.9 across
ax,az=25.8,-17.0
for label,ox,oz in [('A',7.45,0),('B',0,-7.45),('X',0,7.45),('Y',-7.45,0)]:
    x,z=ax+ox,az+oz
    cut(body,cylinder(label+' bore',3.95+.45,3,(x,FRONT,z),None,bevel=0))
    cylinder(label+' socket',3.95+.43,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(label+' key',3.95,2.6,(x,FRONT-.05,z),plastic,bevel=.45)
    text(label+' marking',label,3.0,(x,FRONT-1.36,z),engraved)

# F1 and F2, the two lit pills over the face, 7.1 x 2.0, about (+-6.05, -8.3)
for name,x in [('F1',-6.05),('F2',6.05)]:
    cut(body,rounded(name+' bore',7.1+.8,2.0+.8,3,1.4,(x,FRONT,-8.3),None))
    rounded(name+' socket',7.1+.75,2.0+.75,.3,1.35,(x,FRONT+1.4,-8.3),black)
    rounded(name,7.1,2.0,2.2,1.0,(x,FRONT+.1,-8.3),pills,.3)
    text(name+' word',name,1.5,(x,FRONT-.02,-11.2),engraved)

# MENU, SELECT and START along the bottom, 5.1 across, 9.95 apart, MENU's
# word on its key, SELECT a square and START a triangle
for name,x in [('MENU',-9.95),('SELECT',0.0),('START',9.95)]:
    z=-56.75
    cut(body,cylinder(name+' bore',2.55+.4,3,(x,FRONT,z),None,bevel=0))
    cylinder(name+' socket',2.55+.38,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(name+' key',2.55,2.2,(x,FRONT+.15,z),plastic,bevel=.35)
text('MENU marking','MENU',.9,(-9.95,FRONT-.97,-56.75),engraved)
rounded('SELECT mark',1.5,1.5,.1,.15,(0,FRONT-.97,-56.75),engraved)
mesh('START mark',[(9.95-.7,FRONT-.97,-56.75-.85),(9.95-.7,FRONT-.97,-56.75+.85),(9.95+.9,FRONT-.97,-56.75)],[(0,1,2)],engraved)

# The speakers' dot grilles, two rows of six either side, 8.3 wide, about
# (+-28.15, -56.1)
for gxm in (-28.15,28.15):
    holes=[]
    for dzr in (.8,-.8):
        for i in range(6):
            holes.append(cylinder('Grille hole',.42,3,(gxm-8.3/2+.45+i*(8.3-.9)/5,FRONT,-56.1+dzr),None,bevel=0))
    cut(body,joined('Grille cutter',holes))
    rounded('Grille floor',8.6,3.4,.1,.4,(gxm,FRONT+1.2,-56.1),black)

# The sticks, either side under the d-pad and the diamond: a light ring
# standing out of the face round a dark cap (GUESS: the ring's and the
# cap's sizes, the measures' GUESSED block)
def stick(name,x,z):
    rg=cylinder(name+' ring',7.3+.7,1.2,(x,FRONT-.2,z),ring,bevel=.3)
    cut(rg,cylinder(name+' ring hole',7.3,3,(x,FRONT,z),None,bevel=0))
    cut(body,cylinder(name+' well',7.3,3,(x,FRONT,z),None,bevel=0))
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+.2,z))
    collar=bpy.context.object; collar.name=name+' collar'
    collar.scale=(7.0,STICK_OUT*.4,7.0)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for poly in collar.data.polygons: poly.use_smooth=True
    collar.data.materials.append(rubber); objects.append(collar); collar.select_set(False)
    cylinder(name+' shaft',2.2,STICK_OUT,(x,FRONT-STICK_OUT/2,z),rubber,bevel=0)
    cap=cylinder(name+' cap',6.8,1.4,(x,FRONT-STICK_OUT+.7,z),rubber,bevel=.45)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64,ring_count=32,radius=24,location=(x,FRONT-STICK_OUT-24+.5,z))
    dish=bpy.context.object; objects.append(dish); dish.select_set(False)
    cut(cap,dish)
for name,x in [('Left stick',-17.9),('Right stick',17.9)]:
    stick(name,x,-39.9)

# Side keys stand on the thin part's sides, 6.3 behind the front
SIDE_Y=FRONT+6.3
def sidepiece(name,w,h,depth,r,side,y,z,mat,surface):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.12,depth/3))
    ob.rotation_euler=(0,0,side*math.pi/2)
    ob.location=(side*surface,y,z)
    return ob
EDGE=W/2
def side_key(name,length,width,side,z,mat=plastic):
    cut(body,sidepiece(name+' bore',width+.6,length+.6,3,min(width,length)/2+.3,side,SIDE_Y,z,None,EDGE))
    sidepiece(name+' socket',width+.55,length+.55,.2,min(width,length)/2+.27,side,SIDE_Y,z,black,EDGE-1.2)
    sidepiece(name,width,length,1.8,min(width,length)/2,side,SIDE_Y,z,mat,EDGE-.1)
# Left: VOL+ and VOL-, 10.1 long, and HOME, 9.0 long, its word on it
side_key('VOL+',10.1,5.1,-1,46.85)
side_key('VOL-',10.1,5.1,-1,34.55)
side_key('HOME',9.0,5.1,-1,13.1)
text('HOME word','HOME',1.2,(-EDGE-.02,SIDE_Y,13.1),engraved,(math.pi/2,-math.pi/2,-math.pi/2))
# Right: the slide switch in its slot, 10.0 long, and POWER under it, round,
# 5.9 across
cut(body,sidepiece('Switch slot cutter',3.0,10.0,3,1.4,1,SIDE_Y,42.0,None,EDGE))
sidepiece('Switch slot floor',3.0,10.0,.2,1.4,1,SIDE_Y,42.0,black,EDGE-1.2)
sidepiece('Switch',2.4,4.2,1.5,1.1,1,SIDE_Y,42.0+2.6,plastic,EDGE-.35)
side_key('POWER',5.9,5.1,1,25.05)

# The shoulders on the ledge, up to 15.3: L1 and R1 19.0 wide from the
# body's edges, L2 and R2 9.7 beside the USB-C housing, 26.8 wide between
# them, its port 8.0 x 2.4 in its back
LY=(THIN_BACK+THICK_BACK)/2; LD=THICK_BACK-THIN_BACK-.8
TALL=15.3-LEDGE
for prefix,side in [('L',-1),('R',1)]:
    rounded(prefix+'1',19.0-.5,TALL,LD,.8,(side*33.5,LY,LEDGE+TALL/2),plastic,.4)
    rounded(prefix+'2',9.7-.5,TALL-.4,LD-.6,.8,(side*18.6,LY,LEDGE+(TALL-.4)/2),plastic,.4)
housing=rounded('USB-C housing',26.8,TALL-1.5,LD+.4,1.0,(0,LY,LEDGE+(TALL-1.5)/2),ledge,.4)
port=rounded('USB-C port cutter',8.0,2.4,4,1.1,(0,THICK_BACK,LEDGE+(TALL-1.5)/2),None)
cut(housing,port)
rounded('USB-C port interior',7.9,2.3,.1,1.05,(0,THICK_BACK-1.2,LEDGE+(TALL-1.5)/2),black)

# The top edge's light bar, 45.6 wide, centred, in front of the housing
cut(body,rounded('Light bar cutter',45.9,2,1.3,.5,(0,THIN_BACK-1.6,H/2),None))
rounded('Light bar',45.6,.6,1.1,.45,(0,THIN_BACK-1.6,H/2-.35),lightbar)

# The grip's ribs across its back, 15 of them 2.48 apart from 7.5 under the
# ledge's middle (GUESS: their width, 80)
grooves=[rounded('Back rib',80.0,.9,1.0,.4,(0,THICK_BACK,-7.5-i*2.48),None) for i in range(15)]
cut(body,joined('Back rib cutter',grooves))

for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('TrimUI Brick Pro',None); scene.collection.objects.link(root)
for ob in objects: ob.parent=root
# The Pixel 2's studio, unchanged, so the two posters match
scene.render.engine='CYCLES'; scene.cycles.samples=32
scene.cycles.use_denoising=True
scene.render.image_settings.file_format='PNG'
scene.render.film_transparent=False
# A real studio around the product, for its reflections: Blender's own
# studio light (Poly Haven's studio_small_01, CC0), the same one the web page
# lights the 3D model with (design/handhelds/models/studio.hdr)
scene.world.use_nodes=True
world_nodes=scene.world.node_tree.nodes; world_nodes.clear()
studio_image=world_nodes.new('ShaderNodeTexEnvironment')
studio_image.image=bpy.data.images.load(str(Path(bpy.utils.system_resource('DATAFILES'))/'studiolights/world/studio.exr'))
background=world_nodes.new('ShaderNodeBackground'); background.inputs[1].default_value=STUDIO
world_out=world_nodes.new('ShaderNodeOutputWorld')
scene.world.node_tree.links.new(studio_image.outputs['Color'],background.inputs['Color'])
scene.world.node_tree.links.new(background.outputs[0],world_out.inputs['Surface'])
scene.view_settings.view_transform='AgX'
scene.view_settings.look='AgX - Medium High Contrast'

def area(name,loc,power,size,scale=1):
    data=bpy.data.lights.new(name,'AREA'); data.energy=power; data.shape='RECTANGLE'; data.size=size; data.size_y=size*scale
    ob=bpy.data.objects.new(name,data); scene.collection.objects.link(ob); ob.location=loc
    ob.rotation_euler=(Vector((0,0,0))-ob.location).to_track_quat('-Z','Y').to_euler()
    return ob
area('Large softbox',(-80,-100,110),220000,90,1.5)
area('Right strip',(85,-35,35),160000,20,5)
area('Rear rim',(30,70,90),240000,65,1.5)
area('Front fill',(0,-110,-40),55000,70)
# Behind the camera: what a satin metal face mirrors back at the viewer
area('Front softbox',(0,-300,25),float(os.environ.get('FRONT','400000')),700,.45)
camdata=bpy.data.cameras.new('Review camera'); camera=bpy.data.objects.new('Review camera',camdata); scene.collection.objects.link(camera); scene.camera=camera
camdata.type='ORTHO'; camdata.ortho_scale=135
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'brickpro.blend'))
# The deployment geometry as material primitives, the screen apart
bpy.ops.object.select_all(action='DESELECT')
for ob in objects:
    if ob != screen: ob.select_set(True)
bpy.context.view_layer.objects.active=body
bpy.ops.object.join()
body.name='Housing and controls'
bpy.ops.object.select_all(action='DESELECT')
root.select_set(True); body.select_set(True); screen.select_set(True)
root.scale=(.001,)*3
(ROOT/'design/handhelds/models').mkdir(parents=True,exist_ok=True)
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/brickpro.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
root.scale=(1,1,1)
# The site's camera (site/pixel2.js), for the poster and the music picture:
# in perspective, EYE_LONG times the handheld's longest side from the middle
# of what the GLB holds (the page turns it about that middle), seeing `frame`
# mm across the picture's longer side there, so the poster is the page's
# first frame of the model (DESIGN.md 11.10)
EYE_LONG=3.7
def perspective(frame):
    turn=root.rotation_euler.copy(); root.rotation_euler=(0,0,0); bpy.context.view_layer.update()
    corners=[ob.matrix_world@Vector(c) for ob in (body,screen) for c in ob.bound_box]
    lo=Vector([min(c[i] for c in corners) for i in range(3)]); hi=Vector([max(c[i] for c in corners) for i in range(3)])
    middle=root.matrix_world.inverted()@((lo+hi)/2); eye=EYE_LONG*max(hi.x-lo.x,hi.z-lo.z)
    root.rotation_euler=turn; bpy.context.view_layer.update()
    middle=root.matrix_world@middle
    camdata.type='PERSP'; camdata.sensor_fit='AUTO'; camdata.angle=2*math.atan(frame/2/eye)
    camdata.clip_start=eye/10; camdata.clip_end=eye*3
    camera.location=middle+Vector((0,-eye,0))
    camera.rotation_euler=(middle-camera.location).to_track_quat('-Z','Y').to_euler()
if '--render' in sys.argv:
    inspection=area('Inspection fill',(0,-100,0),65000,90)
    for name,loc in [('front',(0,-220,0)),('back',(0,220,0)),('left',(-220,0,0)),('right',(220,0,0)),('top',(0,0,220)),('bottom',(0,0,-220))]:
        camera.location=loc
        inspection.location=Vector(loc).normalized()*110
        inspection.rotation_euler=(-inspection.location).to_track_quat('-Z','Y').to_euler()
        camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
        if name in ('left','right'):
            scene.render.resolution_x=400; scene.render.resolution_y=1100; camdata.ortho_scale=140
        elif name in ('top','bottom'):
            scene.render.resolution_x=1000; scene.render.resolution_y=360; camdata.ortho_scale=95
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=800; scene.render.resolution_y=1100; camdata.ortho_scale=140
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 109 mm over its 960 px is 8.807
    # px a millimetre, so 1280 px is 145.3 mm, room for its 130
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1280*109/960)
    scene.render.resolution_x=880; scene.render.resolution_y=1280
    scene.render.film_transparent=True
    nodes=display.node_tree.nodes; nodes.clear()
    image=nodes.new('ShaderNodeTexImage'); image.image=bpy.data.images.load(os.environ.get('BRICKPRO_SCREEN', str(ROOT/'res/readme/brickpro/systems.png')))
    emission=nodes.new('ShaderNodeEmission'); output=nodes.new('ShaderNodeOutputMaterial')
    display.node_tree.links.new(image.outputs['Color'],emission.inputs['Color'])
    display.node_tree.links.new(emission.outputs[0],output.inputs['Surface'])
    scene.render.filepath=str(OUT/'hero.png')
    bpy.ops.render.render(write_still=True)
    # The poster as WebP, a twentieth of a PNG's bytes: its alpha lossless,
    # its colours at quality 90. The thumbnail and the music picture stay PNG
    settings=scene.render.image_settings; was=(settings.file_format,settings.color_mode,settings.quality)
    settings.file_format='WEBP'; settings.color_mode='RGBA'; settings.quality=90
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/brickpro-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    # The page's row of handhelds shows a quarter of it (site/devices.json)
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/brickpro-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/brickpro/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/brickpro/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/brickpro-music.png'))
print('Brick asset:',ROOT/'design/handhelds/models/brickpro.glb')
