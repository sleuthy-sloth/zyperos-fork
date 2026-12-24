#!/usr/bin/env python3
"""Build the R36H in Blender, beside the R36S.

blender --background --python tools/build-r36h-model.py -- [--render]

Source dimensions: src/device/r36h_measures.h, the places of the launcher's
own drawing of it, from an inch tape and straight photos of a tester's unit
(board HL-R36H-V21); this file reads them from there. What only the model
needs (the edges' shape, how far the keys stand out, the battery cover) is
below, from the same photos: the side at 13.4 px a millimetre, the back at
8.83, the front at 9.8. The photos are reference only: nothing is traced from
them, and no maker's mark is on the model. This is a visual reconstruction,
not CAD or a printable part.

Every number below marked GUESS was not measured: picked to look right. A
measured number replaces a GUESS here and in r36h_measures.h.

Its colour is that unit's green. The unit's shell is clear and the model's is
solid: what shows through the plastic is not modelled.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/r36h-model/; the
deployment asset goes in design/handhelds/models/r36h.glb. --render also draws the
poster and its thumbnail in the Pixel 2 poster's pose and scale (8.807 px a
millimetre), with the R36H's home (res/readme/r36h/systems.png)
on its screen, or R36H_SCREEN, and the music section's picture, its Now
Playing on the screen.
"""
import math
import re
import sys
import os
from pathlib import Path
import bpy
import numpy as np
from mathutils import Vector, Matrix
from mathutils.geometry import delaunay_2d_cdt

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/r36h-model'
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
# The tester's green one: a green plastic shell, black keys and sticks, light
# grey rubber pads on its back. Plastic, so no metal: a satin finish under a
# light clear coat.
shell = coated(material('Green plastic shell', os.environ.get('R36H_SHELL','00694f'), 0, .4), .35)
plastic = coated(material('Black plastic keys', os.environ.get('R36H_KEYS','1c1d20'), 0, .36), .4, .15)
rubber = material('Stick caps', '191a1c', 0, .62)
sunk = material('Sunk marks', '07080a', 0, .6)
pads = material('Grip pads', 'c3c6cb', 0, .62)
moulded = material('Moulded words', '004f3b', 0, .5)
stripe = material('Cover stripes', '00533e', 0, .45)
marks = {'A': material('A letter','d8362f',0,.45), 'B': material('B letter','f0c020',0,.45),
         'X': material('X letter','2f7fd6',0,.45), 'Y': material('Y letter','7cc42f',0,.45)}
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

def polished(ob,degrees=32):
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(degrees)); ob.select_set(False)

# The measures (src/device/r36h_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define R36H_(\w+)\s+(-?[\d.]+)f',
                                    (ROOT/'src/device/r36h_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FRONT=-M['DEPTH']/2     # the face; a depth below is behind it
TOP,LOW=H/2,-H/2
GLASS_R=2.0
DPAD_Z,LEFT_STICK_Z=M['ROW_LO_Z'],M['ROW_HI_Z']
FACE_Z,RIGHT_STICK_Z=M['ROW_HI_Z'],M['ROW_LO_Z']
STICK_OUT=2.6           # the side photo: 1.4 past A B X Y's caps' own height
# The middle band of its three, 2.6 to 12.0 behind the face: the keys of the
# top edge and the ports are on its middle
BAND0,BAND1=2.6,12.0
KEYS_Y=PORTS_Y=FRONT+(BAND0+BAND1)/2

# The body: the face's edge slopes back 1.5 over 2.4, the band stands .6 out
# of the shell in front of it and behind it, and the back's edge is 3.6 round
# (the side photo)
R=M['CORNER']
def ring(y,i): return (FRONT+y,W-2*i,H-2*i,R-i)
rings=[ring(0,2.3),ring(.25,1.8),ring(.8,1.35),ring(2.3,.65),ring(2.5,.55),ring(BAND0,.15),ring(BAND0+.15,0),
       ring(BAND1-.15,0),ring(BAND1,.15),ring(BAND1+.1,.6)]
back_round=3.6; full=M['DEPTH']
for a in np.radians(np.linspace(0,90,9)):
    rings.append(ring(full-back_round+back_round*math.sin(a),.6+back_round*(1-math.cos(a))))
body=profile('Plastic shell',rings,shell)
# Its outline, the right half from the top's middle to the bottom's
o=outline(W,H,R,16)
half=[(0,TOP)]+o[16::-1]+o[:50:-1]+[(0,LOW)]

# A path along the outline, for what wraps round a corner: a point at arc
# length s from the top's middle, going round the right side, and the way in
run=np.concatenate([[0],np.cumsum(np.linalg.norm(np.diff(np.array(half),axis=0),axis=1))])
def on_rim(s,side=1):
    h=np.array(half); at=lambda q: np.array([np.interp(q,run,h[:,0]),np.interp(q,run,h[:,1])])
    p,a,b=at(s),at(s-.6),at(s+.6)
    t=(b-a)/np.linalg.norm(b-a); q=np.array([t[1],-t[0]])   # in
    return np.array([side*p[0],p[1]]),np.array([side*q[0],q[1]])
def sweep(name,section,mat,s0,s1,side=1,n=30,bevel=.5):
    """A bar round a corner: section(s) its loop of (out of the edge, depth)"""
    verts=[]
    for s in np.linspace(s0,s1,n+1):
        p,q=on_rim(s,side)
        for out,y in section(s): verts.append((p[0]-q[0]*out,FRONT+y,p[1]-q[1]*out))
    m=len(verts)//(n+1)
    faces=[tuple(range(m)),tuple(reversed(range(n*m,n*m+m)))]
    for k in range(n):
        for j in range(m):
            a=k*m+j; b=k*m+(j+1)%m; faces.append((a,b,b+m,a+m))
    ob=mesh(name,verts,faces,mat); consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active=ob; ob.select_set(True)
        mod=ob.modifiers.new('Rounded','BEVEL'); mod.width=bevel; mod.segments=3
        mod.limit_method='ANGLE'; mod.angle_limit=math.radians(40)
        bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob

# What is on the edges: a flat piece lying on the top or the bottom one
def edgepiece(name,w,h,depth,r,x,y,mat,z):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.3,depth/3) if mat else 0)
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,y,z)
    return ob

# L1 and R1 wrap round the top corners, on the band; L2 and R2 beside them on
# the flat, 1.7 out at their inner end and falling to the corner (the front
# photo). GUESS: how far in the keys go.
S0=M['L1_X']-M['L1_R']
S1=W/2-R+math.pi/2*R+(TOP-R-29.2)       # down the side to 29.2 over the middle (the side photo)
IN=3.2; K0,K1=BAND0+.1,BAND1-.1
for prefix,side in [('L',-1),('R',1)]:
    cut(body,sweep('Shoulder pocket',lambda s:[(4,K0-.2),(4,K1+.2),(-IN-.3,K1+.2),(-IN-.3,K0-.2)],None,S0-.3,S1+.3,side,n=60,bevel=0))
    ob=sweep(prefix+'1',lambda s:[(.55,K0),(.55,K1),(-IN,K1),(-IN,K0)],plastic,S0,S1,side,n=44); polished(ob)
    a,b=side*(M['L2_X']-M['L2_R']),side*(M['L2_X']+M['L2_R'])
    cut(body,edgepiece(prefix+'2 pocket',abs(b-a)+.5,K1-K0+.4,8,.4,(a+b)/2,KEYS_Y,None,TOP))
    verts=[(x,FRONT+y,z) for y in (K0,K1) for x,z in [(a,TOP-4),(a,TOP+1.7),(a+(b-a)*.12,TOP+1.75),(b,TOP+.75),(b,TOP-4)]]
    faces=[(0,1,2,3,4),(9,8,7,6,5)]+[(i,i+5,(i+1)%5+5,(i+1)%5) for i in range(5)]
    ob=mesh(prefix+'2',verts,faces,plastic); consistent(ob)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    mod=ob.modifiers.new('Rounded','BEVEL'); mod.width=.4; mod.segments=3; mod.limit_method='ANGLE'; mod.angle_limit=math.radians(40)
    bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False); polished(ob)
    # Their names sunk in their tops, laid on them
    for n,x0 in [('1',66.2),('2',M['L2_X']+.4)]:
        ob=text(prefix+n+' marking',prefix+n,4.6,(0,0,0),sunk,(0,0,0))
        for v in ob.data.vertices:
            x=side*x0+v.co.x; out=abs(x)-(W/2-R)
            if n=='1': z=TOP+.55 if out<0 else TOP-R+math.sqrt((R+.55)**2-out**2)
            else: z=TOP+1.75-max(0,((abs(x)-M['L2_X']+M['L2_R'])/(2*M['L2_R'])-.12)/.88)
            v.co=(x,KEYS_Y+v.co.y,z+.03)

KEYS=[('POWER',M['POWER_X'],M['POWER_R']),('Reset key',M['RESET_X'],M['RESET_R']),
      ('VOL-',M['VOLDN_X'],M['VOL_R']),('VOL+',M['VOLUP_X'],M['VOL_R'])]
KEY_BEDS=[(KEYS[0][1]-KEYS[0][2],KEYS[1][1]+KEYS[1][2]),(KEYS[2][1]-KEYS[2][2],KEYS[3][1]+KEYS[3][2])]
VOL_MARKS=(M['VOLDN_X'],M['VOLUP_X'])

# SELECT and START: a wide top edge and sides that lean in under it, 6.0
# across at half height, and the words moulded beside them (the front photo)
def trapeze(name,x,z,grow,y0,y1,mat,bevel):
    w,h=M['SELSTART_W']/2+grow,M['SELSTART_H']/2+grow
    pts=[(-w-.5,h),(w+.5,h),(w-.5,-h),(-w+.5,-h)]
    verts=[(x+a,y,z+b) for y in (y0,y1) for a,b in pts]
    ob=mesh(name,verts,[(0,1,2,3),(7,6,5,4)]+[(i,i+4,(i+1)%4+4,(i+1)%4) for i in range(4)],mat); consistent(ob)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    mod=ob.modifiers.new('Rounded','BEVEL'); mod.width=bevel; mod.segments=3
    bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob
for name,side in [('SELECT',-1),('START',1)]:
    x,z=side*M['SELSTART_X'],M['SELSTART_Z']
    cut(body,trapeze(name+' bore',x,z,.35,FRONT-1,FRONT+1.6,None,.3))
    trapeze(name+' socket',x,z,.33,FRONT+1.2,FRONT+1.5,black,.1)
    trapeze(name+' key',x,z,0,FRONT-1.1,FRONT+1.25,plastic,.45)
    text(name+' word',name,2.5,(side*57.7,FRONT-.01,z),moulded)

# The glass, and the lit screen in its middle. The screen is a separate named
# mesh, so site/pixel2.js can draw the launcher on it.
gw,gh,gz=M['GLASS_W'],M['GLASS_H'],M['GLASS_Z']
cut(body,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,GLASS_R+.05,(0,FRONT,gz),None))
rounded('Black glass',gw,gh,.5,GLASS_R,(0,FRONT+.3,gz),glass,.08)
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh=M['SCREEN_W'],M['SCREEN_H']; sy=FRONT+.04
screen=mesh('Screen',[(-sw/2,sy,gz-sh/2),(sw/2,sy,gz-sh/2),(sw/2,sy,gz+sh/2),(-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad, a dish in its middle and an arrow sunk in each arm. GUESS: how
# far it stands out, 2.0
dx,dz=-M['KEYS_X'],DPAD_Z
DPAD_HALF,DPAD_ARM=M['DPAD_R'],M['DPAD_ARM']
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
pad=crossmesh('D-pad',DPAD_HALF,DPAD_ARM,FRONT-2.0,FRONT+1.3,plastic,.6)
bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=6.0,location=(dx,FRONT-2.0-6.0+.55,dz))
dish=bpy.context.object; objects.append(dish); dish.select_set(False); cut(pad,dish)
for i in range(4):
    a=i*math.pi/2; tri=[(-1.35,DPAD_HALF-4.3),(1.35,DPAD_HALF-4.3),(0,DPAD_HALF-2.0)]
    ring=[(dx+x*math.cos(a)-z*math.sin(a),dz+x*math.sin(a)+z*math.cos(a)) for x,z in tri]
    verts=[(x,y,z) for y in (FRONT-2.5,FRONT-1.7) for x,z in ring]
    arrow=mesh('D-pad arrow cutter',verts,[(0,1,2),(5,4,3),(0,3,4,1),(1,4,5,2),(2,5,3,0)],None)
    consistent(arrow); cut(pad,arrow)
    mesh('D-pad arrow %d'%i,[(x,FRONT-1.72,z) for x,z in ring],[(0,1,2)],sunk)
polished(pad,40)

# A B X Y about their middle, A right, B bottom, X top, Y left, each letter
# in a colour of its own
kx,kz,kd,kr=M['KEYS_X'],FACE_Z,M['FACE_D'],M['FACE_R']
for label,x,z in [('A',kx+kd,kz),('B',kx,kz-kd),('X',kx,kz+kd),('Y',kx-kd,kz)]:
    cut(body,cylinder(label+' bore',kr+.4,3,(x,FRONT,z),None,bevel=0))
    cylinder(label+' socket',kr+.38,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(label+' key',kr,3.3,(x,FRONT-.4,z),plastic,bevel=.6)
    text(label+' marking',label,4.4,(x,FRONT-2.06,z),marks[label])

# The sticks: a well with a lip round it, a low dome in it, and a cap with a
# raised rim, four nicks in the rim and a flat dished top. GUESS: how far the
# cap stands out, the well's depth, the dome and the dish.
def stick(name,x,z,well,cap_r,out):
    cut(body,cylinder('Stick well',well-1.0,3.4,(x,FRONT,z),None,bevel=0))
    bpy.ops.mesh.primitive_torus_add(major_radius=well-.75,minor_radius=.42,major_segments=72,minor_segments=12,
                                     location=(x,FRONT+.12,z),rotation=(math.pi/2,0,0))
    lip=bpy.context.object; lip.name=name+' well lip'
    for poly in lip.data.polygons: poly.use_smooth=True
    lip.data.materials.append(shell); objects.append(lip); lip.select_set(False)
    cylinder(name+' stick base',well-1.02,.3,(x,FRONT+1.5,z),black,bevel=.05)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+.9,z))
    dome=bpy.context.object; dome.name=name+' stick dome'
    dome.scale=(well-2.4,out*.62,well-2.4)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for poly in dome.data.polygons: poly.use_smooth=True
    dome.data.materials.append(plastic); objects.append(dome); dome.select_set(False)
    cylinder(name+' stick shaft',cap_r*.45,out,(x,FRONT-out/2,z),plastic,bevel=0)
    cap=cylinder(name+' stick cap',cap_r,1.7,(x,FRONT-out+.85,z),rubber,bevel=.5)
    dish_r,deep=cap_r-1.2,.45
    big=dish_r**2/(2*deep)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64,ring_count=32,radius=big,location=(x,FRONT-out-big+deep,z))
    cutter=bpy.context.object; objects.append(cutter); cutter.select_set(False)
    cut(cap,cutter)
    nicks=[]
    for a in range(4):
        q=a*math.pi/2
        ob=rounded('Nick',.45,1.5,1.0,.1,(0,0,0),None); ob.rotation_euler=(0,-q,0)
        ob.location=(x+math.sin(-q)*(cap_r-.55),FRONT-out,z+math.cos(q)*(cap_r-.55)); nicks.append(ob)
    cut(cap,joined('Nick cutter',nicks)); polished(cap,35)
for name,x,z in [('Left',-M['KEYS_X'],LEFT_STICK_Z),('Right',M['KEYS_X'],RIGHT_STICK_Z)]:
    stick(name,x,z,M['STICK_WELL'],M['STICK_CAP'],STICK_OUT)

# The top edge's keys, each pair in a shallow bed of its own, their marks
# sunk in the caps
D=M['PILL_D']; RISE=M['PILL_RISE']
for a,b in KEY_BEDS:
    tall=D+1.7
    cut(body,edgepiece('Key bed',b-a+1.9,tall,.7,tall/2-.01,(a+b)/2,KEYS_Y,None,TOP))
for name,x,r in KEYS:
    h=min(D,2*r)
    cut(body,edgepiece(name+' bore',2*r+.4,h+.4,3,h/2+.19,x,KEYS_Y,None,TOP))
    edgepiece(name+' socket',2*r+.38,h+.38,.2,h/2+.17,x,KEYS_Y,black,TOP-1.3)
    edgepiece(name,2*r,h,1.3+RISE,h/2-.01,x,KEYS_Y,plastic,TOP+(RISE-1.3)/2)
mz=TOP+RISE+.02
def bar(name,x,w,h): mesh(name,[(x-w/2,KEYS_Y-h/2,mz),(x+w/2,KEYS_Y-h/2,mz),(x+w/2,KEYS_Y+h/2,mz),(x-w/2,KEYS_Y+h/2,mz)],[(0,1,2,3)],sunk)
bar('VOL- mark',VOL_MARKS[0],1.7,.35); bar('VOL+ mark',VOL_MARKS[1],1.7,.35); bar('VOL+ upright',VOL_MARKS[1],.35,1.7)

# The bottom edge's ports, each in a shallow recess, their words moulded
# under them
for name,x in [('OTG',M['OTG_X']),('DC',M['DC_X'])]:
    w,h=M['USBC_W'],M['USBC_H']
    cut(body,edgepiece(name+' recess',w+1.5,h+1.5,.5,h/2+.7,x,PORTS_Y,None,LOW))
    cut(body,edgepiece(name+' cutter',w-.1,h,3.4,h/2-.05,x,PORTS_Y,None,LOW))
    rim=edgepiece(name+' rim',w,h,.22,h/2-.02,x,PORTS_Y,silver,LOW+.2)
    cut(rim,edgepiece(name+' rim hole',w-.7,h-.7,1,h/2-.36,x,PORTS_Y,None,LOW))
    edgepiece(name+' interior',w-.6,h-.6,.1,h/2-.33,x,PORTS_Y,black,LOW+1.4)
    edgepiece(name+' tongue',w-3.0,.6,.2,.2,x,PORTS_Y,silver,LOW+.8)
for name,x in [('TF1',M['TF1_X']),('TF2',M['TF2_X'])]:
    cut(body,edgepiece(name+' cutter',M['TF_W'],M['TF_H'],3,.5,x,PORTS_Y,None,LOW))
    edgepiece(name+' interior',M['TF_W']-.1,M['TF_H']-.1,.1,.45,x,PORTS_Y,black,LOW+1.2)
r=M['JACK_D']/2
cut(body,cylinder('Jack cutout',r,3,(M['JACK_X'],PORTS_Y,LOW),None,'Z',0))
jack=cylinder('Jack rim',r-.02,.5,(M['JACK_X'],PORTS_Y,LOW+.27),black,'Z',.06)
cut(jack,cylinder('Jack rim hole',1.75,1,(M['JACK_X'],PORTS_Y,LOW),None,'Z',0))
cylinder('Jack interior',1.75,.1,(M['JACK_X'],PORTS_Y,LOW+1.3),black,'Z',0)
for word,x in [('OTG',M['OTG_X']),('TF1-OS',M['TF1_X']),('TF2-GAME',M['TF2_X']),('DC',M['DC_X'])]:
    text(word+' word',word,1.7,(x,PORTS_Y-3.6,LOW-.01),moulded,(math.pi,0,0))

# The speakers' slots at the ends of the bottom edge, rows of 2, 3 and 2 (the
# photo of it)
holes=[]
for side in (-1,1):
    for row,xs in [(-2.6,(-2.2,2.2)),(0,(-4.6,0,4.6)),(2.6,(-2.2,2.2))]:
        for x in xs: holes.append(edgepiece('Speaker slot',3.0,1.1,2.4,.54,side*M['GRILLE_X']+x,PORTS_Y+row,None,LOW))
    edgepiece('Speaker floor',13.5,7.4,.1,.6,side*M['GRILLE_X'],PORTS_Y,black,LOW+1.25)
cut(body,joined('Speaker cutter',holes))

# The back: the two rubber pads, .9 thick with rows of small points on them;
# the battery cover's hairline, its slanting stripes and the plain plate in
# their middle; four screws (the back photo). GUESS: the pads' thickness and
# their points' height, the groove's depth.
BACK=FRONT+M['DEPTH']
for side in (-1,1):
    x0,z0=side*M['PAD_X'],M['PAD_Z']
    rounded('Grip pad',M['PAD_W'],M['PAD_H'],1.5,M['PAD_R'],(x0,BACK+.15,z0),pads,.45)
    verts=[]; faces=[]; r=1.05
    for i in range(13):
        for j in range(5 if i%2==0 else 4):
            cx=x0+(j-(4 if i%2==0 else 3)/2)*3.5; cz=z0+(i-6)*3.1; k=len(verts)
            verts+=[(cx+r*math.cos(q),BACK+.88,cz+r*math.sin(q)) for q in np.linspace(0,2*math.pi,8,endpoint=False)]
            verts+=[(cx+r*.4*math.cos(q),BACK+1.3,cz+r*.4*math.sin(q)) for q in np.linspace(0,2*math.pi,8,endpoint=False)]
            faces+=[(k+a,k+(a+1)%8,k+(a+1)%8+8,k+a+8) for a in range(8)]+[tuple(k+8+a for a in range(8))]
    consistent(mesh('Pad points',verts,faces,pads))
COVER=(79.0,59.0,-3.6)     # its width, its height and its middle's height
line=rounded('Cover line',COVER[0],COVER[1],.5,3,(0,BACK,COVER[2]),stripe)
cut(line,rounded('Cover line hole',COVER[0]-.5,COVER[1]-.5,2,2.8,(0,BACK,COVER[2]),stripe))
cut(body,line)
def clip(poly,x0,x1,z0,z1):
    for axis,limit,sign in [(0,x0,1),(0,x1,-1),(1,z0,1),(1,z1,-1)]:
        out=[]
        for p,q in zip(poly,poly[1:]+poly[:1]):
            a,b=sign*(p[axis]-limit),sign*(q[axis]-limit)
            if a>=0: out.append(p)
            if a*b<0: t=a/(a-b); out.append((p[0]+(q[0]-p[0])*t,p[1]+(q[1]-p[1])*t))
        poly=out
        if len(poly)<3: return []
    return poly
AREA=(-37.0,37.0,-22.0,22.0)
px0,px1=M['PLATE_X']-M['PLATE_W']/2,M['PLATE_X']+M['PLATE_W']/2
pz0,pz1=M['PLATE_Z']-M['PLATE_H']/2,M['PLATE_Z']+M['PLATE_H']/2
verts=[]; faces=[]
for c in np.arange(-62,62,3.0):
    bar_=[(c-24,-24),(c-24+1.5,-24),(c+24+1.5,24),(c+24,24)]
    for box in [(AREA[0],px0,AREA[2],AREA[3]),(px1,AREA[1],AREA[2],AREA[3]),(px0,px1,AREA[2],pz0),(px0,px1,pz1,AREA[3])]:
        poly=clip(bar_,*box)
        if poly:
            k=len(verts); verts+=[(x,BACK+.02,z) for x,z in poly]; faces.append(tuple(reversed(range(k,k+len(poly)))))
ob=mesh('Cover stripes',verts,faces,stripe)
for p in ob.data.polygons:
    if p.normal.y<0: p.flip()
for x,z in [(-58.0,26.6),(58.0,26.6),(-62.5,-30.0),(62.5,-30.0)]:
    cut(body,cylinder('Screw recess',2.0,2.4,(x,BACK,z),None,bevel=0))
    cylinder('Screw',1.7,.4,(x,BACK-1.0,z),silver,bevel=.15)
    cylinder('Screw socket',.8,.1,(x,BACK-.78,z),black,bevel=0)

polished(body)
for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('R36H',None); scene.collection.objects.link(root)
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
camdata.type='ORTHO'; camdata.ortho_scale=176
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'r36h.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/r36h.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
    for name,loc in [('front',(0,-260,0)),('back',(0,260,0)),('left',(-260,0,0)),('right',(260,0,0)),('top',(0,0,260)),('bottom',(0,0,-260))]:
        camera.location=loc
        inspection.location=Vector(loc).normalized()*110
        inspection.rotation_euler=(-inspection.location).to_track_quat('-Z','Y').to_euler()
        camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
        if name in ('left','right'):
            scene.render.resolution_x=300; scene.render.resolution_y=900; camdata.ortho_scale=102
        elif name in ('top','bottom'):
            scene.render.resolution_x=1800; scene.render.resolution_y=300; camdata.ortho_scale=176
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=1800; scene.render.resolution_y=900; camdata.ortho_scale=176
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 109 mm over its 960 px is 8.807
    # px a millimetre, so 1480 px is 168.0 mm across and 800 px 90.8 high
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1480*109/960)
    scene.render.resolution_x=1480; scene.render.resolution_y=800
    scene.render.film_transparent=True
    picture=os.environ.get('R36H_SCREEN', str(ROOT/'res/readme/r36h/systems.png'))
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
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36h-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/r36h-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/r36h/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/r36h/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36h-music.png'))
print('R36H asset:',ROOT/'design/handhelds/models/r36h.glb')
