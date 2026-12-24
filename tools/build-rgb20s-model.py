#!/usr/bin/env python3
"""Build the Powkiddy RGB20S in Blender, beside the R36S.

blender --background --python tools/build-rgb20s-model.py -- [--render]

Source dimensions: its listings (120 tall x 83 wide x 20.8 deep mm) and the
places src/device/rgb20s_measures.h gives the launcher's own drawing of it,
each with the published picture it comes from (a review's photo of its
front straight down, the maker's pictures of its back, its right side and
its top). The
pictures are reference only: nothing is traced from them, and no maker's
mark is on the model. This is a visual reconstruction, not CAD or a
printable part.

Every number below marked GUESS was not measured: read off a picture at an
angle, or picked to look right. A measured number replaces a GUESS here and
in rgb20s_measures.h.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/rgb20s-model/; the
deployment asset goes in design/handhelds/models/rgb20s.glb. --render also draws the
poster and its thumbnail in the Pixel 2 poster's pose and scale (8.807 px a
millimetre), with the RGB20S's home (res/readme/rgb20s/systems.png, the
Pixel 2's README shot as the RGB20S draws it) on its screen, or
RGB20S_SCREEN, and the music section's picture, its Now Playing on the
screen.
"""
import math
import sys
import os
from pathlib import Path
import bpy
from mathutils import Vector, Matrix

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import model_shoulders   # the R36S family's shoulder keys
OUT = ROOT / 'build/rgb20s-model'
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
# The black RGB20S of the maker's pictures: a black plastic shell, light
# grey keys and d-pad with their letters moulded in them, black sticks and
# shoulders. Plastic, so no metal: a satin finish under a light clear coat.
shell = coated(material('Black plastic shell', os.environ.get('RGB20S_SHELL','1c1d20'), 0, .42), .3)
# Light grey keys; the sticks' caps matte black on a black base; the
# shoulders a black a shade off the shell's
plastic = coated(material('Light grey plastic keys', '9c9ea2', 0, .3), .6, .08)
dark = coated(material('Black plastic shoulders and sticks', '17181b', 0, .3), .6, .08)
rubber = material('Stick caps', '121315', 0, .65)
base = material('Stick bases', '17181a', 0, .55)
printed = material('Printed words', 'a6a8ab', 0, .5)
moulded = material('Moulded letters', '66686c', 0, .45)
black = material('Port and socket interiors', '0b0c10', 0, .75)
silver = material('Steel port rims', 'b9bfc0', .9, .24)
glass = material('Black glass', '07080b', .05, .12)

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

# The measures, from the body's middle (rgb20s_measures.h's)
W,H=83.0,120.0
DEPTH=22.5           # the grip under the ridge (picture S; the listings 20.8)
FRONT=-DEPTH/2       # the face
THIN_BACK=FRONT+14.1 # the thin part's back, 14.1 deep (S)
GRIP_BACK=DEPTH/2    # the grip's back
STEP=4.4             # where the back leaves the grip for the thin part
LEDGE=STEP
STICK_OUT=4.5        # GUESS: the sticks' caps over the face

def prism_x(name,profile,mat,x0=-W/2-2,x1=W/2+2):
    """A prism along x from a (y, z) outline, counterclockwise seen from +x"""
    n=len(profile)
    v=[(x,y,z) for x in (x0,x1) for y,z in profile]
    f=[tuple(reversed(range(n))),tuple(range(n,2*n))]+[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]
    ob=mesh(name,v,f,mat); consistent(ob)
    return ob

def arc(cy,cz,r,a0,a1,n=8):
    return [(cy+r*math.cos(math.radians(a0+(a1-a0)*i/n)),cz+r*math.sin(math.radians(a0+(a1-a0)*i/n))) for i in range(n+1)]

# Its side (S, read row by row): the thin part 14.1 deep from the top edge,
# the grip 22.5 deep to the bottom edge, its corner there round (r 5), and
# between them the back curving in over 13.5 mm from 4.4 up, the R36S
# family's cove (tools/model_shoulders.py), under the shoulders. The body is
# that side, cut by the front's outline (its corners r 5.5 at the top and
# 6.5 at the bottom, photo F); the moulded edges round the rest
side=[(FRONT,H/2+1),(THIN_BACK,H/2+1)]
for u,_ in reversed(model_shoulders.COVE):
    side.append((model_shoulders.back(u,GRIP_BACK,THIN_BACK),STEP+u))
side+=arc(GRIP_BACK-5.0,-H/2+5.0,5.0,0,-90,6)
side+=[(FRONT,-H/2)]
side.reverse()   # counterclockwise seen from +x: y right, z up
body=prism_x('Plastic shell',side,shell)
front_cut=rounded('Front outline',W,H,60,(5.5,6.5),(0,FRONT+15,0),None)
bpy.context.view_layer.objects.active=body
mod=body.modifiers.new('Front outline','BOOLEAN'); mod.operation='INTERSECT'; mod.solver='EXACT'; mod.object=front_cut
bpy.ops.object.modifier_apply(modifier=mod.name)
objects.remove(front_cut); bpy.data.objects.remove(front_cut,do_unlink=True)
bpy.context.view_layer.objects.active=body; body.select_set(True)
mod=body.modifiers.new('Moulded edges','BEVEL'); mod.width=.6; mod.segments=3
mod.limit_method='ANGLE'; mod.angle_limit=math.radians(40)
bpy.ops.object.modifier_apply(modifier=mod.name); body.select_set(False)

# The glass from near the top edge: 79.1 x 61.1 about (0, 27.0)
gw,gh,gx,gz=79.1,61.1,0.0,27.0
cut(body,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,(1.5,1.5),(gx,FRONT,gz),None))
rounded('Black glass',gw,gh,.5,(1.45,1.45),(gx,FRONT+.3,gz),glass,.08)
# The lit screen, 3.5 in at 4:3, centred in the glass. A separate named mesh,
# so site/pixel2.js can draw the launcher on it.
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh=70.0,52.5; sy=FRONT+.04
screen=mesh('Screen',[(gx-sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz+sh/2),(gx-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad low on the left: centre (-26.3, -44.5), span 22.4, arms 7.2 wide
dx,dz=-26.3,-44.5
DPAD_HALF,DPAD_ARM=11.2,3.6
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
cut(body,crossmesh('D-pad socket cutter',DPAD_HALF+.45,DPAD_ARM+.45,FRONT-1,FRONT+1.6,None))
crossmesh('D-pad socket',DPAD_HALF+.43,DPAD_ARM+.43,FRONT+1.2,FRONT+1.5,black,.2)
crossmesh('D-pad',DPAD_HALF,DPAD_ARM,FRONT-1.4,FRONT+1.3,plastic,.6)
cylinder('D-pad pivot',2.2,.3,(dx,FRONT-1.45,dz),plastic,bevel=.08)
for i in range(4):
    a=i*math.pi/2; pts=[(-1.2,6.8),(1.2,6.8),(0,8.6)]
    verts=[(dx+x*math.cos(a)-z*math.sin(a),FRONT-1.42,dz+x*math.sin(a)+z*math.cos(a)) for x,z in pts]
    mesh('D-pad arrow %d'%i,verts,[(0,1,2)],moulded)

# A B X Y low on the right, 6.9 across, at photo F's places
for label,x,z in [('A',34.2,-44.8),('B',26.1,-52.9),('X',26.2,-36.4),('Y',17.9,-44.7)]:
    cut(body,cylinder(label+' bore',3.45+.45,3,(x,FRONT,z),None,bevel=0))
    cylinder(label+' socket',3.45+.43,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(label+' key',3.45,2.8,(x,FRONT-.15,z),plastic,bevel=.5)
    text(label+' marking',label,3.2,(x,FRONT-1.56,z),moulded)

# SELECT and START, round keys 7.2 across, their words printed over them
for name,x in [('SELECT',-7.5),('START',7.5)]:
    z=-32.3
    cut(body,cylinder(name+' bore',3.6+.4,3,(x,FRONT,z),None,bevel=0))
    cylinder(name+' socket',3.6+.38,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(name+' key',3.6,2.4,(x,FRONT+.05,z),plastic,bevel=.45)
    text(name+' word',name,1.6,(x,FRONT-.02,z+5.0),printed)
# FN under them, 10.3 x 5.2, a crescent (the maker's combination function
# key): its top edge straight, a half ellipse under it; its word on it
fz=-41.8
def crescent(name,w,h,front,rear,mat,bevel=.3,n=24):
    pts=[(w/2*math.cos(math.pi*i/n),h/2-h*math.sin(math.pi*i/n)) for i in range(n+1)]
    verts=[(x,y,fz+z) for y in (front,rear) for x,z in pts]
    m=len(pts); faces=[tuple(range(m)),tuple(reversed(range(m,2*m)))]
    for i in range(m): faces.append((i,(i+1)%m,(i+1)%m+m,i+m))
    ob=mesh(name,verts,faces,mat); consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active=ob; ob.select_set(True)
        mod=ob.modifiers.new('Rounded crescent','BEVEL'); mod.width=bevel; mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob
cut(body,crescent('FN bore',10.3+.8,5.2+.8,FRONT-1,FRONT+1.6,None,0))
crescent('FN socket',10.3+.76,5.2+.76,FRONT+1.2,FRONT+1.5,black,.1)
crescent('FN key',10.3,5.2,FRONT-1.15,FRONT+1.3,plastic,.45)
text('FN marking','FN',1.9,(0,FRONT-1.17,fz+.6),moulded)

# The speaker's slots between the sticks (photo F): two columns of three,
# 5.0 either side of the middle, rows 3.4 apart from z -14.5; the top and
# bottom slots 6.8 long, the middle ones 4.8 and flush with their inner
# ends; each 1.0 tall. Recessed, a dark floor under them.
slots=[]
for side in (-1,1):
    for row in range(3):
        z=-14.5-row*3.4
        w=6.8 if row!=1 else 4.8
        x=side*(5.0 if row!=1 else 5.0-(6.8-4.8)/2)
        slots.append(rounded('Grille slot',w,1.0,3,.49,(x,FRONT,z),None))
cut(body,joined('Grille cutter',slots))
rounded('Grille floor',20.0,8.6,.1,.6,(0,FRONT+1.2,-17.9),black)

# The sticks under the glass, either side: a black base 15.4 across, and on
# it a stick as the R36S's are (tools/build-r36s-model.py): a low collar,
# and on its shaft a cap with a raised rim and a dished top.
# GUESS: the collar's height, the cap's size and the dish.
def switch_stick(name,x,z,well_r,cap_r,out,cap_mat,collar_mat):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+.2,z))
    collar=bpy.context.object; collar.name=name+' stick collar'
    collar.scale=(well_r,out*.4,well_r)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for poly in collar.data.polygons: poly.use_smooth=True
    collar.data.materials.append(collar_mat); objects.append(collar); collar.select_set(False)
    cylinder(name+' stick shaft',cap_r*.4,out,(x,FRONT-out/2,z),dark,bevel=0)
    cap=cylinder(name+' stick cap',cap_r,1.4,(x,FRONT-out+.7,z),cap_mat,bevel=.45)
    # The dish: a sphere's cap 0.5 deep
    dish_r,deep=cap_r-1.3,.5
    big=dish_r**2/(2*deep)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64,ring_count=32,radius=big,location=(x,FRONT-out-big+deep,z))
    cutter=bpy.context.object; objects.append(cutter); cutter.select_set(False)
    cut(cap,cutter)
    bpy.ops.mesh.primitive_torus_add(major_radius=cap_r-.5,minor_radius=.45,major_segments=64,minor_segments=12,
                                     location=(x,FRONT-out,z),rotation=(math.pi/2,0,0))
    rim=bpy.context.object; rim.name=name+' cap rim'
    for poly in rim.data.polygons: poly.use_smooth=True
    rim.data.materials.append(cap_mat); objects.append(rim); rim.select_set(False)
for side in (-1,1):
    x,z=side*25.5,-20.7
    cut(body,cylinder('Stick well',7.7+.3,3,(x,FRONT,z),None,bevel=0))
    cylinder('Stick base',7.7,.4,(x,FRONT+.6,z),base,bevel=.1)
    switch_stick(('Left','Right')[side>0],x,z,7.2,6.0,STICK_OUT,rubber,dark)

# Side keys stand on the thin part's sides, across its middle
SIDE_Y=(FRONT+THIN_BACK)/2
def sidepiece(name,w,h,depth,r,side,y,z,mat,surface):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.12,depth/3))
    ob.rotation_euler=(0,0,side*math.pi/2)
    ob.location=(side*surface,y,z)
    return ob
EDGE=W/2
def side_key(name,length,width,side,z,mat=dark):
    cut(body,sidepiece(name+' bore',width+.6,length+.6,3,min(width,length)/2+.3,side,SIDE_Y,z,None,EDGE))
    sidepiece(name+' socket',width+.55,length+.55,.2,min(width,length)/2+.27,side,SIDE_Y,z,black,EDGE-1.2)
    sidepiece(name,width,length,1.8,min(width,length)/2,side,SIDE_Y,z,mat,EDGE-.1)
def side_slot(name,length,side,z):
    # A microSD slot, its slit across the side. GUESS: 1.4 wide.
    cut(body,sidepiece(name+' cutter',1.4,length,3,.6,side,SIDE_Y,z,None,EDGE))
    sidepiece(name+' interior',1.3,length-.1,.1,.55,side,SIDE_Y,z,black,EDGE-1.2)
# Left (picture B): POWER, a pill 8.0 long 21.1 under the top edge, the
# reset key under it, 5.7 long, 31.6 under it, and the TF2-GAME slot, 50.3
# to 61.0 under it
side_key('POWER',8.0,2.9,-1,38.9)
side_key('Reset key',5.7,2.9,-1,28.4)
side_slot('TF2 slot',10.7,-1,4.35)
text('TF2 word','TF2-GAME',1.3,(-EDGE-.02,SIDE_Y,-8.0),printed,(math.pi/2,-math.pi/2,-math.pi/2))
# Right: the volume rocker, 17.2 long 23.7 under the top edge, VOL+ its top
# end; the TF1-OS slot, 48.3 to 59.1 under it; and the Wi-Fi switch, a
# slider 12.5 long, 79.1 to 91.6 under it, drawn at OFF
side_key('Volume rocker',17.2,2.9,1,36.3)
side_slot('TF1 slot',10.8,1,6.3)
text('TF1 word','TF1-OS',1.3,(EDGE+.02,SIDE_Y,16.5),printed,(math.pi/2,math.pi/2,math.pi/2))
cut(body,sidepiece('Switch slot cutter',2.2,12.5,3,1.0,1,SIDE_Y,-25.35,None,EDGE))
sidepiece('Switch slot interior',2.1,12.4,.1,.95,1,SIDE_Y,-25.35,black,EDGE-1.2)
sidepiece('Switch knob',1.8,4.5,1.6,.8,1,SIDE_Y,-25.35-3.6,dark,EDGE-.3)

# The shoulders: the R36S family's caps (tools/model_shoulders.py), four
# side by side over the step: L1 and R1 14.6 wide about +-31.6, L2 and R2
# 14.7 about +-13.4 (picture T). Dark on every colour of case. Their names
# moulded in their backs, over the crest.
def shoulder(name,x,w):
    ob=prism_x(name,model_shoulders.outline(GRIP_BACK,THIN_BACK,STEP),dark,x-w/2,x+w/2)
    # Its back is a shield: flat at the top end, round at the foot (a half
    # circle as wide as the key), so cut by that outline laid on the back
    (fy,fz),lean,length=model_shoulders.face(GRIP_BACK,THIN_BACK,STEP)
    cap=rounded(name+' plan',w,length+2,40,(1.0,w/2-.01),(0,0,0),None)
    cap.rotation_euler=(lean,0,0); cap.location=(x,fy,fz)
    bpy.context.view_layer.objects.active=cap; cap.select_set(True)
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True); cap.select_set(False)
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Plan','BOOLEAN'); mod.operation='INTERSECT'; mod.solver='EXACT'; mod.object=cap
    bpy.ops.object.modifier_apply(modifier=mod.name)
    objects.remove(cap); bpy.data.objects.remove(cap,do_unlink=True)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    mod=ob.modifiers.new('Rounded cap','BEVEL'); mod.width=1.0; mod.segments=4
    mod.limit_method='ANGLE'; mod.angle_limit=math.radians(35)
    bpy.ops.object.modifier_apply(modifier=mod.name)
    for poly in ob.data.polygons: poly.use_smooth=True
    ob.select_set(False)
    return ob
for prefix,side in [('L',-1),('R',1)]:
    for n,x,w in [('1',31.6,14.6),('2',13.4,14.7)]:
        name=prefix+n
        shoulder(name,side*x,w)
        my,lean=model_shoulders.surface(4.5,GRIP_BACK,THIN_BACK)
        text(name+' marking',name,2.0,(side*x,my+.15,STEP+4.5),moulded,(math.pi/2-lean,0,math.pi))

# The back: screws near its corners and on the grip (picture B, a review's
# photo of it held). GUESS: their places.
for x,y,z in [(-37.0,THIN_BACK,55.0),(37.0,THIN_BACK,55.0),(-37.0,THIN_BACK,24.0),(37.0,THIN_BACK,24.0),
              (-37.0,GRIP_BACK,-50.0),(37.0,GRIP_BACK,-50.0)]:
    cylinder('Screw',1.1,.4,(x,y+.1,z),silver,bevel=.15)

# Bottom edge: DC (USB-C), the jack, OTG (USB-C), across the thin part.
# GUESS: DC and OTG at +-11.5 about the jack, as the R36S's.
def bottompiece(name,w,h,depth,r,x,y,mat,z=-H/2):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.08,depth/3))
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,y,z)
    return ob
BY=FRONT+6.5
for name,x in [('DC',-11.5),('OTG',11.5)]:
    cut(body,bottompiece(name+' cutter',8.9,3.2,3,1.5,x,BY,None))
    usb=bottompiece(name+' rim',9.4,3.7,.22,1.75,x,BY,silver)
    cut(usb,bottompiece(name+' rim hole',8.8,3.1,1,1.45,x,BY,None))
    bottompiece(name+' interior',8.75,3.05,.1,1.45,x,BY,black,z=-H/2+1.2)
    bottompiece(name+' tongue',6.4,.7,.2,.2,x,BY,plastic,z=-H/2+.5)
    text(name+' word',name,1.4,(x,FRONT+.2,-H/2-.02),printed,(0,0,0))
cut(body,cylinder('Jack cutout',1.8,3,(0,BY,-H/2),None,'Z',0))
jack=cylinder('Jack rim',2.3,.18,(0,BY,-H/2-.02),silver,'Z',.06)
cut(jack,cylinder('Jack rim hole',1.75,1,(0,BY,-H/2),None,'Z',0))
cylinder('Jack interior',1.75,.1,(0,BY,-H/2+1.3),black,'Z',0)

for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('RGB20S',None); scene.collection.objects.link(root)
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
camdata.type='ORTHO'; camdata.ortho_scale=135
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'rgb20s.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/rgb20s.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
            scene.render.resolution_x=400; scene.render.resolution_y=1100; camdata.ortho_scale=135.2
        elif name in ('top','bottom'):
            scene.render.resolution_x=1000; scene.render.resolution_y=500; camdata.ortho_scale=95
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=800; scene.render.resolution_y=1100; camdata.ortho_scale=135.2
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 8.807 px a millimetre, so 1200 px
    # is 136.3 mm, room for the RGB20S's 120
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1200*109/960)
    scene.render.resolution_x=880; scene.render.resolution_y=1200
    scene.render.film_transparent=True
    picture=os.environ.get('RGB20S_SCREEN', str(ROOT/'res/readme/rgb20s/systems.png'))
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
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/rgb20s-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/rgb20s-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/rgb20s/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/rgb20s/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/rgb20s-music.png'))
print('RGB20S asset:',ROOT/'design/handhelds/models/rgb20s.glb')
