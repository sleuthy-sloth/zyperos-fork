#!/usr/bin/env python3
"""Build the Anbernic RG35XX SP in Blender, open flat.

blender --background --python tools/build-rg35xxsp-model.py -- [--render]

Source dimensions: the maker's listing (8.9 x 8.5 x 2.7 cm closed) and the
places src/device/rg35xxsp_measures.h gives the launcher's own drawing of
it, each with the published picture it comes from (the maker's six views of
the silver SP with its lid open flat, and its product sheet's line drawing).
The pictures are reference only: nothing is traced from them, and no maker's
mark is on the model. This is a visual reconstruction, not CAD or a
printable part.

Every number below marked GUESS was not measured: read off a picture at an
angle, or picked to look right. A measured number replaces a GUESS here and
in rg35xxsp_measures.h.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres; x and z from the middle of the open front (about the
hinge), y from the middle of the base's thickness. glTF export converts to
y-up. The editable .blend and review renders go in build/rg35xxsp-model/;
the deployment asset goes in design/handhelds/models/rg35xxsp.glb. --render also draws
the poster and its thumbnail at the Pixel 2 poster's scale (8.807 px a
millimetre), taller for the open clamshell, with the SP's home
(res/readme/rg35xxsp/systems.png, the Pixel 2's README shot as the SP draws
it) on its screen, or RG35XXSP_SCREEN, and the music section's picture, its
Now Playing on the screen.
"""
import math
import sys
import os
from pathlib import Path
import bpy
from mathutils import Vector, Matrix

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/rg35xxsp-model'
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

def coated(m, weight=.6, rough=.12):
    p=m.node_tree.nodes.get('Principled BSDF')
    p.inputs['Coat Weight'].default_value=weight
    p.inputs['Coat Roughness'].default_value=rough
    return m
# The silver SP of the maker's pictures: a silver painted shell, a satin
# finish under a light clear coat; light grey keys with their letters
# moulded in them; the shoulders the keys' grey
shell = coated(material('Silver shell', os.environ.get('RG35XXSP_SHELL','b3b7bc'), .45, .36), .35)
plastic = coated(material('Light grey plastic keys', '989ca1', 0, .32), .6, .08)
well = coated(material('Silver wells', 'a9adb2', .45, .3), .4)
printed = material('Printed words', '8b8f94', 0, .5)
moulded = material('Moulded letters', '6c7075', 0, .45)
black = material('Port and socket interiors', '0b0c10', 0, .75)
steel = material('Steel port rims', 'b9bfc0', .9, .24)
glass = material('Black glass', '07080b', .05, .12)
light = material('Indicator lights', '2fd36a', 0, .4)
p = light.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value = (.05, .6, .15, 1)
p.inputs['Emission Strength'].default_value = 1.5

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
    # One cutter from many, so a grid of holes is one boolean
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

# The measures (rg35xxsp_measures.h's)
W=89.0               # the listing's width
TOP=80.2             # the lid's top edge, open flat (160.4 / 2)
BASE_D=17.8          # the base's thickness (the side views)
LID_D=8.4            # the lid's
FRONT=-BASE_D/2      # the base's face
BACK=BASE_D/2
LEDGE=4.0            # the base's top, behind the hinge
LID_LOW=6.0          # the lid's bottom edge, over the hinge
LID_FRONT=FRONT-LID_D  # open flat, the lid stands in front of the base's face (the side views)
# The SP as a hand holds it (the maker's photo of one held, from behind, the
# lid open): not measures, a pose.
# How far the lid stands open from the base: 135 degrees; the lid turns
# about the hinge's axis 180 less this toward the front.
LID_OPEN=135.0
# And the whole SP leant back about the left-right axis through its middle,
# the base's bottom toward the viewer: 50 degrees, so the glass faces the
# camera nearly square (leant back 5 degrees, the lid's 45 less this) and
# the base's face, at 50 degrees, still shows every key. The launcher's own
# drawing (src/device/rg35xxsp_model.c) stays open flat, for its keys.
HOLD=50.0

# The base: from its bottom edge to its top behind the hinge, its bottom
# corners r 3.5, its top ones r 1.5 (GUESS)
body=rounded('Base shell',W,TOP+LEDGE,BASE_D,(1.5,3.5),(0,0,(LEDGE-TOP)/2),shell,.8)
# The lid: from over the hinge to its top edge, its top corners r 3.0, its
# bottom ones r 1.5 (GUESS)
lid=rounded('Lid shell',W,TOP-LID_LOW,LID_D,(3.0,1.5),(0,(FRONT+LID_FRONT)/2,(TOP+LID_LOW)/2),shell,.8)
# The hinge across the front between them, as tall as the front view's band
# (z -6 to 6): a barrel along x under the lid's bottom edge. GUESS: its
# radius and depth, and the seams between the base's knuckles and the lid's
HINGE_Y,HINGE_Z,HINGE_R=FRONT-LID_D/2,0.2,5.6
cylinder('Hinge',HINGE_R,W-1.2,(0,HINGE_Y,HINGE_Z),shell,'X',.6)
for x in (-30.5,30.5):
    cylinder('Hinge seam',HINGE_R+.05,.35,(x,HINGE_Y,HINGE_Z),black,'X',0)

# The glass in the lid: 78.6 x 59.9 about (0, 44.0)
gw,gh,gx,gz=78.6,59.9,0.0,44.0
cut(lid,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,(1.0,1.0),(gx,LID_FRONT,gz),None))
rounded('Black glass',gw,gh,.5,(.95,.95),(gx,LID_FRONT+.3,gz),glass,.08)
# The lit screen, the profile's 70 x 52.5, centred in the glass. A separate
# named mesh, so site/pixel2.js can draw the launcher on it.
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh=70.0,52.5; sy=LID_FRONT+.04
screen=mesh('Screen',[(gx-sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz+sh/2),(gx-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co
# The lid's four screws' dots at the glass's corners, two over it and two
# at its lower corners, as the front view has them. GUESS: their size
dots=[cylinder('Lid dot',.9,.2,(x,LID_FRONT-.02,z),well,bevel=.05)
      for x,z in [(-41.0,77.5),(41.0,77.5),(-41.0,10.5),(41.0,10.5)]]
# The lid stands open at LID_OPEN: it, its glass, its screen and its dots
# turned about the hinge barrel's axis toward the front
bpy.context.view_layer.update()
TILT=Matrix.Translation((0,HINGE_Y,HINGE_Z))@Matrix.Rotation(math.radians(180-LID_OPEN),4,'X')@Matrix.Translation((0,-HINGE_Y,-HINGE_Z))
for ob in [lid,bpy.data.objects['Black glass'],screen]+dots:
    ob.matrix_world=TILT@ob.matrix_world

# The base's face: the d-pad's and A B X Y's round wells, 36.6 across, 0.5
# deep (GUESS: the depth)
DX,DZ=-20.7,-33.6
AX,AZ=21.2,-33.6
for x,z in [(DX,DZ),(AX,AZ)]:
    cut(body,cylinder('Well cutter',18.3,1.0,(x,FRONT,z),None,bevel=0))
    cylinder('Well floor',18.3,.1,(x,FRONT+.45,z),well,bevel=0)
WF=FRONT+.5   # the wells' floor

# The d-pad: centre (-20.7, -33.6), span 22.6, arms 8.2 wide
DPAD_HALF,DPAD_ARM=11.3,4.1
def crossmesh(name,half,arm,front,rear,mat,bevel=.35):
    pts=[(-arm,half),(arm,half),(arm,arm),(half,arm),(half,-arm),(arm,-arm),(arm,-half),(-arm,-half),(-arm,-arm),(-half,-arm),(-half,arm),(-arm,arm)]
    verts=[(DX+x,y,DZ+z) for y in [front,rear] for x,z in pts]
    n=len(pts); faces=[tuple(range(n)),tuple(reversed(range(n,2*n)))]
    for i in range(n): faces.append((i,(i+1)%n,(i+1)%n+n,i+n))
    ob=mesh(name,verts,faces,mat)
    consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active=ob; ob.select_set(True)
        mod=ob.modifiers.new('Rounded cross','BEVEL'); mod.width=bevel; mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob
cut(body,crossmesh('D-pad socket cutter',DPAD_HALF+.45,DPAD_ARM+.45,WF-1,WF+1.6,None))
crossmesh('D-pad socket',DPAD_HALF+.43,DPAD_ARM+.43,WF+1.2,WF+1.5,black,.2)
crossmesh('D-pad',DPAD_HALF,DPAD_ARM,WF-1.6,WF+1.3,plastic,.6)
cylinder('D-pad dish',3.0,.3,(DX,WF-1.65,DZ),well,bevel=.08)

# A B X Y about (21.2, -33.6), each 8.1 from it, 8.8 across
for label,x,z in [('A',AX+8.1,AZ),('B',AX,AZ-8.1),('X',AX,AZ+8.1),('Y',AX-8.1,AZ)]:
    cut(body,cylinder(label+' bore',4.4+.45,3,(x,WF,z),None,bevel=0))
    cylinder(label+' socket',4.4+.43,.3,(x,WF+1.4,z),black,bevel=.1)
    cylinder(label+' key',4.4,2.8,(x,WF-.3,z),plastic,bevel=.5)
    text(label+' marking',label,3.4,(x,WF-1.71,z),moulded)

# MENU, small and round in a ring, in the middle under the hinge; M on it
def ringed_key(name,x,z,r,ring,word=None,word_z=0,mark=None):
    cut(body,cylinder(name+' bore',r+ring,3,(x,FRONT,z),None,bevel=0))
    cylinder(name+' ring',r+ring,.6,(x,FRONT+.1,z),well,bevel=.2)
    cut(body,cylinder(name+' key bore',r+.3,4,(x,FRONT,z),None,bevel=0))
    cylinder(name+' socket',r+.28,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(name+' key',r,2.2,(x,FRONT-.25,z),plastic,bevel=.4)
    if mark: text(name+' marking',mark,r*1.1,(x,FRONT-1.36,z),moulded)
    if word: text(name+' word',word,1.5,(x,FRONT-.02,word_z),printed)
ringed_key('MENU',0.0,-16.0,2.8,1.0,mark='M')
# SELECT and START at the bottom, 7.8 either side of the middle, their
# words over them
for name,x in [('SELECT',-7.8),('START',7.8)]:
    ringed_key(name,x,-71.3,3.1,1.0,name,-62.3)

# The speaker's holes between the wells: four rows of four, 4.0 apart,
# about (0, -52.9)
holes=[cylinder('Speaker hole',.45,3,(4.0*(c-1.5),FRONT,-52.9+4.0*(1.5-r)),None,bevel=0) for r in range(4) for c in range(4)]
cut(body,joined('Speaker holes',holes))
cylinder('Speaker floor',9.0,.1,(0,FRONT+1.2,-52.9),black,bevel=0)
# The two indicator lights at the face's right edge, 2.4 long
for z in (-17.4,-22.4):
    rounded('Indicator light',2.4,.8,.3,.35,(42.8,FRONT-.05,z),light)

# Side keys stand on the base's sides, across its middle (GUESS: the side
# views put the volume key 9.4 from the face and POWER 7.1)
SIDE_Y=0.0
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
# Left: the volume key, 22.9 long about z -26.5, + at its top and - at its
# bottom
side_key('Volume key',22.9,5.0,-1,-26.5)
text('VOL+ mark','+',2.6,(-EDGE-.95,SIDE_Y,-20.8),moulded,(math.pi/2,0,-math.pi/2))
text('VOL- mark','-',2.6,(-EDGE-.95,SIDE_Y,-32.2),moulded,(math.pi/2,0,-math.pi/2))
# Right: POWER, a pill 11.4 long about z -34.6, and RESET under it, round,
# about z -48.2
side_key('POWER',11.4,6.0,1,-34.6)
cut(body,cylinder('RESET bore',2.5,3,(EDGE,SIDE_Y,-48.2),None,'X',0))
cylinder('RESET key',2.2,1.6,(EDGE-.2,SIDE_Y,-48.2),plastic,'X',.3)

# The shoulders on the base's top behind the lid, 7.8 wide: L1 and R1 at
# the edges (+-39.6), L2 and R2 inside them (+-27.5), standing up to z 7.6
# and down the back to z -2.0 (the back view). Their names on their tops.
# GUESS: how deep they are
for name,x in [('L1',-39.6),('L2',-27.5),('R2',27.5),('R1',39.6)]:
    rounded(name,7.8,9.6,7.6,1.4,(x,BACK-3.75,2.8),plastic,.5)
    text(name+' marking',name,2.0,(x,BACK-3.8,7.62),moulded,(0,0,math.pi))

# The hinge edge's ports between L2 and R2, facing up: USB-C at x -8.6 and
# mini HDMI at x 10.0 (the top view). GUESS: their depth across the top
def toppiece(name,w,h,depth,r,x,y,mat,z):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.08,depth/3))
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,y,z)
    return ob
PY=BACK-5.0
for name,x,w,h in [('USB-C',-8.6,8.9,3.2),('HDMI',10.0,11.0,3.4)]:
    cut(body,toppiece(name+' cutter',w,h,3,1.2,x,PY,None,LEDGE))
    toppiece(name+' interior',w-.1,h-.1,.1,1.1,x,PY,black,LEDGE-1.2)
    rim=toppiece(name+' rim',w+.5,h+.5,.22,1.45,x,PY,steel,LEDGE+.02)
    cut(rim,toppiece(name+' rim hole',w-.1,h-.1,1,1.1,x,PY,None,LEDGE))

# The bottom edge: the headphone jack at x -30, the TF1 and TF2 slots at
# x -14 and 13.6 (the bottom view). GUESS: their depth across the edge
BOT=-TOP
cut(body,cylinder('Jack cutout',1.8,3,(-30.0,0,BOT),None,'Z',0))
jack=cylinder('Jack rim',2.3,.18,(-30.0,0,BOT-.02),steel,'Z',.06)
cut(jack,cylinder('Jack rim hole',1.75,1,(-30.0,0,BOT),None,'Z',0))
cylinder('Jack interior',1.75,.1,(-30.0,0,BOT+1.3),black,'Z',0)
for name,x in [('TF1',-14.0),('TF2',13.6)]:
    cut(body,toppiece(name+' slot cutter',11.5,1.4,3,.6,x,0,None,BOT))
    toppiece(name+' slot interior',11.4,1.3,.1,.55,x,0,black,BOT+1.2)

# The back: the battery cover's seam and six screws (the back view). GUESS:
# the seam's width
cover=rounded('Battery cover seam',69.6,50.6,.12,2.0,(0,BACK+.02,-41.4),black)
rounded('Battery cover',69.0,50.0,.16,1.8,(0,BACK+.04,-41.4),shell)
for x,z in [(-38.5,-1.0),(38.5,-1.0),(-40.5,-13.0),(40.5,-13.0),(-40.5,-74.5),(40.5,-74.5)]:
    cylinder('Screw',1.1,.4,(x,BACK+.1,z),steel,bevel=.15)

# One shell from the base, the lid and the hinge, so they light as one
body=joined('Shell',[body,lid])
# The whole SP as held: everything turned HOLD degrees about the left-right
# axis, its top away from the viewer, its bottom toward
bpy.context.view_layer.update()
held=Matrix.Rotation(math.radians(-HOLD),4,'X')
for ob in objects:
    ob.matrix_world=held@ob.matrix_world

for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('RG35XXSP',None); scene.collection.objects.link(root)
for ob in objects: ob.parent=root
# The Pixel 2's studio, unchanged, so the posters match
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
camdata.type='ORTHO'; camdata.ortho_scale=175
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'rg35xxsp.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/rg35xxsp.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
root.scale=(1,1,1)
# What the model holds, across and up, for site/devices.json's size_mm
bpy.context.view_layer.update()
held=[ob.matrix_world@Vector(c) for ob in (body,screen) for c in ob.bound_box]
print('RG35XX SP extent mm: x %.1f, y %.1f, z %.1f'%tuple(max(c[i] for c in held)-min(c[i] for c in held) for i in range(3)))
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
            scene.render.resolution_x=400; scene.render.resolution_y=1100; camdata.ortho_scale=175
        elif name in ('top','bottom'):
            scene.render.resolution_x=1000; scene.render.resolution_y=500; camdata.ortho_scale=100
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=800; scene.render.resolution_y=1100; camdata.ortho_scale=175
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's scale: 8.807 px a millimetre. Held, its lid
    # open, the SP is 152 tall: POSTER_W x POSTER_H px
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    pw,ph=int(os.environ.get('POSTER_W','1040')),int(os.environ.get('POSTER_H','1500'))
    perspective(max(pw,ph)*109/960)
    scene.render.resolution_x=pw; scene.render.resolution_y=ph
    scene.render.film_transparent=True
    picture=os.environ.get('RG35XXSP_SCREEN', str(ROOT/'res/readme/rg35xxsp/systems.png'))
    nodes=display.node_tree.nodes; nodes.clear()
    image=nodes.new('ShaderNodeTexImage'); image.image=bpy.data.images.load(picture)
    emission=nodes.new('ShaderNodeEmission'); output=nodes.new('ShaderNodeOutputMaterial')
    display.node_tree.links.new(image.outputs['Color'],emission.inputs['Color'])
    display.node_tree.links.new(emission.outputs[0],output.inputs['Surface'])
    scene.render.filepath=str(OUT/'hero.png')
    bpy.ops.render.render(write_still=True)
    # The poster as WebP, a twentieth of a PNG's bytes: its alpha lossless,
    # its colours at quality 90. The thumbnail and the music picture stay PNG
    settings=scene.render.image_settings; was=(settings.file_format,settings.color_mode,settings.quality)
    settings.file_format='WEBP'; settings.color_mode='RGBA'; settings.quality=90
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/rg35xxsp-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/rg35xxsp-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/rg35xxsp/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/rg35xxsp/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/rg35xxsp-music.png'))
print('RG35XX SP asset:',ROOT/'design/handhelds/models/rg35xxsp.glb')
