#!/usr/bin/env python3
"""Build the R46H in Blender, beside the R36S.

blender --background --python tools/build-r46h-model.py -- [--render]

Source dimensions: src/device/r46h_measures.h, the places of the launcher's
own drawing of it, from the maker's straight view of its front and published
photos of one beside an R36H; this file reads them from there. No R46H was
measured with a tape or calipers yet. What only the model needs (the grips'
steps, the edges' shape, how far the keys stand out, the back's screws) is
below: the outline from the straight view at 5.778 px a millimetre, the rest
from photos of its back at 8.0, its two sides and its long edges. The pictures
are reference only: nothing is traced from them, and no maker's mark is on the
model. This is a visual reconstruction, not CAD or a printable part.

Every number below marked GUESS was not measured: read off a photo at an
angle, or picked to look right. A measured number replaces a GUESS here and in
r46h_measures.h.

Its colour is the white one of the maker's picture, with black keys.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/r46h-model/; the
deployment asset goes in design/handhelds/models/r46h.glb. --render also draws the
poster and its thumbnail in the Pixel 2 poster's pose and scale (8.807 px a
millimetre), with the R46H's home (res/readme/r46h/systems.png)
on its screen, or R46H_SCREEN, and the music section's picture, its Now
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
OUT = ROOT / 'build/r46h-model'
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
# The maker's white one: a white plastic shell, black keys and sticks. Plastic,
# so no metal: a satin finish under a light clear coat.
shell = coated(material('White plastic shell', os.environ.get('R46H_SHELL','e9e9ec'), 0, .42), .3)
plastic = coated(material('Black plastic keys', os.environ.get('R46H_KEYS','1c1d20'), 0, .36), .4, .15)
rubber = material('Stick caps', '191a1c', 0, .62)
sunk = material('Sunk marks', '07080a', 0, .6)
moulded = material('Moulded words', '8f9198', 0, .5)
seam = material('Seams', 'a9aab2', 0, .6)
light = material('Light', '123c40', 0, .3)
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

# The measures (src/device/r46h_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define R46H_(\w+)\s+(-?[\d.]+)f',
                                    (ROOT/'src/device/r46h_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FRONT=-M['DEPTH']/2     # the face; a depth below is behind it
# Between the grips the top edge is 1.0 lower than over them and the bottom
# one 2.9 higher (the straight view)
TOP,LOW=H/2-1.0,-H/2+2.9
GLASS_R=1.6
DPAD_Z,LEFT_STICK_Z=M['ROW_HI_Z'],M['ROW_LO_Z']
FACE_Z,RIGHT_STICK_Z=M['ROW_HI_Z'],M['ROW_LO_Z']
STICK_OUT=5.2           # GUESS: the two sides' photos, at an angle
PARTING=10.6            # the seam round it, from the face (the sides' photo)
KEYS_Y=PORTS_Y=FRONT+M['DEPTH']/2-.4

# Its outline, the right half from the top's middle to the bottom's: a flat
# top edge, a step up to the grip at 48, a wide corner, a side that hardly
# bows, a rounder corner under the hand, and a step in to the bottom edge
# between 41 and 50 (the straight view, read every few millimetres)
def right_half():
    top=M['CORNER']; cx=W/2-.6-top; cz=H/2-top
    def smooth(x0,x1,z0,z1,n=14):
        t=np.linspace(0,1,n+1)[1:]
        return [(x0+(x1-x0)*u,z0+(z1-z0)*(u*u*(3-2*u))) for u in t]
    pts=[(x,TOP) for x in np.linspace(0,46,16)]
    pts+=smooth(46,52,TOP,H/2)
    pts+=[(x,H/2) for x in np.linspace(52,cx,5)[1:]]
    pts+=[(cx+top*math.cos(a),cz+top*math.sin(a)) for a in np.radians(np.linspace(90,8,26))[1:]]
    # A Hermite along z from p to q, sp and sq its dx/dz there
    def side(p,q,sp,sq,n):
        dz=q[1]-p[1]; out=[]
        for t in np.linspace(0,1,n+1)[1:]:
            h=(2*t**3-3*t**2+1,t**3-2*t**2+t,-2*t**3+3*t**2,t**3-t**2)
            out.append((h[0]*p[0]+h[1]*sp*dz+h[2]*q[0]+h[3]*sq*dz,p[1]+t*dz))
        return out
    wide=(W/2,-6.0)
    pts+=side(pts[-1],wide,-math.tan(math.radians(8)),0,12)
    low=18.0; gx=W/2-.35-low; gz=-18.9
    a0=math.radians(-8); foot=(gx+low*math.cos(a0),gz+low*math.sin(a0))
    pts+=side(wide,foot,0,math.tan(math.radians(8)),8)
    pts+=[(gx+low*math.cos(a),gz+low*math.sin(a)) for a in np.radians(np.linspace(-8,-73,22))[1:]]
    # Under the grip the edge falls slowly to its lowest at 52, then the step
    x0,z0=pts[-1]; x1,z1=52.0,-H/2
    slope=1/math.tan(math.radians(73)); dx=x1-x0
    for t in np.linspace(0,1,11)[1:]:
        h=(2*t**3-3*t**2+1,t**3-2*t**2+t,-2*t**3+3*t**2,t**3-t**2)
        pts.append((x0+t*dx,h[0]*z0+h[1]*slope*dx+h[2]*z1))
    pts+=smooth(x1-2,41,z1,LOW)
    pts+=[(x,LOW) for x in np.linspace(41,0,14)[1:]]
    return pts
half=right_half()
rim=np.array(half+[(-x,z) for x,z in reversed(half[1:-1])])[::-1]   # counterclockwise
step=np.roll(rim,-1,0)-np.roll(rim,1,0)
step/=np.linalg.norm(step,axis=1)[:,None]
inward=np.stack([-step[:,1],step[:,0]],1)

# How deep it is, from the face: 20.0 between the grips and 1.7 more at them
# (the long edges' photos). GUESS: both, the photos being at an angle.
def deep(x,z):
    t=np.clip((np.abs(x)-43)/8,0,1); return M['DEPTH']-1.0+1.7*t*t*(3-2*t)
EDGE=3.6                # how round the back's edge is
def shell_body():
    n=len(rim); rings=[]
    # The face's edge: a slope of 1.8 over 3.4, rounded at both ends
    for y,d in [(0,2.9),(.12,2.35),(.45,1.75),(1.2,1.1),(2.2,.55),(3.4,.15),(4.4,0)]:
        rings.append((rim+inward*d,np.full(n,y)))
    rings.append((rim,np.full(n,PARTING)))
    for a in np.radians(np.linspace(0,90,10)):
        d=EDGE*(1-math.cos(a)); p=rim+inward*d
        rings.append((p,deep(p[:,0],p[:,1])-EDGE*(1-math.sin(a))))
    verts=[(x,FRONT+y,z) for p,ys in rings for (x,z),y in zip(p,ys)]
    faces=[tuple(range(n))]
    for k in range(len(rings)-1):
        for j in range(n):
            a=k*n+j; b=k*n+(j+1)%n; faces.append((a,a+n,b+n,b))
    # Inside the last ring: a grid of points, joined to it
    last=len(rings)-1; loop=rings[last][0]
    grid=[(x,z) for x in np.arange(-78,78.1,2.0) for z in np.arange(-36,36.1,3.0)]
    def inside(q):
        away=np.linalg.norm(loop-np.array(q),axis=1); i=np.argmin(away)
        return away[i]>1.0 and np.dot(np.array(q)-loop[i],inward[i])>0
    grid=[q for q in grid if inside(q)]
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

# L1 and R1 wrap round the top corners to 27 over the middle, .9 out; L2 and
# R2 beside them, 1.9 out at their inner end (the straight view). GUESS: how
# far in the keys go.
IN=3.4
K0,K1=M['DEPTH']/2-.6-M['SHOULDER_D']/2,M['DEPTH']/2-.6+M['SHOULDER_D']/2
turn=half[:90]
def s_at(test): return float(next(run[i] for i,q in enumerate(half) if test(q)))
S0=float(np.interp(M['L1_X']-M['L1_R'],[q[0] for q in half[:40]],run[:40]))
S1=s_at(lambda q: q[0]>70 and q[1]<27.0)
Z2=H/2                  # the top of the grip under L2
for prefix,side in [('L',-1),('R',1)]:
    cut(body,sweep('Shoulder pocket',lambda s:[(4,K0-.2),(4,K1+.2),(-IN-.3,K1+.2),(-IN-.3,K0-.2)],None,S0-.3,S1+.3,side,n=60,bevel=0))
    ob=sweep(prefix+'1',lambda s:[(.9,K0),(.9,K1),(-IN,K1),(-IN,K0)],plastic,S0,S1,side,n=48); polished(ob)
    a,b=side*(M['L2_X']-M['L2_R']),side*(M['L2_X']+M['L2_R'])
    cut(body,edgepiece(prefix+'2 pocket',abs(b-a)+.5,K1-K0+.4,9,.4,(a+b)/2,FRONT+(K0+K1)/2,None,Z2))
    verts=[(x,FRONT+y,z) for y in (K0,K1) for x,z in [(a,Z2-4.4),(a,Z2+1.8),(a+(b-a)*.12,Z2+1.9),(b,Z2+1.1),(b,Z2-4.4)]]
    faces=[(0,1,2,3,4),(9,8,7,6,5)]+[(i,i+5,(i+1)%5+5,(i+1)%5) for i in range(5)]
    ob=mesh(prefix+'2',verts,faces,plastic); consistent(ob)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    mod=ob.modifiers.new('Rounded','BEVEL'); mod.width=.4; mod.segments=3; mod.limit_method='ANGLE'; mod.angle_limit=math.radians(40)
    bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False); polished(ob)
    # Their names sunk in their tops, laid on them
    for n,s0 in [('1',S0+6.2),('2',0)]:
        ob=text(prefix+n+' marking',prefix+n,4.4,(0,0,0),sunk,(0,0,0))
        for v in ob.data.vertices:
            y=FRONT+(K0+K1)/2+v.co.y
            if n=='1': p,q=on_rim(s0+side*v.co.x,side); v.co=(p[0]-q[0]*.93,y,p[1]-q[1]*.93)
            else:
                x=side*M['L2_X']+v.co.x; t=(abs(x)-M['L2_X']+M['L2_R'])/(2*M['L2_R'])
                v.co=(x,y,Z2+1.93-.8*max(0,(t-.12)/.88))

# The seam round its sides, a hairline; not across the shoulders' pockets nor
# along the edges the keys and the ports are on
def seam_line():
    verts=[]; n=len(rim)
    for x,z in rim+inward*-.012:
        verts+=[(x,FRONT+PARTING-.09,z),(x,FRONT+PARTING+.09,z)]
    faces=[]
    for j in range(n):
        k=(j+1)%n; mx,mz=(rim[j]+rim[k])/2
        if mz>26 or (mz<0 and abs(mx)<67): continue
        faces.append((2*j,2*k,2*k+1,2*j+1))
    ob=mesh('Seam',verts,faces,seam); consistent(ob)
seam_line()

# The volume is one rocker, a groove between its halves
KEYS=[('POWER',M['POWER_X'],M['POWER_R']),('Reset key',M['RESET_X'],M['RESET_R']),
      ('Volume rocker',(M['VOLDN_X']+M['VOLUP_X'])/2,M['VOL_R']*2)]
KEY_BEDS=[(KEYS[0][1]-KEYS[0][2],KEYS[1][1]+KEYS[1][2]),(KEYS[2][1]-KEYS[2][2],KEYS[2][1]+KEYS[2][2])]
VOL_MARKS=(M['VOLDN_X'],M['VOLUP_X'])

# SELECT and START, round keys, the words moulded beside them; the light, a
# pinhole between START and the glass (the straight view)
for name,side in [('SELECT',-1),('START',1)]:
    x,z,r=side*M['SELSTART_X'],M['SELSTART_Z'],M['SELSTART_R']
    cut(body,cylinder(name+' bore',r+.35,3,(x,FRONT,z),None,bevel=0))
    cylinder(name+' socket',r+.33,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(name+' key',r,2.4,(x,FRONT+.05,z),plastic,bevel=.45)
    text(name+' word',name,2.3,(side*62.8,FRONT-.01,z),moulded)
cut(body,cylinder('Light bore',.7,1.2,(46.6,FRONT,30.3),None,bevel=0))
cylinder('Light',.68,.2,(46.6,FRONT+.35,30.3),light,bevel=0)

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

# The rocker's groove
mesh('Rocker groove',[((M['VOLDN_X']+M['VOLUP_X'])/2+a,KEYS_Y+b,TOP+RISE+.015) for a,b in [(-.2,-D/2+.2),(.2,-D/2+.2),(.2,D/2-.2),(-.2,D/2-.2)]],[(0,1,2,3)],sunk)

# The speakers' slots, one under each grip along the seam (the bottom edge's
# photo)
for side in (-1,1):
    x=side*M['GRILLE_X']
    z=float(np.interp(M['GRILLE_X'],[q[0] for q in half[::-1] if q[1]<-30],[q[1] for q in half[::-1] if q[1]<-30]))
    cut(body,edgepiece('Speaker slot',M['GRILLE_W'],.9,5,.44,x,FRONT+PARTING,None,z))
    edgepiece('Speaker floor',M['GRILLE_W']-.2,.8,.1,.35,x,FRONT+PARTING,black,z+1.9)

# The back is plain: four screws in deep recesses (the back photo)
for x,z in [(-48.2,23.8),(48.2,23.8),(-48.2,-26.4),(48.2,-26.4)]:
    y=FRONT+float(deep(x,z))
    cut(body,cylinder('Screw recess',2.3,3.6,(x,y,z),None,bevel=0))
    cylinder('Screw',1.8,.4,(x,y-1.6,z),silver,bevel=.15)
    cylinder('Screw socket',.8,.1,(x,y-1.38,z),black,bevel=0)

polished(body)
for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('R46H',None); scene.collection.objects.link(root)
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
camdata.type='ORTHO'; camdata.ortho_scale=194
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'r46h.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/r46h.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
            scene.render.resolution_x=1800; scene.render.resolution_y=300; camdata.ortho_scale=194
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=1800; scene.render.resolution_y=900; camdata.ortho_scale=194
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 109 mm over its 960 px is 8.807
    # px a millimetre, so 1640 px is 186.2 mm across and 880 px 99.9 high
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1640*109/960)
    scene.render.resolution_x=1640; scene.render.resolution_y=880
    scene.render.film_transparent=True
    picture=os.environ.get('R46H_SCREEN', str(ROOT/'res/readme/r46h/systems.png'))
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
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r46h-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/r46h-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/r46h/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/r46h/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r46h-music.png'))
print('R46H asset:',ROOT/'design/handhelds/models/r46h.glb')
