#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the BatleXP G350 in Blender, beside the Pixel 2, Brick and R36S.

blender --background --python tools/build-g350-model.py -- [--render]

Source dimensions: the maker's published outline (81 wide x 128 tall x 22 deep
mm) and the key places src/device/g350_model.c draws the launcher's own G350
with, measured on orthographic six-view product images (4.0 px/mm straight-on
front, 1.61 px/mm sides, back, top and bottom; docs/devices/g350.md). The
images are reference only: nothing is traced from them, and no maker's mark or
vendor logo is on the model. This is a visual reconstruction, not CAD or a
printable part.

Every number below marked GUESS was not measured on the orthographic images
(depth of recesses, bevel radii, internal clearances) and picked to match the
reference visually; caliper measurements on a real unit replace any GUESS here
and in src/device/g350_model.c.

Blender coordinates, as design/tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin. glTF export converts to
y-up. The editable .blend and review renders go in build/g350-model/; the
deployment asset goes in design/handhelds/models/g350.glb. --render also draws the poster
and its thumbnail in the Pixel 2 poster's pose and scale (8.807 px a
millimetre), with the G350's home (res/readme/g350/systems.png, or G350_SCREEN,
falling back to res/readme/systems.png) on its screen, and the music section's
picture, its Now Playing on the screen.
"""
import math
import os
import sys
from pathlib import Path
import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import model_shoulders   # the R36S family's shoulder keys
OUT = ROOT / 'build/g350-model'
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
    rgb = tuple(linear(int(color[i:i+2], 16) / 255) for i in (0, 2, 4))
    p.inputs['Base Color'].default_value = (*rgb, 1)
    p.inputs['Metallic'].default_value = metal
    p.inputs['Roughness'].default_value = rough
    m.diffuse_color = (*rgb, 1)
    return m


def coated(m, weight=.4, rough=.14):
    p = m.node_tree.nodes.get('Principled BSDF')
    p.inputs['Coat Weight'].default_value = weight
    p.inputs['Coat Roughness'].default_value = rough
    return m


# The DMG Retro Grey BatleXP G350 of the reference images: warm grey plastic
# shell (#c5bdb3 on the flat face under studio lighting), dark charcoal D-pad,
# M, SELECT, START, side keys, sticks and shoulder paddles, glossy black X and
# Y caps, glossy DMG burgundy A and B caps, crisp white cap letters.
shell = coated(material('Grey plastic shell', os.environ.get('G350_SHELL', 'a59c90'), 0, .44), .25, .18)
plate = material('Back spec plate', 'beb8af', 0, .50)
dark_btn = coated(material('Dark grey controls', '2b2d30', 0, .36), .30, .15)
cap_black = coated(material('Black face buttons', '0c0d0f', 0, .20), .80, .06)
cap_burgundy = coated(material('Burgundy face buttons', '681a41', 0, .24), .65, .08)
white_letter = material('White button letters', 'f0f0ec', 0, .35)
rubber = material('Stick caps', '27292d', 0, .68)
collar_mat = material('Stick collars', '1b1d20', 0, .58)
printed = material('Printed markings', '484642', 0, .50)
dpad_arrow = material('D-pad arrows', '1d1f22', 0, .45)
black = material('Port and socket interiors', '0b0c10', 0, .75)
silver = material('Steel port rims', 'b9bfc0', .9, .24)
glass = material('Black glass', '07080b', .05, .12)
led_lens = coated(material('Status LED lenses', '6d7b6f', 0, .25), .6, .10)


# Rounded rectangles in x/z, counterclockwise: TR, TL, BL, BR.
# Radii: scalar, (top, bottom), or (tr, tl, bl, br).
def outline(w, h, r, n=8):
    pts = []
    if isinstance(r, tuple) and len(r) == 4:
        tr, tl, bl, br = r
    elif isinstance(r, tuple):
        tr = tl = r[0]
        bl = br = r[1]
    else:
        tr = tl = bl = br = r
    for cx, cz, start, radius in [
        (w / 2 - tr, h / 2 - tr, 0, tr),
        (-w / 2 + tl, h / 2 - tl, 90, tl),
        (-w / 2 + bl, -h / 2 + bl, 180, bl),
        (w / 2 - br, -h / 2 + br, 270, br),
    ]:
        for j in range(n + 1):
            a = math.radians(start + j * 90 / n)
            pts.append((cx + radius * math.cos(a), cz + radius * math.sin(a)))
    return pts


def mesh(name, verts, faces, mat):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    ob = bpy.data.objects.new(name, me)
    scene.collection.objects.link(ob)
    if mat:
        me.materials.append(mat)
    objects.append(ob)
    return ob


def consistent(ob):
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode='OBJECT')
    ob.select_set(False)


def normals(ob):
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    mod = ob.modifiers.new('Weighted corner normals', 'WEIGHTED_NORMAL')
    mod.keep_sharp = True
    mod.weight = 50
    bpy.ops.object.modifier_apply(modifier=mod.name)
    ob.select_set(False)


def profile(name, rings, mat, cx=0, cz=0, n=8):
    # Each ring is (depth y, width, height, corner radius/tuple).
    verts = []
    for y, w, h, r in rings:
        verts.extend((x + cx, y, z + cz) for x, z in outline(w, h, r, n=n))
    m = len(verts) // len(rings)
    faces = [tuple(reversed(range(m))), tuple(range((len(rings) - 1) * m, len(rings) * m))]
    for k in range(len(rings) - 1):
        for j in range(m):
            a = k * m + j
            b = k * m + (j + 1) % m
            faces.append((a, b, b + m, a + m))
    ob = mesh(name, verts, faces, mat)
    consistent(ob)
    return ob


def shrink_r(r, b):
    if isinstance(r, tuple):
        return tuple(max(.05, radius - b) for radius in r)
    return max(.05, r - b)


def rounded(name, w, h, depth, r, loc, mat, bevel=0, rot_xz=0.0):
    x, y, z = loc
    if bevel:
        min_r = min(r) if isinstance(r, tuple) else r
        b = min(bevel, depth / 3, min_r / 2)
        inset = shrink_r(r, b)
        rings = [(-depth / 2, w - 2 * b, h - 2 * b, inset),
                 (-depth / 2 + b, w, h, r),
                 (depth / 2 - b, w, h, r),
                 (depth / 2, w - 2 * b, h - 2 * b, inset)]
    else:
        rings = [(-depth / 2, w, h, r), (depth / 2, w, h, r)]
    if rot_xz == 0.0:
        return profile(name, [(yy + y, ww, hh, rr) for yy, ww, hh, rr in rings], mat, x, z)
    ca, sa = math.cos(rot_xz), math.sin(rot_xz)
    verts = []
    for yy, ww, hh, rr in rings:
        for px, pz in outline(ww, hh, rr):
            verts.append((x + px * ca - pz * sa, y + yy, z + px * sa + pz * ca))
    m = len(verts) // len(rings)
    faces = [tuple(reversed(range(m))), tuple(range((len(rings) - 1) * m, len(rings) * m))]
    for k in range(len(rings) - 1):
        for j in range(m):
            a = k * m + j
            b = k * m + (j + 1) % m
            faces.append((a, b, b + m, a + m))
    ob = mesh(name, verts, faces, mat)
    consistent(ob)
    return ob


def cut(ob, cutter):
    bpy.context.view_layer.objects.active = ob
    mod = ob.modifiers.new('Cut', 'BOOLEAN')
    mod.operation = 'DIFFERENCE'
    mod.solver = 'EXACT'
    mod.object = cutter
    bpy.ops.object.modifier_apply(modifier=mod.name)
    if cutter in objects:
        objects.remove(cutter)
    bpy.data.objects.remove(cutter, do_unlink=True)


def joined(name, parts):
    bpy.ops.object.select_all(action='DESELECT')
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    for p in parts[1:]:
        if p in objects:
            objects.remove(p)
    parts[0].name = name
    parts[0].select_set(False)
    return parts[0]


def text(name, body, size, loc, mat, rot=(math.pi / 2, 0, 0), tilt_xz=0.0):
    curve = bpy.data.curves.new(name, 'FONT')
    curve.body = body
    curve.size = size
    curve.align_x = 'CENTER'
    curve.align_y = 'CENTER'
    curve.resolution_u = 3
    ob = bpy.data.objects.new(name, curve)
    scene.collection.objects.link(ob)
    if tilt_xz != 0.0:
        ob.matrix_world = (Matrix.Translation(loc)
                           @ Matrix.Rotation(-tilt_xz, 4, 'Y')
                           @ Matrix.Rotation(math.pi / 2, 4, 'X'))
    else:
        ob.location = loc
        ob.rotation_euler = rot
    curve.materials.append(mat)
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.convert(target='MESH')
    ob.select_set(False)
    objects.append(ob)
    return ob


def cylinder(name, r, depth, loc, mat, axis='Y', bevel=.12, verts=48):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth, location=loc)
    ob = bpy.context.object
    ob.name = name
    if axis == 'Y':
        ob.rotation_euler[0] = math.pi / 2
    elif axis == 'X':
        ob.rotation_euler[1] = math.pi / 2
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    if mat:
        ob.data.materials.append(mat)
    objects.append(ob)
    if bevel:
        mod = ob.modifiers.new('Cap edge', 'BEVEL')
        mod.width = bevel
        mod.segments = 3
        bpy.ops.object.modifier_apply(modifier=mod.name)
    for p in ob.data.polygons:
        p.use_smooth = len(p.vertices) == 4
    ob.select_set(False)
    return ob


# ---- Body dimensions (measured on 6-view reference; 81 x 128 x 22 mm) ----
W, H = 81.0, 128.0
FRONT = -11.0        # front face
THIN_BACK = 3.5      # upper half back: 14.5 mm deep (measured 14.3-14.9 mm)
GRIP_BACK = 11.0     # lower grip back: 22.0 mm deep (measured 22.4 mm)
LEDGE = 15.0         # central arch peak on back transition
STICK_OUT = 3.2      # analog stick cap protrusion in front of face (measured 3.11 mm)
CORNERS = (2.8, 2.8, 2.8, 12.5)  # TR, TL, BL tight (2.8); BR DMG curve (12.5)

# Main shell: front bevel 0.8 mm, fuller curved rear grip edge (2.4 mm; GUESS
# edge profile matching the smooth rounded back of the side/bottom views).
body_rings = [
    (FRONT,            W - 1.6, H - 1.6, shrink_r(CORNERS, 0.8)),
    (FRONT + 0.8,      W,       H,       CORNERS),
    (GRIP_BACK - 2.4,  W,       H,       CORNERS),
    (GRIP_BACK - 1.0,  W - 1.6, H - 1.6, shrink_r(CORNERS, 0.8)),
    (GRIP_BACK,        W - 4.4, H - 4.4, shrink_r(CORNERS, 2.2)),
]
body = profile('Plastic shell', body_rings, shell, n=12)

# Sculpt the upper-back thin section (y = THIN_BACK) with the smooth central
# bridge arch between L2 and R2 (x in [-10.5, +10.5], rising to z = 16.5) and
# shoulder recesses (z down to 10.5 on either side for L1/L2 and R2/R1).
# Build a clean multi-step cutter in (x, z) extruded along y > THIN_BACK.
arch_pts = []
# Upper rectangle from z = 11.0 up past top edge, with an arch dip in the middle
# where the central bridge rises up to z = 16.5.
arch_pts.append((-W / 2 - 4, H / 2 + 4))
arch_pts.append((W / 2 + 4, H / 2 + 4))
arch_pts.append((W / 2 + 4, 10.5))
arch_pts.append((12.5, 10.5))
for i in range(13):
    t = i / 12.0
    x = 12.5 - 25.0 * t
    z = 10.5 + 5.8 * math.sin(math.pi * t) ** 1.4
    arch_pts.append((x, z))
arch_pts.append((-12.5, 10.5))
arch_pts.append((-W / 2 - 4, 10.5))
# Extrude cleanly along y > THIN_BACK so the grip ledge meets the paddles flush
ledge_rings = [
    (THIN_BACK,       0.0),
    (GRIP_BACK + 8.0, 0.0),
]
lverts = []
for yy, dz_off in ledge_rings:
    for px, pz in arch_pts:
        lverts.append((px, yy, pz + dz_off))
nm = len(arch_pts)
lfaces = [tuple(range(nm)), tuple(reversed(range(nm, 2 * nm)))]
for j in range(nm):
    a = j
    b = (j + 1) % nm
    lfaces.append((a, b, b + nm, a + nm))
ledge_cut = mesh('Ledge cutter', lverts, lfaces, None)
consistent(ledge_cut)
cut(body, ledge_cut)

bpy.context.view_layer.objects.active = body
body.select_set(True)
mod = body.modifiers.new('Moulded edges', 'BEVEL')
mod.width = 0.55
mod.segments = 3
mod.limit_method = 'ANGLE'
mod.angle_limit = math.radians(42)
bpy.ops.object.modifier_apply(modifier=mod.name)
body.select_set(False)

# ---- Screen bezel frame groove, black glass, and named Screen mesh ----
# Recessed bezel groove framing the glass: 78.4 x 60.9 mm about (0, 32.05)
bz_w, bz_h, bz_z = 78.4, 60.9, 32.05
bz_out = rounded('Bezel groove outer', bz_w, bz_h, 0.9, 1.8, (0, FRONT, bz_z), None)
bz_in = rounded('Bezel groove inner', bz_w - 0.9, bz_h - 0.9, 2.0, 1.4, (0, FRONT, bz_z), None)
cut(bz_out, bz_in)
cut(body, bz_out)

# Black glass: 73.2 x 55.0 mm about (0, 32.0)
gw, gh, gx, gz = 73.2, 55.0, 0.0, 32.0
cut(body, rounded('Glass recess cutter', gw + .1, gh + .1, 1.0, 1.4, (gx, FRONT, gz), None))
rounded('Black glass', gw, gh, .5, 1.35, (gx, FRONT + .3, gz), glass, .08)

# Lit 3.5 in 4:3 screen: separate named 'Screen' mesh for site/pixel2.js
display = material('Display', '080b08', 0, .5)
dp = display.node_tree.nodes.get('Principled BSDF')
dp.inputs['Emission Color'].default_value = (.01, .01, .01, 1)
dp.inputs['Emission Strength'].default_value = 1
sw, sh = 70.0, 52.5
sy = FRONT + .04
screen = mesh(
    'Screen',
    [(gx - sw / 2, sy, gz - sh / 2), (gx + sw / 2, sy, gz - sh / 2),
     (gx + sw / 2, sy, gz + sh / 2), (gx - sw / 2, sy, gz + sh / 2)],
    [(0, 1, 2, 3)],
    display,
)
uv = screen.data.uv_layers.new(name='UVMap')
for i, co in enumerate([(0, 0), (1, 0), (1, 1), (0, 1)]):
    uv.data[i].uv = co

# ---- Subtle circular grooves around D-pad and ABXY (r = 14.5 mm) ----
grooves = []
for gx_c, gz_c in [(-22.7, -16.9), (23.0, -17.0)]:
    bpy.ops.mesh.primitive_torus_add(
        major_radius=14.5, minor_radius=0.32,
        major_segments=64, minor_segments=12,
        location=(gx_c, FRONT - 0.12, gz_c), rotation=(math.pi / 2, 0, 0),
    )
    t = bpy.context.object
    t.name = 'Face ring groove'
    objects.append(t)
    t.select_set(False)
    grooves.append(t)
cut(body, joined('Face ring grooves', grooves))

# ---- D-pad: centre (-22.7, -16.9), span 22.8 mm (r=11.4), arms 7.5 mm ----
dx, dz = -22.7, -16.9


def crossmesh(name, half, arm, front, rear, mat, bevel=.35):
    pts = [(-arm, half), (arm, half), (arm, arm), (half, arm), (half, -arm), (arm, -arm),
           (arm, -half), (-arm, -half), (-arm, -arm), (-half, -arm), (-half, arm), (-arm, arm)]
    verts = [(dx + px, py, dz + pz) for py in [front, rear] for px, pz in pts]
    n = len(pts)
    faces = [tuple(range(n)), tuple(reversed(range(n, 2 * n)))]
    for i in range(n):
        faces.append((i, (i + 1) % n, (i + 1) % n + n, i + n))
    ob = mesh(name, verts, faces, mat)
    consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active = ob
        ob.select_set(True)
        mod = ob.modifiers.new('Rounded cross', 'BEVEL')
        mod.width = bevel
        mod.segments = 3
        bpy.ops.object.modifier_apply(modifier=mod.name)
        ob.select_set(False)
    return ob


cut(body, crossmesh('D-pad socket cutter', 11.4 + .45, 3.75 + .45, FRONT - 1, FRONT + 1.6, None))
crossmesh('D-pad socket', 11.4 + .43, 3.75 + .43, FRONT + 1.2, FRONT + 1.5, black, .2)
dpad = crossmesh('D-pad', 11.4, 3.75, FRONT - 1.6, FRONT + 1.3, dark_btn, .65)
# Concave thumb dimple in center of D-pad (GUESS: r 3.1, 0.35 deep)
bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=14.0, location=(dx, FRONT - 1.6 - 14.0 + 0.32, dz))
dimple = bpy.context.object
objects.append(dimple)
dimple.select_set(False)
cut(dpad, dimple)
for poly in dpad.data.polygons:
    n = poly.normal
    if max(abs(n.x), abs(n.y), abs(n.z)) < 0.999:
        poly.use_smooth = True
for i in range(4):
    a = i * math.pi / 2
    pts = [(-1.35, 6.8), (1.35, 6.8), (0, 8.9)]
    verts = [(dx + px * math.cos(a) - pz * math.sin(a), FRONT - 1.63, dz + px * math.sin(a) + pz * math.cos(a))
             for px, pz in pts]
    mesh('D-pad arrow %d' % i, verts, [(0, 1, 2)], dpad_arrow)

# ---- A B X Y: diamond about (+23.0, -17.0), offset 8.2 mm, 8.0 mm caps ----
ax, az = 23.0, -17.0
for label, ox, oz, cap_m in [
    ('A',  8.2,  0.0, cap_burgundy),
    ('B',  0.0, -8.2, cap_burgundy),
    ('X',  0.0,  8.2, cap_black),
    ('Y', -8.2,  0.0, cap_black),
]:
    x, z = ax + ox, az + oz
    cut(body, cylinder(label + ' bore', 4.0 + .42, 3.0, (x, FRONT, z), None, bevel=0))
    cylinder(label + ' socket', 4.0 + .40, .3, (x, FRONT + 1.4, z), black, bevel=.1)
    cylinder(label + ' key', 4.0, 3.0, (x, FRONT - .25, z), cap_m, bevel=.65)
    text(label + ' marking', label, 3.8, (x, FRONT - 1.77, z), white_letter)

# ---- M (MENU) round button: (0.0, -8.8), 5.5 mm cap in subtle bezel ----
mx, mz = 0.0, -8.8
bpy.ops.mesh.primitive_torus_add(
    major_radius=3.75, minor_radius=0.25,
    major_segments=48, minor_segments=10,
    location=(mx, FRONT - 0.10, mz), rotation=(math.pi / 2, 0, 0),
)
m_ring = bpy.context.object
objects.append(m_ring)
m_ring.select_set(False)
cut(body, m_ring)
cut(body, cylinder('M bore', 2.75 + .35, 3.0, (mx, FRONT, mz), None, bevel=0))
cylinder('M socket', 2.75 + .33, .3, (mx, FRONT + 1.4, mz), black, bevel=.1)
cylinder('M key', 2.75, 2.4, (mx, FRONT + .05, mz), dark_btn, bevel=.45)
text('M marking', 'M', 2.3, (mx, FRONT - 1.18, mz), dpad_arrow)

# ---- SELECT and START angled pills: (+-6.8, -29.9), 8.2 x 3.6 mm at +30 deg ----
PILL_ANG = math.radians(30.0)
for name, px_c, pz_c in [('SELECT', -6.8, -29.9), ('START', 6.8, -29.9)]:
    # Shallow oval bezel pocket
    cut(body, rounded(name + ' pocket', 9.6, 5.0, 0.7, 2.5, (px_c, FRONT, pz_c), None, rot_xz=PILL_ANG))
    # Inner dark bore
    cut(body, rounded(name + ' bore', 8.8, 4.2, 3.0, 2.1, (px_c, FRONT, pz_c), None, rot_xz=PILL_ANG))
    rounded(name + ' socket', 8.7, 4.1, 0.3, 2.05, (px_c, FRONT + 1.35, pz_c), black, rot_xz=PILL_ANG)
    # Pill cap proud by 1.1 mm
    rounded(name + ' key', 8.2, 3.6, 2.4, 1.8, (px_c, FRONT + 0.05, pz_c), dark_btn, bevel=.42, rot_xz=PILL_ANG)
    # Angled printed label directly below the pill
    tx = px_c + 3.7 * math.sin(PILL_ANG)
    tz = pz_c - 3.7 * math.cos(PILL_ANG)
    text(name + ' word', name, 1.65, (tx, FRONT - .03, tz), printed, tilt_xz=PILL_ANG)

# ---- Dual analog sticks: (+-21.6, -44.8), 15.4 mm caps in 23 mm concave dishes ----
def analog_stick(name, x, z, dish_r, cap_r, out):
    # Molded concave spherical dish cut into the grey front shell (depth 2.1 mm; GUESS)
    dish_d = 2.1
    big_r = (dish_r ** 2 + dish_d ** 2) / (2.0 * dish_d)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=big_r,
                                         location=(x, FRONT - big_r + dish_d, z))
    dish_cut = bpy.context.object
    objects.append(dish_cut)
    dish_cut.select_set(False)
    cut(body, dish_cut)
    # Central bore for the stick dome collar
    cut(body, cylinder(name + ' stick bore', cap_r + 0.2, 5.0, (x, FRONT + 2.0, z), None, bevel=0))
    # Dark dome collar inside the well
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=1, location=(x, FRONT + 1.8, z))
    collar = bpy.context.object
    collar.name = name + ' stick collar'
    collar.scale = (cap_r + 0.1, 2.2, cap_r + 0.1)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    for poly in collar.data.polygons:
        poly.use_smooth = True
    collar.data.materials.append(collar_mat)
    objects.append(collar)
    collar.select_set(False)
    # Shaft (stops cleanly inside the cap below the concave dish) and Switch-style cap
    shaft_len = out + 1.0
    cylinder(name + ' stick shaft', cap_r * .38, shaft_len, (x, FRONT - out + 1.1 + shaft_len / 2, z), collar_mat, bevel=0)
    cap = cylinder(name + ' stick cap', cap_r, 1.6, (x, FRONT - out + .8, z), rubber, bevel=.45, verts=64)
    c_dish_r, c_deep = cap_r - 1.1, 0.52
    c_big = c_dish_r ** 2 / (2.0 * c_deep)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=80, ring_count=40, radius=c_big,
                                         location=(x, FRONT - out - c_big + c_deep, z))
    cap_cut = bpy.context.object
    objects.append(cap_cut)
    cap_cut.select_set(False)
    cut(cap, cap_cut)
    for poly in cap.data.polygons:
        n = poly.normal
        if max(abs(n.x), abs(n.y), abs(n.z)) < 0.999:
            poly.use_smooth = True
    bpy.ops.mesh.primitive_torus_add(
        major_radius=cap_r - .55, minor_radius=.48,
        major_segments=64, minor_segments=12,
        location=(x, FRONT - out, z), rotation=(math.pi / 2, 0, 0),
    )
    rim = bpy.context.object
    rim.name = name + ' cap rim'
    for poly in rim.data.polygons:
        poly.use_smooth = True
    rim.data.materials.append(rubber)
    objects.append(rim)
    rim.select_set(False)


for name, sx_c in [('Left', -21.6), ('Right', 21.6)]:
    analog_stick(name, sx_c, -44.8, 11.5, 7.7, STICK_OUT)

# ---- Six diagonal DMG speaker grille slots in bottom-right curved corner ----
SLOT_ANG = math.radians(-56.5)
SPEAKER_SLOTS = [
    (26.1, -59.6), (28.0, -58.5), (30.0, -57.4),
    (31.9, -56.3), (33.8, -55.2), (35.7, -54.1),
]
slot_cuts = []
for i, (sx_s, sz_s) in enumerate(SPEAKER_SLOTS):
    slot_cuts.append(rounded(f'Speaker slot {i}', 3.7, 0.72, 3.0, 0.35, (sx_s, FRONT, sz_s), None, rot_xz=SLOT_ANG))
cut(body, joined('Speaker grille cutter', slot_cuts))
rounded('Speaker grille floor', 14.5, 6.0, 0.15, 1.0, (30.9, FRONT + 1.2, -56.8), black, rot_xz=math.radians(30.0))

# ---- Side controls & microSD slots (depth y = -2.2 mm, 8.8 mm from front) ----
SIDE_Y = -2.2
EDGE = W / 2


def sidepiece(name, w, h, depth, r, side, y, z, mat, surface):
    ob = rounded(name, w, h, depth, r, (0, 0, 0), mat, min(.14, depth / 3))
    ob.rotation_euler = (0, 0, side * math.pi / 2)
    ob.location = (side * surface, y, z)
    return ob


def side_key(name, length, width, side, z, mat=dark_btn):
    cut(body, sidepiece(name + ' bore', width + .55, length + .55, 3.0, min(width, length) / 2 + .27, side, SIDE_Y, z, None, EDGE))
    sidepiece(name + ' socket', width + .5, length + .5, .2, min(width, length) / 2 + .25, side, SIDE_Y, z, black, EDGE - 1.2)
    sidepiece(name, width, length, 2.0, min(width, length) / 2, side, SIDE_Y, z, mat, EDGE - .1)


def side_slot(name, length, side, z):
    cut(body, sidepiece(name + ' cutter', 1.5, length, 3.2, .65, side, SIDE_Y, z, None, EDGE))
    sidepiece(name + ' interior', 1.4, length - .1, .15, .6, side, SIDE_Y, z, black, EDGE - 1.3)


# Left side: Volume rocker (17.2 mm at z = +45.7) and TF2 slot (11.8 mm at z = -18.0)
side_key('Volume rocker', 17.2, 3.2, -1, 45.7)
side_slot('TF2 slot', 11.8, -1, -18.0)

# Right side: POWER pill (7.5 mm at z = +51.3), round RESET button (3.7 mm dia at z = +38.8), TF1 slot (-19.2)
side_key('POWER', 7.5, 3.2, 1, 51.3)
cut(body, cylinder('RESET bore', 1.85 + .3, 3.0, (EDGE, SIDE_Y, 38.8), None, 'X', 0))
cylinder('RESET socket', 1.85 + .28, .2, (EDGE - 1.2, SIDE_Y, 38.8), black, 'X', 0)
cylinder('RESET button', 1.85, 1.8, (EDGE - .25, SIDE_Y, 38.8), dark_btn, 'X', .35)
side_slot('TF1 slot', 11.8, 1, -19.2)

# ---- Top edge (z = +64.0): USB-C left (-23.5), 2 LEDs (+-2.8), 3.5 mm jack right (+22.5) ----
TOP_Y = -2.2


def toppiece(name, w, h, depth, r, x, y, mat, z=H / 2):
    ob = rounded(name, w, h, depth, r, (0, 0, 0), mat, min(.08, depth / 3))
    ob.rotation_euler = (math.pi / 2, 0, 0)
    ob.location = (x, y, z)
    return ob


# Top USB-C (left)
cut(body, toppiece('Top USB-C cutter', 8.9, 3.2, 3.2, 1.5, -23.5, TOP_Y, None))
tusb = toppiece('Top USB-C rim', 9.4, 3.7, .22, 1.75, -23.5, TOP_Y, silver)
cut(tusb, toppiece('Top USB-C rim hole', 8.8, 3.1, 1.0, 1.45, -23.5, TOP_Y, None))
toppiece('Top USB-C interior', 8.75, 3.05, .15, 1.45, -23.5, TOP_Y, black, z=H / 2 - 1.3)
toppiece('Top USB-C tongue', 6.4, .7, .25, .2, -23.5, TOP_Y, dark_btn, z=H / 2 - .55)

# Two top status LED lenses (center)
for i, lx in enumerate((-2.8, 2.8)):
    cut(body, cylinder(f'LED {i} bore', 0.8, 2.0, (lx, -3.0, H / 2), None, 'Z', 0))
    cylinder(f'LED {i} lens', 0.72, 0.8, (lx, -3.0, H / 2 - 0.35), led_lens, 'Z', .12)

# Top 3.5 mm headphone jack (right)
cut(body, cylinder('Jack cutout', 1.85, 3.5, (22.5, TOP_Y, H / 2), None, 'Z', 0))
jack = cylinder('Jack rim', 2.4, .22, (22.5, TOP_Y, H / 2 + .02), black, 'Z', .06)
cut(jack, cylinder('Jack rim hole', 1.8, 1.0, (22.5, TOP_Y, H / 2), None, 'Z', 0))
cylinder('Jack interior', 1.8, .15, (22.5, TOP_Y, H / 2 - 1.4), black, 'Z', 0)

# ---- Bottom edge (z = -64.0): centered OTG USB-C port in subtle rectangular surround ----
BOT_Y = -0.8
# Shallow rectangular bezel outline around bottom port (matches 6-view bottom render)
bs_out = toppiece('Bottom port bezel out', 15.0, 6.4, 0.7, 1.6, 0.0, BOT_Y, None, z=-H / 2)
bs_in = toppiece('Bottom port bezel in', 14.0, 5.4, 2.0, 1.2, 0.0, BOT_Y, None, z=-H / 2)
cut(bs_out, bs_in)
cut(body, bs_out)
cut(body, toppiece('Bottom USB-C cutter', 8.9, 3.2, 3.2, 1.5, 0.0, BOT_Y, None, z=-H / 2))
busb = toppiece('Bottom USB-C rim', 9.4, 3.7, .22, 1.75, 0.0, BOT_Y, silver, z=-H / 2)
cut(busb, toppiece('Bottom USB-C rim hole', 8.8, 3.1, 1.0, 1.45, 0.0, BOT_Y, None, z=-H / 2))
toppiece('Bottom USB-C interior', 8.75, 3.05, .15, 1.45, 0.0, BOT_Y, black, z=-H / 2 + 1.3)
toppiece('Bottom USB-C tongue', 6.4, .7, .25, .2, 0.0, BOT_Y, dark_btn, z=-H / 2 + .55)

# ---- Back shoulder keys (L1, L2, R2, R1): the R36S family's caps ----
# tools/model_shoulders.py's design, four over the step at the grip's top
# (z 10.5), at the places the 6-view measures: L1 and R1 14.0 wide at
# +-30.5, L2 and R2 12.0 wide at +-16.9, beside the central arch. Their
# names moulded in their backs, over the crest.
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
    plan=rounded(name+' plan',w,length+2,40,(1.0,w/2-.01),(0,0,0),None)
    plan.rotation_euler=(lean,0,0); plan.location=(x,fy,fz)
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


for prefix, side in [('L', -1), ('R', 1)]:
    for n_lbl, x_c, w_p in [('1', 30.5, 14.0), ('2', 16.9, 12.0)]:
        name = prefix + n_lbl
        shoulder_cap(name, side * x_c, w_p, GRIP_BACK, THIN_BACK, 10.5, dark_btn)
        my, lean = model_shoulders.surface(4.5, GRIP_BACK, THIN_BACK)
        text(name + ' marking', name, 2.0, (side * x_c, my + 0.15, 10.5 + 4.5),
             dpad_arrow, (math.pi / 2 - lean, 0, math.pi))

# ---- Back upper spec plate (plain, no vendor logo or text), 3 grip ribs, 6 screws ----
cut(body, rounded('Back plate recess', 38.6, 15.5, 0.8, 1.8, (0, THIN_BACK, 47.2), None))
rounded('Back spec plate', 38.2, 15.1, 0.4, 1.6, (0, THIN_BACK - 0.15, 47.2), plate, .08)

ribs = [rounded(f'Back rib {i}', 48.0, 2.6, 0.9, 1.2, (0, GRIP_BACK, -14.0 - i * 12.0), None)
        for i in range(3)]
cut(body, joined('Back rib cutter', ribs))

# Six recessed screw wells + steel screw heads (bottom-right lifted for DMG curve)
SCREWS = [
    (-35.0, THIN_BACK,  58.8), (35.0, THIN_BACK,  58.8),
    (-35.3, GRIP_BACK,  -5.1), (35.3, GRIP_BACK,  -5.1),
    (-35.4, GRIP_BACK, -53.7), (35.2, GRIP_BACK, -50.7),
]
screw_cuts = [cylinder(f'Screw well {i}', 1.55, 2.6, (sx_w, sy_w, sz_w), None, bevel=0)
              for i, (sx_w, sy_w, sz_w) in enumerate(SCREWS)]
cut(body, joined('Screw well cutter', screw_cuts))
for i, (sx_w, sy_w, sz_w) in enumerate(SCREWS):
    cylinder(f'Screw floor {i}', 1.52, 0.2, (sx_w, sy_w - 1.2, sz_w), black, bevel=0)
    cylinder(f'Screw {i}', 1.15, 0.4, (sx_w, sy_w - 1.0, sz_w), silver, bevel=.12)

# Smooth shading on curved dish wells, rounded corners, and bevels of the shell
for poly in body.data.polygons:
    n = poly.normal
    if max(abs(n.x), abs(n.y), abs(n.z)) < 0.999:
        poly.use_smooth = True

for ob in objects:
    if ob.type == 'MESH':
        normals(ob)

root = bpy.data.objects.new('G350', None)
scene.collection.objects.link(root)
for ob in objects:
    ob.parent = root

# ---- Shared studio lighting (identical to Pixel 2, Brick and R36S) ----
scene.render.engine = 'CYCLES'
scene.cycles.samples = 32
scene.cycles.use_denoising = True
scene.render.image_settings.file_format = 'PNG'
scene.render.film_transparent = False
scene.world.use_nodes = True
world_nodes = scene.world.node_tree.nodes
world_nodes.clear()
studio_image = world_nodes.new('ShaderNodeTexEnvironment')
studio_image.image = bpy.data.images.load(
    str(Path(bpy.utils.system_resource('DATAFILES')) / 'studiolights/world/studio.exr')
)
background = world_nodes.new('ShaderNodeBackground')
background.inputs[1].default_value = STUDIO
world_out = world_nodes.new('ShaderNodeOutputWorld')
scene.world.node_tree.links.new(studio_image.outputs['Color'], background.inputs['Color'])
scene.world.node_tree.links.new(background.outputs[0], world_out.inputs['Surface'])
scene.view_settings.view_transform = 'AgX'
scene.view_settings.look = 'AgX - Medium High Contrast'


def area(name, loc, power, size, scale=1):
    data = bpy.data.lights.new(name, 'AREA')
    data.energy = power
    data.shape = 'RECTANGLE'
    data.size = size
    data.size_y = size * scale
    ob = bpy.data.objects.new(name, data)
    scene.collection.objects.link(ob)
    ob.location = loc
    ob.rotation_euler = (Vector((0, 0, 0)) - ob.location).to_track_quat('-Z', 'Y').to_euler()
    return ob


area('Large softbox', (-80, -100, 110), 220000, 90, 1.5)
area('Right strip', (85, -35, 35), 160000, 20, 5)
area('Rear rim', (30, 70, 90), 240000, 65, 1.5)
area('Front fill', (0, -110, -40), 55000, 70)
area('Front softbox', (0, -300, 25), float(os.environ.get('FRONT', '400000')), 700, .45)

camdata = bpy.data.cameras.new('Review camera')
camera = bpy.data.objects.new('Review camera', camdata)
scene.collection.objects.link(camera)
scene.camera = camera
camdata.type = 'ORTHO'
camdata.ortho_scale = 145
camera.location = (0, -220, 0)
camera.rotation_euler = (Vector((0, 0, 0)) - camera.location).to_track_quat('-Z', 'Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT / 'g350.blend'))

# Export GLB: housing and controls joined by material, Screen mesh separate
bpy.ops.object.select_all(action='DESELECT')
for ob in objects:
    if ob != screen:
        ob.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.join()
body.name = 'Housing and controls'
bpy.ops.object.select_all(action='DESELECT')
root.select_set(True)
body.select_set(True)
screen.select_set(True)
root.scale = (.001,) * 3
(ROOT / 'design/handhelds/models').mkdir(parents=True, exist_ok=True)
bpy.ops.export_scene.gltf(
    filepath=str(ROOT / 'design/handhelds/models/g350.glb'),
    export_format='GLB',
    use_selection=True,
    export_apply=True,
    export_yup=True,
    export_cameras=False,
    export_lights=False,
)
root.scale = (1, 1, 1)

# The site's camera (site/pixel2.js), for the poster and the music picture:
# in perspective, EYE_LONG times the handheld's longest side from the middle
# of what the GLB holds (the page turns it about that middle), seeing `frame`
# mm across the picture's longer side there, so the poster is the page's
# first frame of the model (DESIGN.md 11.10)
EYE_LONG = 3.7


def perspective(frame):
    turn = root.rotation_euler.copy()
    root.rotation_euler = (0, 0, 0)
    bpy.context.view_layer.update()
    corners = [ob.matrix_world @ Vector(c) for ob in (body, screen) for c in ob.bound_box]
    lo = Vector([min(c[i] for c in corners) for i in range(3)])
    hi = Vector([max(c[i] for c in corners) for i in range(3)])
    middle = root.matrix_world.inverted() @ ((lo + hi) / 2)
    eye = EYE_LONG * max(hi.x - lo.x, hi.z - lo.z)
    root.rotation_euler = turn
    bpy.context.view_layer.update()
    middle = root.matrix_world @ middle
    camdata.type = 'PERSP'
    camdata.sensor_fit = 'AUTO'
    camdata.angle = 2 * math.atan(frame / 2 / eye)
    camdata.clip_start = eye / 10
    camdata.clip_end = eye * 3
    camera.location = middle + Vector((0, -eye, 0))
    camera.rotation_euler = (middle - camera.location).to_track_quat('-Z', 'Y').to_euler()


if '--render' in sys.argv:
    inspection = area('Inspection fill', (0, -100, 0), 65000, 90)
    for name, loc in [
        ('front', (0, -220, 0)),
        ('back', (0, 220, 0)),
        ('left', (-220, 0, 0)),
        ('right', (220, 0, 0)),
        ('top', (0, 0, 220)),
        ('bottom', (0, 0, -220)),
    ]:
        camera.location = loc
        inspection.location = Vector(loc).normalized() * 110
        inspection.rotation_euler = (-inspection.location).to_track_quat('-Z', 'Y').to_euler()
        camera.rotation_euler = (Vector((0, 0, 0)) - camera.location).to_track_quat('-Z', 'Y').to_euler()
        if name in ('left', 'right'):
            scene.render.resolution_x = 400
            scene.render.resolution_y = 1100
            camdata.ortho_scale = 144.0
        elif name in ('top', 'bottom'):
            scene.render.resolution_x = 1000
            scene.render.resolution_y = 480
            camdata.ortho_scale = 96.0
            camera.rotation_euler = (0, 0, 0) if name == 'top' else (math.pi, 0, 0)
        else:
            scene.render.resolution_x = 800
            scene.render.resolution_y = 1150
            camdata.ortho_scale = 144.0
        scene.render.filepath = str(OUT / (name + '.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render = True

    # The Pixel 2 poster's pose and scale: 8.807 px a millimetre, so 1280 px is
    # 145.33 mm, leaving comfortable margin around the 128 mm tall G350.
    root.rotation_euler = (Matrix.Rotation(-.28, 4, 'Z')).to_euler()
    perspective(1280 * 109 / 960)
    scene.render.resolution_x = 880
    scene.render.resolution_y = 1280
    scene.render.film_transparent = True
    default_sys = ROOT / 'res/readme/g350/systems.png'
    if not default_sys.is_file():
        default_sys = ROOT / 'res/readme/systems.png'
    picture = os.environ.get('G350_SCREEN', str(default_sys))
    nodes = display.node_tree.nodes
    nodes.clear()
    image = nodes.new('ShaderNodeTexImage')
    image.image = bpy.data.images.load(picture)
    emission = nodes.new('ShaderNodeEmission')
    output = nodes.new('ShaderNodeOutputMaterial')
    display.node_tree.links.new(image.outputs['Color'], emission.inputs['Color'])
    display.node_tree.links.new(emission.outputs[0], output.inputs['Surface'])
    scene.render.filepath = str(OUT / 'hero.png')
    bpy.ops.render.render(write_still=True)

    # Poster as WebP (lossless alpha, Q90 RGB); quarter-size thumbnail as PNG
    settings = scene.render.image_settings
    was = (settings.file_format, settings.color_mode, settings.quality)
    settings.file_format = 'WEBP'
    settings.color_mode = 'RGBA'
    settings.quality = 90
    bpy.data.images['Render Result'].save_render(str(ROOT / 'design/handhelds/models/g350-poster.webp'))
    settings.file_format, settings.color_mode, settings.quality = was
    thumb = bpy.data.images.load(str(OUT / 'hero.png'))
    thumb.scale(thumb.size[0] // 4, thumb.size[1] // 4)
    thumb.filepath_raw = str(ROOT / 'design/handhelds/models/g350-thumb.png')
    thumb.file_format = 'PNG'
    thumb.save()

    # Music section render with Now Playing, in the Cassette look, on the screen
    default_np = ROOT / 'res/readme/g350/nowplaying-cassette.png'
    if not default_np.is_file():
        default_np = ROOT / 'res/readme/nowplaying-cassette.png'
    image.image = bpy.data.images.load(str(default_np))
    scene.render.filepath = str(OUT / 'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT / 'design/handhelds/models/g350-music.png'))

print('G350 asset:', ROOT / 'design/handhelds/models/g350.glb')
