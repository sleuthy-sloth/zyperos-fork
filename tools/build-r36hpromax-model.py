#!/usr/bin/env python3
"""Build the R36H Pro Max in Blender, beside the R36S.

blender --background --python tools/build-r36hpromax-model.py -- [--render]

Source dimensions: its listings ("about 172 x 83 mm", a 4.2 in 4:3 screen)
and the places src/device/r36hpromax_measures.h gives the launcher's own
drawing of it, read off the maker's six straight views at the listings'
width; this file reads them from there. What only the model needs (the
grips' depth, the vents, the speakers' slots, the corner keys' own shape) is
below, from the same views, and a purple one's picture at an angle. The
pictures are reference only: nothing is traced from them, and no maker's
mark is on the model. This is a visual reconstruction, not CAD or a
printable part.

Every number below marked GUESS was not measured: read off a picture at an
angle, or picked to look right. A measured number replaces a GUESS here and
in r36hpromax_measures.h.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/r36hpromax-model/; the
deployment asset goes in design/handhelds/models/r36hpromax.glb. --render also draws the
poster and its thumbnail in the Pixel 2 poster's pose and scale (8.807 px a
millimetre), with the R36H Pro Max's home (res/readme/r36hpromax/systems.png)
on its screen, or R36HPROMAX_SCREEN, and the music section's picture, its Now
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
OUT = ROOT / 'build/r36hpromax-model'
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
# The white one of the maker's straight views: a white plastic shell, red keys,
# sticks and shoulders, light grey round the sticks. Plastic, so no metal: a
# satin finish under a light clear coat.
shell = coated(material('White plastic shell', os.environ.get('R36HPROMAX_SHELL','e9e9ee'), 0, .42), .3)
plastic = coated(material('Red plastic keys', os.environ.get('R36HPROMAX_KEYS','9a0a10'), 0, .32), .6, .1)
rubber = material('Stick caps', os.environ.get('R36HPROMAX_KEYS','9a0a10'), 0, .6)
base = material('Stick bases', 'c3c4ca', 0, .5)
seam = material('Seams', 'a9aab2', 0, .6)
moulded = material('Moulded words', 'c2c3ca', 0, .5)
marks = {'A': material('A letter','ff8f80',0,.45), 'B': material('B letter','f2b632',0,.45),
         'X': material('X letter','5f78e8',0,.45), 'Y': material('Y letter','d6cf52',0,.45)}
light = material('Light', '3b1512', 0, .3)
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

# The measures (src/device/r36hpromax_measures.h), from the body's middle
M={k:float(v) for k,v in re.findall(r'^#define R36HPROMAX_(\w+)\s+(-?[\d.]+)f',
                                    (ROOT/'src/device/r36hpromax_measures.h').read_text(encoding='utf-8'),re.M)}
W,H=M['BODY_W'],M['BODY_H']
FRONT=-M['DEPTH']/2     # the face; a depth below is behind it
PARTING=7.6             # the seam round its sides, from the face

# Its outline, the right half from the top's middle to the bottom's: the flat
# top edge, a corner, a side that bows out to its widest a little under the
# middle, a rounder grip corner, the flat bottom edge
def right_half():
    top,low=M['CORNER'],M['GRIP_CORNER']
    cx,cz=56.3,H/2-top
    pts=[(x,H/2) for x in np.linspace(0,cx,20)[:-1]]
    pts+=[(cx+top*math.cos(a),cz+top*math.sin(a)) for a in np.radians(np.linspace(90,20,26))]
    def side(p,q,sp,sq,n):
        # A Hermite along z from p to q, sp and sq its dx/dz there
        dz=q[1]-p[1]; out=[]
        for t in np.linspace(0,1,n+1)[1:]:
            h=(2*t**3-3*t**2+1,t**3-2*t**2+t,-2*t**3+3*t**2,t**3-t**2)
            out.append((h[0]*p[0]+h[1]*sp*dz+h[2]*q[0]+h[3]*sq*dz,p[1]+t*dz))
        return out
    wide=(W/2,-5.0)
    pts+=side(pts[-1],wide,-math.tan(math.radians(20)),0,14)
    gx,gz=63.46,-H/2+low
    foot=(gx+low*math.cos(math.radians(-12)),gz+low*math.sin(math.radians(-12)))
    pts+=side(wide,foot,0,math.tan(math.radians(12)),10)
    pts+=[(gx+low*math.cos(a),gz+low*math.sin(a)) for a in np.radians(np.linspace(-12,-90,24))[1:]]
    pts+=[(x,-H/2) for x in np.linspace(gx,0,20)[1:]]
    return pts
half=right_half()
rim=np.array(half+[(-x,z) for x,z in reversed(half[1:-1])])[::-1]   # counterclockwise
step=np.roll(rim,-1,0)-np.roll(rim,1,0)
step/=np.linalg.norm(step,axis=1)[:,None]
inward=np.stack([-step[:,1],step[:,0]],1)

# How deep it is, from the face: 17.0 in the middle, and at the grips a swell
# under each hand (the views from the top, the bottom and the sides, read
# point by point), smoothed
def smoothed(xs,ys,lo,hi,sigma=2.0):
    t=np.arange(lo-12,hi+12,.25); v=np.interp(t,xs,ys)
    k=np.exp(-.5*(np.arange(-40,41)*.25/sigma)**2); k/=k.sum()
    v=np.convolve(np.pad(v,40,mode='edge'),k,'valid')
    return lambda q: np.interp(q,t,v)
across=smoothed([47,49,54.5,60,66,70],[0,0,.33,.62,.87,1],0,90)
along=smoothed([-40,-30,-23,-17,-8,1,10,17,24,29,33],[7.6,7.7,7.7,6.9,4.9,3.2,1.8,1.8,2.9,5.0,5.2],-40,40)
def deep(x,z): return M['DEPTH']+across(np.abs(x))*along(z)
def edge_round(x,z):
    # How round the back's edge is: 3 on the thin part, up to 15 at the grips
    return np.minimum(3+12*across(np.abs(x)),deep(x,z)-PARTING-.1)
def back(x,z,d):
    """The back's depth at (x, z), d in from the outline"""
    full=deep(x,z); r=edge_round(x,z); t=np.clip(r-d,0,None)
    return full-r+np.sqrt(np.clip(r*r-t*t,0,None))

def shell_body():
    n=len(rim); rings=[]
    f=2.5   # the front edge's round
    for a in np.radians(np.linspace(0,90,7)):
        d=f*(1-math.sin(a)); y=f*(1-math.cos(a))
        rings.append((rim+inward*d,np.full(n,y)))
    rings.append((rim,np.full(n,PARTING)))
    for d in (0,.08,.3,.7,1.2,1.8,2.5,3.2,4.2,5.4,6.8,8.4,10.2,12.2,14.4,16.6):
        p=rim+inward*d; rings.append((p,back(p[:,0],p[:,1],d)))
    verts=[(x,FRONT+y,z) for p,ys in rings for (x,z),y in zip(p,ys)]
    faces=[tuple(range(n))]
    for k in range(len(rings)-1):
        for j in range(n):
            a=k*n+j; b=k*n+(j+1)%n; faces.append((a,a+n,b+n,b))
    # Inside the last ring: a grid of points, joined to it
    last=len(rings)-1; loop=rings[last][0]
    grid=[(x,z) for x in np.arange(-70,70.1,2.0) for z in np.arange(-24,24.1,2.0)]
    def inside(q):
        d=np.sum((np.array(q)-loop)*inward,1)
        return np.min(np.linalg.norm(loop-np.array(q),axis=1))>1.2 and d[np.argmin(np.linalg.norm(loop-np.array(q),axis=1))]>0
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
    h=np.array(half); p=np.array([np.interp(s,run,h[:,0]),np.interp(s,run,h[:,1])])
    a=np.array([np.interp(s-.6,run,h[:,0]),np.interp(s-.6,run,h[:,1])]); b=np.array([np.interp(s+.6,run,h[:,0]),np.interp(s+.6,run,h[:,1])])
    t=(b-a)/np.linalg.norm(b-a); q=np.array([t[1],-t[0]])   # in
    return np.array([side*p[0],p[1]]),np.array([side*q[0],q[1]])
def s_at_x(x): return float(np.interp(x,[p[0] for p in half[:46]],run[:46]))
S0=s_at_x(M['SHOULDER_X']-M['SHOULDER_R']); S1=s_at_x(M['SHOULDER_X']+M['SHOULDER_R'])
def sweep(name,section,mat,s0=S0,s1=S1,side=1,n=30,bevel=.5):
    """A bar round a corner: section(s) its loop of (out of the edge, depth)"""
    verts=[]; stations=np.linspace(s0,s1,n+1)
    for s in stations:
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

# L1 and R1 round the top corners, 0.9 proud, and L2 and R2 behind them, a
# strip of L2's own between; L2 falls away 3.3 to its back and is about 8
# across there, round at its ends (the back view, the top view). GUESS: the
# strip's height, how far in the keys go.
IN=8.0
RISE=M['SHOULDER_RISE']
L1A,L1B,L2A,L2B=M['L1_Y0'],M['L1_Y1'],M['L2_Y0'],M['L2_Y1']
def l2_end(s):
    t=min(max(min(s-S0,S1-s)/7.0,0),1)
    return L2A+(L2B-L2A)*(.18+.82*(1-(1-t)**2.6)**(1/2.6)),t
def pocket(s):
    # As deep as L2 at its ends, where the case wraps round it
    end,t=l2_end(s); y=end+.4+7*t
    return [(4,L1A-.25),(4,y),(-IN-.35,y),(-IN-.35,L1A-.25)]
def l2_section(s):
    end,_=l2_end(s)
    out=[]
    for u in np.linspace(0,1,9):
        y=L2A+(end-L2A)*u*.86; v=(y-L2A)/(L2B-L2A)
        out.append((RISE-.4-3.3*v**1.6,y))
    o0,y0=out[-1]; r=min(2.6,end-y0)
    for a in np.radians(np.linspace(18,90,6)): out.append((o0-3.0*(1-math.cos(a)),y0+(end-y0)*math.sin(a)))
    return out+[(-IN,end),(-IN,L2A)]
for prefix,side in [('L',-1),('R',1)]:
    cut(body,sweep('Shoulder pocket',pocket,None,S0-.35,S1+.35,side,n=60,bevel=0))
    ob=sweep(prefix+'1',lambda s:[(RISE,L1A),(RISE,L1B),(-IN,L1B),(-IN,L1A)],plastic,side=side); polished(ob)
    ob=sweep(prefix+'2 strip',lambda s:[(RISE-.35,L1B+.2),(RISE-.35,L2A),(-IN,L2A),(-IN,L1B+.2)],plastic,S0+.2,S1-.2,side,bevel=.25); polished(ob)
    ob=sweep(prefix+'2',l2_section,plastic,S0+.4,S1-.4,side,n=44,bevel=.3); polished(ob,50)
    # Their names moulded on their tops, laid on the curve: a letter's height
    # along the depth, its width along the edge
    for n,y0,size in [('1',(L1A+L1B)/2,2.4),('2',L2A+4.6,2.8)]:
        ob=text(prefix+n+' marking',prefix+n,size,(0,0,0),rubber,(0,0,0))
        for v in ob.data.vertices:
            y=y0+v.co.y; out=RISE if n=='1' else RISE-.4-3.3*max(0,(y-L2A)/(L2B-L2A))**1.6
            p,q=on_rim(S0+14+side*v.co.x,side)
            v.co=(p[0]-q[0]*(out+.06),FRONT+y,p[1]-q[1]*(out+.06))
        consistent(ob)
        if sum((poly.normal.z*poly.area for poly in ob.data.polygons))<0: ob.data.flip_normals()

# The seam round its sides, a hairline; not across the shoulders' pockets,
# nor along the edges the keys and the ports are on
def seam_line():
    verts=[]; n=len(rim)
    for x,z in rim+inward*-.012:
        verts+=[(x,FRONT+PARTING-.09,z),(x,FRONT+PARTING+.09,z)]
    faces=[]
    for j in range(n):
        k=(j+1)%n; mx,mz=(rim[j]+rim[k])/2
        if mz>21.5 or abs(mx)<46: continue
        faces.append((2*j,2*k,2*k+1,2*j+1))
    ob=mesh('Seam',verts,faces,seam); consistent(ob)
seam_line()

# The knurl under each hand: small pyramids on the grip's side and back,
# from 10 over the middle to 31 under it, fading out at its ends (the side
# and back views). GUESS: their pitch and height.
def knurl():
    pitch=1.75; verts=[]; faces=[]
    h=np.array(half); s_top=float(np.interp(-10.0,-h[26:,1],run[26:])); s_low=float(np.interp(31.0,-h[26:,1],run[26:]))
    ds=np.linspace(0,26,521)
    def surf(s,side):
        p,q=on_rim(s,side); path=p[None]+q[None]*ds[:,None]
        y=back(path[:,0],path[:,1],ds)
        pts=np.stack([path[:,0],FRONT+y,path[:,1]],1)
        arc=np.concatenate([[0],np.cumsum(np.linalg.norm(np.diff(pts,axis=0),axis=1))])+float(y[0])-PARTING
        return lambda a: np.array([np.interp(a,arc,pts[:,i]) for i in range(3)])
    rows=int((s_low-s_top)/pitch); cols=11
    for side in (-1,1):
        lines=[surf(s_top+pitch*i,side) for i in range(rows+1)]
        for i in range(rows):
            for j in range(cols):
                a0=6.3+pitch*j; c=[lines[i](a0),lines[i+1](a0),lines[i+1](a0+pitch),lines[i](a0+pitch)]
                normal=np.cross(c[2]-c[0],c[3]-c[1]); normal/=np.linalg.norm(normal)
                if normal[1]<0 : normal=-normal
                if abs(normal[1])<.05 and normal[0]*side<0: normal=-normal
                fade=min(1,(i+1)/4,(rows-i)/4,(cols-j)/4,(j+1)/2)
                k=len(verts); mid=sum(c)/4
                verts+=[tuple(v-normal*.03) for v in c]+[tuple(mid+normal*.42*fade)]
                faces+=[(k,k+1,k+4),(k+1,k+2,k+4),(k+2,k+3,k+4),(k+3,k,k+4)]
    ob=mesh('Grip knurl',verts,faces,shell)
    for p in ob.data.polygons:
        c=p.center; p.use_smooth=False
        if p.normal.y<0 and p.normal.x*c.x<0: p.flip()
knurl()

# The glass, 90.6 x 70.1, 1.7 over the middle
gw,gh,gx,gz=M['GLASS_W'],M['GLASS_H'],0.0,M['GLASS_Z']
cut(body,rounded('Glass recess cutter',gw+.1,gh+.1,1.0,(.9,.9),(gx,FRONT,gz),None))
rounded('Black glass',gw,gh,.5,(.85,.85),(gx,FRONT+.3,gz),glass,.08)
# The lit screen, 4.2 in at 4:3, centred in the glass. A separate named mesh,
# so site/pixel2.js can draw the launcher on it.
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh=M['SCREEN_W'],M['SCREEN_H']; sy=FRONT+.04
screen=mesh('Screen',[(gx-sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz-sh/2),(gx+sw/2,sy,gz+sh/2),(gx-sw/2,sy,gz+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad, level with A B X Y
dx,dz=-M['KEYS_X'],M['ROW_HI_Z']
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
crossmesh('D-pad',DPAD_HALF,DPAD_ARM,FRONT-1.4,FRONT+1.3,plastic,.7)
cylinder('D-pad pivot',2.2,.3,(dx,FRONT-1.45,dz),plastic,bevel=.08)
for i in range(4):
    a=i*math.pi/2; pts=[(-1.2,6.8),(1.2,6.8),(0,8.6)]
    verts=[(dx+x*math.cos(a)-z*math.sin(a),FRONT-1.42,dz+x*math.sin(a)+z*math.cos(a)) for x,z in pts]
    mesh('D-pad arrow %d'%i,verts,[(0,1,2)],rubber)


# A B X Y about their middle, A right, B bottom, X top, Y left, each letter
# in a colour of its own
kx,kz,kd,kr=M['KEYS_X'],M['ROW_HI_Z'],M['FACE_D'],M['FACE_R']
for label,x,z in [('A',kx+kd,kz),('B',kx,kz-kd),('X',kx,kz+kd),('Y',kx-kd,kz)]:
    cut(body,cylinder(label+' bore',kr+.4,3,(x,FRONT,z),None,bevel=0))
    cylinder(label+' socket',kr+.38,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(label+' key',kr,2.9,(x,FRONT-.2,z),plastic,bevel=.55)
    text(label+' marking',label,3.9,(x,FRONT-1.66,z),marks[label])

# SELECT and START, round keys beside the glass's top corners. GUESS: the
# marks on them, a square and a triangle
for name,x in [('SELECT',-M['SELSTART_X']),('START',M['SELSTART_X'])]:
    z,r=M['SELSTART_Z'],M['SELSTART_R']
    cut(body,cylinder(name+' bore',r+.35,3,(x,FRONT,z),None,bevel=0))
    cylinder(name+' socket',r+.33,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(name+' key',r,2.4,(x,FRONT+.05,z),plastic,bevel=.45)
    y=FRONT-1.16
    if name=='SELECT': mesh(name+' marking',[(x+a,y,z+b) for a,b in [(-.8,-.8),(.8,-.8),(.8,.8),(-.8,.8)]],[(0,1,2,3)],rubber)
    else: mesh(name+' marking',[(x+a,y,z+b) for a,b in [(-.7,-.95),(1.05,0),(-.7,.95)]],[(0,1,2)],rubber)

# The speakers' slots, five under each stick, leaning; a dark floor behind
holes=[]
for side in (-1,1):
    for j in range(5):
        x=side*(M['SLOTS_X']+(j-2)*M['SLOT_STEP'])
        ob=rounded('Speaker slot',M['SLOT_W'],math.hypot(M['SLOT_H'],M['SLOT_LEAN']),3,M['SLOT_W']/2-.01,(0,0,0),None)
        ob.rotation_euler=(0,side*math.atan2(M['SLOT_LEAN'],M['SLOT_H']),0); ob.location=(x,FRONT,M['SLOTS_Z'])
        holes.append(ob)
    rounded('Speaker floor',14.5,4.4,.1,.6,(side*M['SLOTS_X'],FRONT+1.3,M['SLOTS_Z']),black)
cut(body,joined('Speaker cutter',holes))
# The light, a pinhole beside the glass
cut(body,cylinder('Light bore',M['LIGHT_R'],1.2,(M['LIGHT_X'],FRONT,M['LIGHT_Z']),None,bevel=0))
cylinder('Light',M['LIGHT_R']-.02,.2,(M['LIGHT_X'],FRONT+.35,M['LIGHT_Z']),light,bevel=0)

# The sticks: a light grey well 22.2 across, a low collar in it, and a cap
# with a raised rim and a dished top, 3.4 out of the face.
# GUESS: the well's depth, the collar's height and the dish.
def switch_stick(name,x,z,well_r,cap_r,out,cap_mat,collar_mat):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+.2,z))
    collar=bpy.context.object; collar.name=name+' stick collar'
    collar.scale=(well_r,out*.4,well_r)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for poly in collar.data.polygons: poly.use_smooth=True
    collar.data.materials.append(collar_mat); objects.append(collar); collar.select_set(False)
    cylinder(name+' stick shaft',cap_r*.4,out,(x,FRONT-out/2,z),plastic,bevel=0)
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
    x,z,well,cap_r=side*M['KEYS_X'],M['ROW_LO_Z'],M['STICK_WELL'],M['STICK_CAP']
    cut(body,cylinder('Stick well',well,3.2,(x,FRONT,z),None,bevel=0))
    cylinder('Stick base',well-.02,.3,(x,FRONT+1.4,z),base,bevel=.05)
    switch_stick(('Left','Right')[side>0],x,z,9.4,cap_r,M['STICK_OUT'],rubber,base)

# The top edge's keys, across the middle of the thin part: POWER and the
# reset key in one shallow bed, VOL- and VOL+ in another, FN in its own
MID=0.0   # half its 17.0
def edgepiece(name,w,h,depth,r,x,y,mat,z):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.3,depth/3) if mat else 0)
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,y,z)
    return ob
TOP=H/2
D=M['PILL_D']
for a,b in [(M['POWER_X']-M['POWER_R'],M['RESET_X']+M['RESET_R']),(M['VOLDN_X']-M['VOL_R'],M['VOLUP_X']+M['VOL_R']),
            (M['FN_X']-M['FN_R'],M['FN_X']+M['FN_R'])]:
    tall=min(D,b-a)+1.9
    cut(body,edgepiece('Key bed',b-a+1.9,tall,.7,tall/2-.01,(a+b)/2,MID,None,TOP))
for name,x,r in [('POWER','POWER_X','POWER_R'),('Reset key','RESET_X','RESET_R'),('VOL-','VOLDN_X','VOL_R'),
                 ('VOL+','VOLUP_X','VOL_R'),('FN','FN_X','FN_R')]:
    x,r=M[x],M[r]; h=min(D,2*r)
    cut(body,edgepiece(name+' bore',2*r+.4,h+.4,3,h/2+.19,x,MID,None,TOP))
    edgepiece(name+' socket',2*r+.38,h+.38,.2,h/2+.17,x,MID,black,TOP-1.3)
    edgepiece(name,2*r,h,1.3+M['PILL_RISE'],h/2-.01,x,MID,plastic,TOP+(M['PILL_RISE']-1.3)/2)
# GUESS: the marks' size
mz=TOP+M['PILL_RISE']+.02
def bar(name,x,w,h): mesh(name,[(x-w/2,MID-h/2,mz),(x+w/2,MID-h/2,mz),(x+w/2,MID+h/2,mz),(x-w/2,MID+h/2,mz)],[(0,1,2,3)],rubber)
bar('VOL- mark',M['VOLDN_X'],1.7,.35); bar('VOL+ mark',M['VOLUP_X'],1.7,.35); bar('VOL+ upright',M['VOLUP_X'],.35,1.7)

# The bottom edge: DC, TF1-OS, the jack, TF2-GAME and OTG on a plate of
# their own, 90 x 10
LOW=-H/2
PLATE=FRONT+7.2
cut(body,edgepiece('Port plate line',90.0,10.0,.24,3.5,0,PLATE,None,LOW))
edgepiece('Port plate',89.6,9.6,.5,3.3,0,PLATE,shell,LOW+.27)
plate=objects[-1]
def through(ob_name,make):
    cut(body,make(ob_name)); cut(plate,make(ob_name))
for name,x in [('DC',M['DC_X']),('OTG',M['OTG_X'])]:
    w,h=M['USBC_W'],M['USBC_H']
    through(name+' cutter',lambda n: edgepiece(n,w-.1,h,3,h/2-.05,x,0,None,LOW))
    usb=edgepiece(name+' rim',w+.4,h+.5,.22,h/2+.2,x,0,silver,LOW-.02)
    cut(usb,edgepiece(name+' rim hole',w-.2,h-.1,1,h/2-.1,x,0,None,LOW))
    edgepiece(name+' interior',w-.2,h-.1,.1,h/2-.1,x,0,black,LOW+1.2)
    edgepiece(name+' tongue',6.4,.7,.2,.2,x,0,silver,LOW+.6)
for name,x in [('TF1',M['TF1_X']),('TF2',M['TF2_X'])]:
    through(name+' cutter',lambda n: edgepiece(n,M['TF_W'],M['TF_H'],3,.5,x,0,None,LOW))
    edgepiece(name+' interior',M['TF_W']-.1,M['TF_H']-.1,.1,.45,x,0,black,LOW+1.2)
r=M['JACK_D']/2
through('Jack cutout',lambda n: cylinder(n,1.8,3,(M['JACK_X'],0,LOW),None,'Z',0))
jack=cylinder('Jack rim',r,.2,(M['JACK_X'],0,LOW-.02),black,'Z',.06)
cut(jack,cylinder('Jack rim hole',1.75,1,(M['JACK_X'],0,LOW),None,'Z',0))
cylinder('Jack interior',1.75,.1,(M['JACK_X'],0,LOW+1.3),black,'Z',0)
for word,x in [('DC',M['DC_X']),('TF1-OS',M['TF1_X']),('TF2-GAME',M['TF2_X']),('OTG',M['OTG_X'])]:
    text(word+' word',word,1.6,(x,FRONT+4.6,LOW-.0),moulded,(math.pi,0,0))

# The back: thirty vents under the top edge, 2.5 apart; four screws; and a
# shallow band of triangles, three rows of them, each side a short groove
BACK=FRONT+M['DEPTH']
vents=[rounded('Vent',.85,2.9,3,.42,(-36.2+2.5*i,BACK,34.2),None) for i in range(30)]
cut(body,joined('Vent cutter',vents))
rounded('Vent floor',74.5,3.4,.1,.6,(.05,BACK-1.3,34.2),black)
grooves=[]
side_l,row=6.18,5.35; long=3.0
def groove(x,z,deg):
    ob=rounded('Groove',long,.8,.8,.39,(0,0,0),None)
    ob.rotation_euler=(0,math.radians(deg),0); ob.location=(x,BACK,z); grooves.append(ob)
z0=17.2
points=[]
for k in range(4):
    # The points of a row, its edges flat between them, and to the next row's
    count,left=[(14,-6.5),(15,-7.0),(14,-6.5),(13,-6.0)][k]
    points.append([((left+i)*side_l,z0-k*row) for i in range(count)])
for k,pts in enumerate(points):
    for (x,z),(x2,_) in zip(pts,pts[1:]): groove((x+x2)/2,z,0)
    if k<3:
        for x,z in pts:
            for x2,z2 in points[k+1]:
                if abs(abs(x2-x)-side_l/2)<.1: groove((x+x2)/2,(z+z2)/2,math.degrees(math.atan2(z-z2,x2-x)))
cut(body,joined('Groove cutter',grooves))
for x,z in [(-48.0,33.2),(48.0,33.2),(-47.1,-25.5),(47.1,-25.5)]:
    y=FRONT+float(deep(x,z))
    cut(body,cylinder('Screw recess',2.0,2.4,(x,y,z),None,bevel=0))
    cylinder('Screw',1.7,.4,(x,y-1.0,z),silver,bevel=.15)
    cylinder('Screw socket',.8,.1,(x,y-.78,z),black,bevel=0)

polished(body)
for ob in objects:
    if ob.type=='MESH' and ob.name!='Grip knurl': normals(ob)

root=bpy.data.objects.new('R36HPROMAX',None); scene.collection.objects.link(root)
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
camdata.type='ORTHO'; camdata.ortho_scale=204
camera.location=(0,-220,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'r36hpromax.blend'))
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
bpy.ops.export_scene.gltf(filepath=str(ROOT/'design/handhelds/models/r36hpromax.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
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
            scene.render.resolution_x=1800; scene.render.resolution_y=300; camdata.ortho_scale=204
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=1800; scene.render.resolution_y=900; camdata.ortho_scale=204
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 109 mm over its 960 px is 8.807
    # px a millimetre, so 1720 px is 195.3 mm across and 880 px 99.9 high
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    perspective(1720*109/960)
    scene.render.resolution_x=1720; scene.render.resolution_y=880
    scene.render.film_transparent=True
    picture=os.environ.get('R36HPROMAX_SCREEN', str(ROOT/'res/readme/r36hpromax/systems.png'))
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
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36hpromax-poster.webp'))
    settings.file_format,settings.color_mode,settings.quality=was
    thumb=bpy.data.images.load(str(OUT/'hero.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'design/handhelds/models/r36hpromax-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing in the Cassette look
    # (res/readme/r36hpromax/nowplaying-cassette.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/r36hpromax/nowplaying-cassette.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'design/handhelds/models/r36hpromax-music.png'))
print('R36H Pro Max asset:',ROOT/'design/handhelds/models/r36hpromax.glb')
