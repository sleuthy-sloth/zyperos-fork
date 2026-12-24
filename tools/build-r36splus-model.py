#!/usr/bin/env python3
"""Build the R36S Plus in Blender, beside the R36S.

blender --background --python tools/build-r36splus-model.py -- [--render]

Source dimensions: src/device/r36splus_measures.h, the launcher's own drawing
of it: an inch tape on a tester's unit, photos of it from every side, and one
of a Plus straight down beside an R36S; this file reads them from there. What
only the model needs (the grip's swell behind the shoulder keys, the card
slots, the ports, the vents, the battery's cover) is below, from the same
unit's photos and the maker's straight view of the back. The photos are
reference only: nothing is traced from them, and no maker's mark is on the
model. This is a visual reconstruction, not CAD or a printable part.

Every number below marked GUESS was not measured: read off a photo at an
angle, or picked to look right. A measured number replaces a GUESS here and
in r36splus_measures.h.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/r36splus-model/; the
deployment asset goes in design/handhelds/models/r36splus.glb. --render also draws the
poster and its thumbnail in the Pixel 2 poster's pose and scale (8.807 px a
millimetre), with the R36S Plus's home (res/readme/r36splus/systems.png) on
its square screen, or R36SPLUS_SCREEN, and the music section's picture, its
Now Playing on the screen.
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
sys.path.insert(0, str(ROOT / 'tools'))
import model_shoulders   # the R36S family's shoulder keys
OUT = ROOT / 'build/r36splus-model'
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
# The tester's unit and the maker's own pictures: a yellow plastic shell,
# black keys and shoulders, red stick caps, A B X Y's letters in four colours.
# Plastic, so no metal: a fine matt finish, no clear coat. The maker
# sells a white one with black sticks too: R36SPLUS_SHELL=ecece8
# R36SPLUS_STICKS=121315.
SHELL = os.environ.get('R36SPLUS_SHELL', 'c08000')
def shade(c, k): return ''.join('%02x' % round(int(c[i:i+2],16)*k) for i in (0,2,4))
shell = material('Plastic shell', SHELL, 0, .6)
shell.node_tree.nodes['Principled BSDF'].inputs['Specular IOR Level'].default_value = .2
seam = material('Seams', shade(SHELL,.6), 0, .6)
moulded = material('Moulded words', shade(SHELL,.80), 0, .5)
plastic = coated(material('Black plastic keys', '0d0e10', 0, .26), .7, .08)
rubber = material('Stick caps', os.environ.get('R36SPLUS_STICKS','960a10'), 0, .5)
sunk = material('Marks in the keys', '34373b', 0, .5)
black = material('Port and socket interiors', '0b0c10', 0, .75)
silver = material('Steel port rims', 'b9bfc0', .9, .24)
label = material('Label', 'b4b8ba', .5, .4)
screw = material('Screws', '6a675f', .7, .4)
glass = material('Black glass', '07080b', .05, .12)
LETTER = {'X': material('X blue', '2f6fd6', 0, .4), 'Y': material('Y green', '45a84a', 0, .4),
          'A': material('A red', 'd23a3a', 0, .4), 'B': material('B yellow', 'e2c93a', 0, .4)}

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
    # The cut takes the cutter's own colour, if it has one
    if cutter.data.materials: mod.material_mode='TRANSFER'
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

# The measures (src/device/r36splus_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define R36SP_(\w+)\s+(-?[\d.]+)f?\b',
                                    (ROOT/'src/device/r36splus_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FRONT=-M['DEPTH']/2     # the face; a depth below is behind it
PARTING=11.8            # GUESS: the seam round its sides, from the face (the side photos)
# Its corners: the maker's straight view of the front has all four alike,
# 5.8. (r36splus_measures.h's 3.0 at the top is its GUESS.)
CORNER=5.8

# The outline, counterclockwise, a point a millimetre or closer
def dense(pts,most=1.0):
    out=[]
    for i,p in enumerate(pts):
        q=pts[(i+1)%len(pts)]; n=max(1,math.ceil(math.dist(p,q)/most))
        out+=[(p[0]+(q[0]-p[0])*k/n,p[1]+(q[1]-p[1])*k/n) for k in range(n)]
    return out
rim=np.array(dense(outline(W,H,CORNER,10)))
step=np.roll(rim,-1,0)-np.roll(rim,1,0)
step/=np.linalg.norm(step,axis=1)[:,None]
inward=np.stack([-step[:,1],step[:,0]],1)

# How deep it is, from the face. By the side photos (the mean of two with the
# camera nearer either end) and the tape: the thin part, then behind each
# pair of shoulder keys the back swells to 24.2 (GUESS) and falls to the grip's 20.2.
# Between the two pairs a trough goes straight from the thin part down to the
# grip, narrow at the top and wider below (the back's photos).
THIN,GRIP=M['THIN'],M['DEPTH']
def smoothed(xs,ys,sigma=.7):
    t=np.arange(-90,90,.1); v=np.interp(t,xs,ys)
    k=np.exp(-.5*(np.arange(-60,61)*.1/sigma)**2); k/=k.sum()
    v=np.convolve(np.pad(v,60,mode='edge'),k,'valid')
    return lambda q: np.interp(q,t,v)
behind=smoothed([-14,-11,-8,-5,-2.6,-.8,.8,3,5,7,9,11,13.5,17],
                [GRIP,20.3,21.2,22.6,23.9,24.5,24.3,22.4,20.2,18.2,16.7,15.4,14.4,THIN])
trough=smoothed([-12.6,3.0],[GRIP,THIN],1.3)
WALL=4.4   # how wide the trough's sides are
def wall(z): return 7.2+.46*np.clip(1-z,0,16)
def deep(x,z):
    t=np.clip((np.abs(x)-wall(z)+WALL/2)/WALL,0,1); t=t*t*(3-2*t)
    return trough(z)*(1-t)+behind(z)*t
def edge_round(x,z):
    # How round the back's edge is: 1.3 on the thin part, 3.4 on the grip
    t=np.clip((16-z)/14,0,1); return 1.3+2.1*t*t*(3-2*t)
def back(x,z,d):
    """The back's depth at (x, z), d in from the outline"""
    full=deep(x,z); r=edge_round(x,z); t=np.clip(r-d,0,None)
    return full-r+np.sqrt(np.clip(r*r-t*t,0,None))

def shell_body():
    n=len(rim); rings=[]
    f=1.1   # the front edge's round
    for a in np.radians(np.linspace(0,90,5)):
        d=f*(1-math.sin(a)); y=f*(1-math.cos(a))
        rings.append((rim+inward*d,np.full(n,y)))
    rings.append((rim,np.full(n,PARTING-1.0)))
    for d in (0,.05,.2,.5,.9,1.4,2.0,2.7,3.5):
        p=rim+inward*d; rings.append((p,back(p[:,0],p[:,1],d)))
    verts=[(x,FRONT+y,z) for p,ys in rings for (x,z),y in zip(p,ys)]
    faces=[tuple(range(n))]
    for k in range(len(rings)-1):
        for j in range(n):
            a=k*n+j; b=k*n+(j+1)%n; faces.append((a,a+n,b+n,b))
    # Inside the last ring: a grid of points, joined to it, close together
    # where the back turns
    last=len(rings)-1; loop=rings[last][0]
    zs=np.concatenate([np.arange(-64,-18,5),np.arange(-17,18.1,.6),np.arange(22,64.1,5)])
    grid=[]
    for z in zs:
        # A row's points follow the trough's sides, so they come out clean
        w=float(wall(z)); a=w-WALL/2; b=w+WALL/2
        if not -18<z<19: row=np.arange(2.5,37.1,2.5)
        else: row=np.concatenate([np.linspace(0,a,5)[1:-1],np.linspace(a,b,12),np.arange(b+1.6,37.1,2.2)])
        grid+=[(x,z) for x in np.concatenate([-row[::-1],[0],row]) if abs(x)<W/2-4.6 and abs(z)<H/2-4.6]
    flat=[Vector(q) for q in loop]+[Vector(q) for q in grid]
    vs,_,tris,_,_,_=delaunay_2d_cdt(flat,[],[tuple(range(n))],1,1e-5)
    assert len(vs)==len(flat),'the back: points merged'
    at=[last*n+j for j in range(n)]
    for x,z in grid:
        at.append(len(verts)); verts.append((x,FRONT+float(deep(x,z)),z))
    faces+=[tuple(at[i] for i in t) for t in tris]
    ob=mesh('Plastic shell',verts,faces,shell); consistent(ob)
    return ob
body=shell_body()

# The seam where the two halves meet, a hairline round the sides; on the
# bottom edge it steps 3 back round the ports (the bottom's photo)
def seam_line():
    n=len(rim); verts=[]
    for (x,z),q in zip(rim,inward):
        up=0 if z>-H/2+.1 else 3.0*min(max((19.0-abs(x))/2.4,0),1)
        for out,dy in ((.6,-.14),(.6,.14),(-.32,.14),(-.32,-.14)):
            verts.append((x-q[0]*out,FRONT+PARTING+up+dy,z-q[1]*out))
    faces=[(4*j+a,4*j+(a+1)%4,4*((j+1)%n)+(a+1)%4,4*((j+1)%n)+a) for j in range(n) for a in range(4)]
    ob=mesh('Seam cutter',verts,faces,seam); consistent(ob); return ob
cut(body,seam_line())

# The glass from the top edge down to under the d-pad's top
gw,gh,gx,gz=M['GLASS_W'],M['GLASS_H'],0.0,M['GLASS_Z']
cut(body,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,3.05,(gx,FRONT,gz),None))
rounded('Black glass',gw,gh,.5,3.0,(gx,FRONT+.3,gz),glass,.08)
# The lit screen, 4.0 in and square, centred in the glass. A separate named
# mesh, so site/pixel2.js can draw the launcher on it.
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw=sh=M['SCREEN']; sy=FRONT+.04
screen=mesh('Screen',[(gx-sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz+sh/2),(gx-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co
# The seam across the face where the front's two mouldings meet
cut(body,rounded('Face seam cutter',W+4,.3,.7,.1,(0,FRONT,M['SEAM_Z']),seam))

# The d-pad: the R36S's, span 21.5, arms 7.5 wide. The keys stand 1.9 over
# the face (the side photos)
KEY_OUT=1.9   # GUESS
dx,dz=M['DPAD_X'],M['DPAD_Z']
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
cut(body,crossmesh('D-pad socket cutter',10.75+.4,3.75+.4,FRONT-1,FRONT+1.6,None))
crossmesh('D-pad socket',10.75+.38,3.75+.38,FRONT+1.2,FRONT+1.5,black,.2)
pad=crossmesh('D-pad',10.75,3.75,FRONT-KEY_OUT,FRONT+1.3,plastic,.6)
# A dish in its middle and an arrow sunk in each arm
bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=6.2,location=(dx,FRONT-KEY_OUT-5.65,dz))
dish=bpy.context.object; objects.append(dish); dish.select_set(False)
for poly in dish.data.polygons: poly.use_smooth=True
cut(pad,dish); polished(pad,40)
for i in range(4):
    a=i*math.pi/2; pts=[(-1.35,6.5),(1.35,6.5),(0,8.5)]
    verts=[(dx+x*math.cos(a)-z*math.sin(a),FRONT-KEY_OUT-.02,dz+x*math.sin(a)+z*math.cos(a)) for x,z in pts]
    mesh('D-pad arrow %d'%i,verts,[(0,1,2)],sunk)

# A B X Y, and FN, SELECT and START, round keys 7.2 across; the words moulded
# in the face, FN's over its key, the others' under theirs
def key(name,x,z,out,r=3.6):
    cut(body,cylinder(name+' bore',r+.38,3,(x,FRONT,z),None,bevel=0))
    cylinder(name+' socket',r+.36,.3,(x,FRONT+1.4,z),black,bevel=.1)
    polished(cylinder(name+' key',r,out+1.2,(x,FRONT+(1.2-out)/2,z),plastic,bevel=.55))
for name in 'ABXY':
    x,z=M[name+'_X'],M[name+'_Z']
    key(name,x,z,KEY_OUT)
    text(name+' marking',name,4.3,(x,FRONT-KEY_OUT-.02,z),LETTER[name])
for name,x,z,wz in [('FN',0,M['FN_Z'],5.6),('SELECT',-M['SELSTART_X'],M['SELSTART_Z'],-5.7),('START',M['SELSTART_X'],M['SELSTART_Z'],-5.7)]:
    key(name,x,z,KEY_OUT-.4)
    text(name+' word',name,2.1,(x*1.12,FRONT-.02,z+wz),moulded)

# The speaker's grille: three rows of three slots, long, short, long; short,
# long, short; long, short, long, a dark floor under them. And the charge
# light's hole between SELECT and START
slots=[]
for row in range(3):
    for col in (-1,0,1):
        w=M['SLOT_LONG'] if (col!=0)==(row!=1) else M['SLOT_SHORT']
        slots.append(rounded('Grille slot',w,M['SLOT_H'],3,M['SLOT_H']/2-.01,(col*M['GRILLE_DX'],FRONT,M['GRILLE_Z']+(1-row)*M['GRILLE_DZ']),None))
slots.append(cylinder('Light hole',.5,3,(0,FRONT,M['MIC_Z']),None,bevel=0))
cut(body,joined('Grille cutter',slots))
rounded('Grille floor',18.4,9.0,.1,.6,(0,FRONT+1.2,M['GRILLE_Z']),black)
cylinder('Light hole floor',.5,.1,(0,FRONT+1.2,M['MIC_Z']),black,bevel=0)

# The sticks: a bowl in the face, its rim STICK_WELL out and its foot 2.4 in
# (STICK_RING), a black collar filling the well and a wide low cap 2.6 over
# the face (the side and bottom photos), a raised rim round its dished top
STICK_OUT=2.6   # GUESS
def stick(name,x,z,cap_r):
    well,foot=M['STICK_WELL'],M['STICK_WELL']-M['STICK_RING']
    bpy.ops.mesh.primitive_cone_add(vertices=72,radius1=foot-.6,radius2=well+.9,depth=2.6,location=(x,FRONT+.3,z),rotation=(math.pi/2,0,0))
    bowl=bpy.context.object; bowl.name=name+' bowl'; bpy.ops.object.transform_apply(location=False,rotation=True,scale=True)
    objects.append(bowl); bowl.select_set(False)
    assert (bowl.data.vertices[0].co.y>0)==(math.hypot(bowl.data.vertices[0].co.x,bowl.data.vertices[0].co.z)<well),'the bowl: inside out'
    bowl.data.materials.append(shell)
    cut(body,bowl)
    cylinder(name+' well',foot-.35,.3,(x,FRONT+1.5,z),black,bevel=0)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+1.5,z))
    collar=bpy.context.object; collar.name=name+' stick collar'; collar.scale=(foot-.5,2.3,foot-.5)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for poly in collar.data.polygons: poly.use_smooth=True
    collar.data.materials.append(plastic); objects.append(collar); collar.select_set(False)
    cap=cylinder(name+' stick cap',cap_r,2.1,(x,FRONT-STICK_OUT+1.05,z),rubber,bevel=.8)
    ring=cylinder(name+' cap groove',cap_r-1.5,.5,(x,FRONT-STICK_OUT,z),rubber,bevel=.2)
    cut(cap,ring)
    for i in range(4):
        t=math.radians(45+90*i)
        cut(cap,cylinder(name+' cap notch',.8,1.2,(x+(cap_r+.15)*math.cos(t),FRONT-STICK_OUT,z+(cap_r+.15)*math.sin(t)),rubber,bevel=0))
    polished(cap)
stick('Left',-M['STICK_X'],M['STICK_Z'],M['STICK_CAP'])
stick('Right',M['STICK_X'],M['STICK_Z'],M['STICK_CAP'])

# The sides. A side key SIDE_IN behind the face; the card slots 5.0 behind it,
# 12.8 long, their words behind them (GUESS: the side photos)
EDGE=W/2
def sidepiece(name,w,h,depth,r,side,y,z,mat,surface):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.12,depth/3))
    ob.rotation_euler=(0,0,side*math.pi/2)
    ob.location=(side*surface,y,z)
    return ob
KEY_Y=FRONT+M['SIDE_IN']
def side_key(name,length,width,side,z):
    cut(body,sidepiece(name+' bore',width+.5,length+.5,3,min(width,length)/2+.24,side,KEY_Y,z,None,EDGE))
    sidepiece(name+' socket',width+.45,length+.45,.2,min(width,length)/2+.2,side,KEY_Y,z,black,EDGE-1.2)
    sidepiece(name,width,length,1.9,min(width,length)/2-.01,side,KEY_Y,z,plastic,EDGE-.35)
def on_side(name,body_text,size,side,y,z,mat,out=.02,turned=False):
    """A word on a side: its top towards the face, or towards the top edge"""
    ob=text(name,body_text,size,(0,0,0),mat,(0,0,0))
    up=Vector((0,0,1)) if turned else Vector((0,-1,0)); n=Vector((side,0,0)); r=up.cross(n)
    ob.matrix_world=Matrix.Translation((side*(EDGE+out),y,z))@Matrix((r,up,n)).transposed().to_4x4()
    return ob
SLOT_Y,SLOT_Z,SLOT_L=FRONT+5.0,5.5,12.8
def card_slot(name,word,side):
    cut(body,sidepiece(name+' cutter',1.3,SLOT_L,3,.6,side,SLOT_Y,SLOT_Z,None,EDGE))
    # A finger's scoop behind its middle
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=5.2,location=(side*(EDGE+4.55),SLOT_Y+1.0,SLOT_Z))
    scoop=bpy.context.object; objects.append(scoop); scoop.data.materials.append(shell); scoop.select_set(False); cut(body,scoop)
    sidepiece(name+' interior',1.2,SLOT_L-.1,.1,.55,side,SLOT_Y,SLOT_Z,black,EDGE-1.3)
    on_side(name+' word',word,2.2,side,FRONT+9.2,SLOT_Z,moulded)
# Left: POWER, a pill, the reset key under it, TF2-GAME
side_key('POWER',2*M['POWER_R'],M['SIDE_W'],-1,M['POWER_Z'])
side_key('Reset key',2*M['RESET_R'],2*M['RESET_R'],-1,M['RESET_Z'])
on_side('Reset key mark','R',1.9,-1,KEY_Y,M['RESET_Z'],sunk,.62)
# POWER's sign: a ring open towards the face, a bar in the gap
arc=[]
for r in (1.02,.74): arc.append([(r*math.sin(t),r*math.cos(t)) for t in np.radians(np.linspace(38,322,40))])
px=-(EDGE+.62); loop=arc[0]+arc[1][::-1]; n=len(arc[0])
mesh('POWER ring',[(px,KEY_Y-v,M['POWER_Z']+u) for u,v in loop],[(i,i+1,2*n-2-i,2*n-1-i) for i in range(n-1)],sunk)
mesh('POWER bar',[(px,KEY_Y-v,M['POWER_Z']+u) for u,v in ((-.14,.1),(.14,.1),(.14,1.2),(-.14,1.2))],[(0,1,2,3)],sunk)
card_slot('TF2','TF2-GAME',-1)
# Right: the volume rocker, VOL+ its top end, and TF1-OS
side_key('Volume rocker',4*M['VOL_R'],M['SIDE_W'],1,M['VOL_Z'])
for s in (1,-1): on_side('VOL mark','+' if s>0 else '-',2.6,1,KEY_Y,M['VOL_Z']+s*5.4,sunk,.62,True)
card_slot('TF1','TF1-OS',1)
# Ten grooves down each side's lower part, from behind the seam round onto
# the back
grooves=[]
for side in (-1,1):
    for i in range(10):
        z=-17.0-3.35*i
        a=sidepiece('Side groove',9.0,1.7,1.4,.8,side,FRONT+13.7+4.5,z,moulded,EDGE); grooves.append(a)
        grooves.append(rounded('Side groove, back',7.4,1.7,1.3,.8,(side*(EDGE+.6),FRONT+GRIP,z),moulded))
bpy.context.view_layer.update()
for g in grooves:
    bpy.context.view_layer.objects.active=g; g.select_set(True)
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True); g.select_set(False)
for half in (0,1): cut(body,joined('Side groove cutter',grooves[half::2]))

# The shoulders: the R36S family's caps (tools/model_shoulders.py), four side
# by side over the step at the grip's top, their tops at SHOULDER_Z, their
# names moulded in their backs. The crest stands 24.8 behind the face (the
# side photos: 24.3 to 25.6), so the caps are laid on a grip of 21.
def shoulder_cap(name,x,w,G,T,Zs,mat):
    """One of the R36S family's shoulder caps (tools/model_shoulders.py), w
    wide about x, on a back whose grip is G deep and thin part T, stepping
    at Zs: its side outline along x, cut to a shield seen from behind, its
    edges rounded"""
    prof=model_shoulders.outline(G,T,Zs)
    n=len(prof)
    v=[(xx,yy,zz) for xx in (x-w/2,x+w/2) for yy,zz in prof]
    f=[tuple(reversed(range(n))),tuple(range(n,2*n))]+[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]
    ob=mesh(name,v,f,mat); consistent(ob)
    # Its back is a shield: flat at the top end, round at the foot (a half
    # circle as wide as the key), so cut by that outline laid on the back
    (fy,fz),lean,length=model_shoulders.face(G,T,Zs)
    # Its round foot begins at the crest's height, so it shows from behind
    plan=rounded(name+' plan',w,length,40,(1.0,w/2-.01),(0,0,0),None)
    plan.rotation_euler=(lean,0,0); plan.location=(x,fy-math.sin(lean),fz+math.cos(lean))
    bpy.context.view_layer.objects.active=plan; plan.select_set(True)
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True); plan.select_set(False)
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Plan','BOOLEAN'); mod.operation='INTERSECT'; mod.solver='EXACT'; mod.object=plan
    bpy.ops.object.modifier_apply(modifier=mod.name)
    objects.remove(plan); bpy.data.objects.remove(plan,do_unlink=True)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    mod=ob.modifiers.new('Rounded cap','BEVEL'); mod.width=1.0; mod.segments=4
    mod.limit_method='ANGLE'; mod.angle_limit=math.radians(35)
    bpy.ops.object.modifier_apply(modifier=mod.name)
    for poly in ob.data.polygons: poly.use_smooth=True
    ob.select_set(False)
    return ob
CAP_G,CAP_T=FRONT+21.0,FRONT+THIN
CAP_Z=M['SHOULDER_Z']-model_shoulders.TOP
for prefix,side in [('L',-1),('R',1)]:
    for n in '12':
        name=prefix+n; x=M['L%s_X'%n]
        polished(shoulder_cap(name,side*x,2*M['L%s_R'%n],CAP_G,CAP_T,CAP_Z,plastic),50)
        my,lean=model_shoulders.surface(8.2,CAP_G,CAP_T)
        # Laid on the cap's curve, to be read from the top edge (the tester's
        # photo of the back)
        ob=text(name+' marking',name,3.8,(0,0,0),sunk,(0,0,0))
        for v in ob.data.vertices:
            u=8.6-v.co.y*math.cos(lean)
            v.co=(side*x+v.co.x,model_shoulders.surface(u,CAP_G,CAP_T)[0]+.13,CAP_Z+u)
        consistent(ob)
        if sum(poly.normal.y*poly.area for poly in ob.data.polygons)<0: ob.data.flip_normals()

# The back: the label on the thin part, blank here; the battery's cover on
# the grip, ribbed across, its line round it and its catch at the foot. The
# cover's size from the tester's photo of the back (GUESS)
rounded('Label',M['PANEL_W'],M['PANEL_H'],.16,1.4,(0,FRONT+THIN+.02,M['PANEL_Z']),label,.04)
BACK=FRONT+GRIP
CW,CH,CZ=76.8,44.6,-35.2
# It stands .35 proud, its edge soft
PROUD=.35
cut(body,rounded('Cover gap cutter',CW,CH,.5,(1.6,3.0),(0,BACK,CZ),seam))
cover=rounded('Battery cover',CW-.35,CH-.35,1.6,(1.45,2.85),(0,BACK+PROUD-.8,CZ),shell,.3)
ribs=[rounded('Back rib',M['RIB_W'],1.1,1.1,.5,(0,BACK+PROUD,M['RIB_Z']-i*M['RIB_GAP']),moulded) for i in range(int(M['RIB_N']))]
# (a groove's floor and walls a shade darker, as the web page's light has no shadows)
cut(cover,joined('Back rib cutter',ribs)); polished(cover)
cut(body,rounded('Catch recess',9.6,7.4,3.2,(.4,2.2),(0,BACK,CZ-CH/2-3.5),shell))
rounded('Catch',5.6,5.0,1.5,(.3,1.0),(0,BACK-.7,CZ-CH/2-2.2),shell,.3)
# Four screws deep in their wells on the thin part, two deeper ones at the foot
for x,z in [(-35.3,61.9),(35.3,61.9),(-35.3,20.4),(35.3,20.4),(-35.8,-63.0),(35.8,-63.0)]:
    y=FRONT+float(deep(x,z)); far=2.6 if z>0 else 6.0
    cut(body,cylinder('Screw well',1.95,2*far,(x,y,z),shell,bevel=0))
    cylinder('Screw',1.75,.4,(x,y-far+.2,z),screw,bevel=.15)
    cylinder('Screw socket',.8,.1,(x,y-far+.42,z),black,bevel=0)

# The bottom edge: DC and OTG (USB-C) about the jack, 9.3 behind the face, a
# word before each, and four vents either side (GUESS: the bottom's photo)
LOW=-H/2
def bottompiece(name,w,h,depth,r,x,y,mat,z):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.08,depth/3))
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,y,z)
    return ob
BY=FRONT+9.3
for name,x in [('DC',-11.8),('OTG',11.8)]:
    cut(body,bottompiece(name+' cutter',9.0,3.3,3,1.6,x,BY,None,LOW))
    usb=bottompiece(name+' rim',9.3,3.6,.22,1.75,x,BY,silver,LOW+.02)
    cut(usb,bottompiece(name+' rim hole',8.7,3.0,1,1.45,x,BY,None,LOW))
    bottompiece(name+' interior',8.8,3.1,.1,1.5,x,BY,black,LOW+1.2)
    bottompiece(name+' tongue',6.6,.7,.2,.2,x,BY,sunk,LOW+.6)
    text(name+' word',name,2.3,(x,FRONT+5.2,LOW-.02),moulded,(math.pi,0,0))
cut(body,cylinder('Jack cutout',1.85,3,(0,BY-.2,LOW),None,'Z',0))
jack=cylinder('Jack rim',2.6,.3,(0,BY-.2,LOW-.02),black,'Z',.08)
cut(jack,cylinder('Jack rim hole',1.8,1,(0,BY-.2,LOW),None,'Z',0))
cylinder('Jack interior',1.8,.1,(0,BY-.2,LOW+1.3),black,'Z',0)
vents=[cylinder('Vent',.72,3,(side*(22.7+3.0*i),FRONT+5.6,LOW),black,'Z',0) for side in (-1,1) for i in range(4)]
cut(body,joined('Vent cutter',vents))

polished(body)

for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('R36SPLUS',None); scene.collection.objects.link(root)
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
camdata.type='ORTHO'; camdata.ortho_scale=155
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'r36splus.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/r36splus.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
            scene.render.resolution_x=400; scene.render.resolution_y=1100; camdata.ortho_scale=155
        elif name in ('top','bottom'):
            scene.render.resolution_x=1000; scene.render.resolution_y=500; camdata.ortho_scale=95
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=800; scene.render.resolution_y=1100; camdata.ortho_scale=155
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 8.807 px a millimetre, so 1370 px
    # is 155.6 mm, room for its 137
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1370*109/960)
    scene.render.resolution_x=960; scene.render.resolution_y=1370
    scene.render.film_transparent=True
    picture=os.environ.get('R36SPLUS_SCREEN', str(ROOT/'res/readme/r36splus/systems.png'))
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
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36splus-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/r36splus-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/r36splus/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/r36splus/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36splus-music.png'))
print('R36S Plus asset:',ROOT/'design/handhelds/models/r36splus.glb')
