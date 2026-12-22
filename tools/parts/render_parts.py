#!/usr/bin/env python3
"""PIPAPO's parts as real objects: modelled here, lit by one studio lamp at the upper left, rendered with Blender's Cycles.
   pip install bpy;  python3 render_parts.py OUTDIR [knob|freq|led|key|fader|wood ...]
   Lengths are panel units (the panel is 1720 x 880). The camera looks down on the panel, tilted a little (TILT) so that a
   knob shows a little more of its near side; the picture is stretched by 1/cos so that round stays round."""
import bpy, math, sys, os, random
from mathutils import Vector
OUT = sys.argv[1]; WHAT = sys.argv[2:] or ["knob", "freq", "led", "key", "fader", "wood"]
TILT = math.radians(-5)
PPU = float(os.environ.get("PPU", "0"))
SAMPLES = int(os.environ.get("SAMPLES", "160"))
os.makedirs(OUT, exist_ok=True)

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"; s.cycles.device = "CPU"; s.cycles.samples = SAMPLES
    s.cycles.use_denoising = True; s.cycles.denoiser = "OPENIMAGEDENOISE"
    s.cycles.max_bounces = 8; s.render.film_transparent = True
    s.view_settings.view_transform = "Standard"
    s.render.image_settings.file_format = "PNG"; s.render.image_settings.color_mode = "RGBA"
    w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.9, 0.95, 1.0, 1); w.node_tree.nodes["Background"].inputs[1].default_value = 0.42
    def area(loc, size, power, col=(1, 1, 1), sy=None):
        l = bpy.data.lights.new("a", "AREA"); l.energy = power; l.size = size; l.color = col
        if sy: l.shape = "RECTANGLE"; l.size_y = sy
        o = bpy.data.objects.new("a", l); s.collection.objects.link(o); o.location = loc
        o.rotation_euler = (Vector((0, 0, 0)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler(); return o
    area((-215, 245, 420), 130, 3.0e6, (1.0, 0.985, 0.96))            # the lamp: upper left, a softbox
    area((60, -420, 260), 420, 5.0e5, (0.93, 0.96, 1.0), 60)          # the room in front: lets the near edge glint
    return s

def camera(s, w, h, cx, cy, ppu):
    c = bpy.data.cameras.new("c"); c.type = "ORTHO"; c.clip_end = 5000
    hh = h * math.cos(TILT)
    c.sensor_fit = "HORIZONTAL"; c.ortho_scale = w
    o = bpy.data.objects.new("c", c); s.collection.objects.link(o); s.camera = o
    o.rotation_euler = (TILT, 0, 0)
    d = Vector((0, -math.sin(TILT), math.cos(TILT))) * 1000
    o.location = Vector((cx, cy, 0)) + d
    s.render.resolution_x = round(w * ppu); s.render.resolution_y = round(hh * ppu); s.render.resolution_percentage = 100

def mat(name, col, rough, metal=0.0, spec=0.5, bump=0.0, bscale=3.0, aniso=0.0, emit=None, power=0.0, trans=0.0, rvar=0.0, stretch=(1, 1, 1)):
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*col, 1); p.inputs["Roughness"].default_value = rough; p.inputs["Metallic"].default_value = metal
    p.inputs["Specular IOR Level"].default_value = spec; p.inputs["Anisotropic"].default_value = aniso
    p.inputs["Transmission Weight"].default_value = trans
    if emit: p.inputs["Emission Color"].default_value = (*emit, 1); p.inputs["Emission Strength"].default_value = power
    if bump or rvar:
        t = nt.nodes.new("ShaderNodeTexCoord"); mp = nt.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = stretch
        nt.links.new(t.outputs["Object"], mp.inputs[0])
        n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = bscale; n.inputs["Detail"].default_value = 6
        nt.links.new(mp.outputs[0], n.inputs["Vector"])
        if bump:
            b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = bump; b.inputs["Distance"].default_value = 0.25
            nt.links.new(n.outputs[0], b.inputs["Height"]); nt.links.new(b.outputs[0], p.inputs["Normal"])
        if rvar:
            n2 = nt.nodes.new("ShaderNodeTexNoise"); n2.inputs["Scale"].default_value = 0.06; n2.inputs["Detail"].default_value = 3
            nt.links.new(mp.outputs[0], n2.inputs["Vector"])
            r = nt.nodes.new("ShaderNodeMapRange"); r.inputs[3].default_value = rough - rvar; r.inputs[4].default_value = rough + rvar; r.inputs[1].default_value = 0.3; r.inputs[2].default_value = 0.7
            nt.links.new(n2.outputs[0], r.inputs[0]); nt.links.new(r.outputs[0], p.inputs["Roughness"])
    return m

def turned(name, col):
    """an end faced on the lathe: rings so fine that the light fans out over it"""
    m = mat(name, col, 0.30, 1.0, aniso=0.85); nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    g = nt.nodes.new("ShaderNodeTangent"); g.direction_type = "RADIAL"; g.axis = "Z"; nt.links.new(g.outputs[0], p.inputs["Tangent"])
    t = nt.nodes.new("ShaderNodeTexCoord"); w = nt.nodes.new("ShaderNodeTexWave"); w.wave_type = "RINGS"; w.rings_direction = "Z"; w.inputs["Scale"].default_value = 1.1; w.inputs["Distortion"].default_value = 0.6
    nt.links.new(t.outputs["Object"], w.inputs["Vector"]); b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = 0.12; b.inputs["Distance"].default_value = 0.1
    nt.links.new(w.outputs[1], b.inputs["Height"]); nt.links.new(b.outputs[0], p.inputs["Normal"]); return m

def lathe(s, prof, mats, seg=256, name="l"):
    """prof: [(r, z, material of the ring up to the next point)]"""
    v, f, mi = [], [], []
    for r, z, _ in prof:
        for i in range(seg):
            a = 2 * math.pi * i / seg; v.append((r * math.cos(a), r * math.sin(a), z))
    for k in range(len(prof) - 1):
        for i in range(seg):
            j = (i + 1) % seg; f.append((k * seg + i, k * seg + j, (k + 1) * seg + j, (k + 1) * seg + i)); mi.append(prof[k][2])
    me = bpy.data.meshes.new(name); me.from_pydata(v, [], f)
    for m in mats: me.materials.append(m)
    for i, p in enumerate(me.polygons): p.material_index = mi[i]; p.use_smooth = True
    me.update(); o = bpy.data.objects.new(name, me); s.collection.objects.link(o)
    try: me.set_sharp_from_angle(angle=math.radians(24))
    except Exception: pass
    return o

def catcher(s, hole=None):
    if hole is None: bpy.ops.mesh.primitive_plane_add(size=1200)
    o = bpy.context.object; o.is_shadow_catcher = True
    o.data.materials.append(mat("panel", (0.022, 0.023, 0.025), 0.45)); return o

def render(s, name):
    f = os.path.join(OUT, name + ".png"); s.render.filepath = f; bpy.ops.render.render(write_still=True)
    # upright again (1/cos), and the shadow's last breath fades out before the picture's edge: no box round a part
    import numpy as np
    from PIL import Image
    im = Image.open(f).convert("RGBA"); im = im.resize((im.size[0], round(im.size[1] / math.cos(TILT))), Image.LANCZOS)
    a = np.asarray(im).astype(np.float32); h, w = a.shape[:2]; m = 0.10
    ex = np.clip(np.minimum(np.arange(w) + 0.5, w - 0.5 - np.arange(w)) / (m * w), 0, 1); ey = np.clip(np.minimum(np.arange(h) + 0.5, h - 0.5 - np.arange(h)) / (m * h), 0, 1)
    e = ex[None, :] * ey[:, None]; e = e * e * (3 - 2 * e); al = a[..., 3] / 255
    al = np.where(al < 0.97, np.clip((al - 0.02) / 0.98, 0, 1) * e, al); a[..., 3] = al * 255; a[al <= 0] = 0
    Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8)).save(f, optimize=True)


def fluted(s, prof, n, mats, name="f"):
    """a lathed body whose radius is scalloped n times round; prof: [(r, z, depth of the scallops, material)]"""
    seg = n * 14; v, f, mi = [], [], []
    for r, z, d, _ in prof:
        for i in range(seg):
            a = 2 * math.pi * i / seg; t = 0.5 - 0.5 * math.cos(n * a); q = r - d * t ** 1.6
            v.append((q * math.cos(a), q * math.sin(a), z))
    for k in range(len(prof) - 1):
        for i in range(seg):
            j = (i + 1) % seg; f.append((k * seg + i, k * seg + j, (k + 1) * seg + j, (k + 1) * seg + i)); mi.append(prof[k][3])
    me = bpy.data.meshes.new(name); me.from_pydata(v, [], f)
    for m in mats: me.materials.append(m)
    for i, p in enumerate(me.polygons): p.material_index = mi[i]; p.use_smooth = True
    me.update(); o = bpy.data.objects.new(name, me); s.collection.objects.link(o)
    try: me.set_sharp_from_angle(angle=math.radians(38))
    except Exception: pass
    return o

def knob(name, Rb, Rc, H, n, phase, ppu, seed):
    """black rubber: a smooth foot, a fluted cone, a flat scalloped rim; in it the spun aluminium cap (its line is drawn by the
       plugin: it turns, the light stays). phase: the flutes' turn within one flute, so that a turned knob's ribs move"""
    s = reset(); s.cycles.seed = seed; catcher(s)
    rub = mat("rubber", (0.0036, 0.0038, 0.0044), 0.33, 0.0, 0.46, bump=0.08, bscale=2.6, rvar=0.06)
    rim = mat("rim", (0.017, 0.0175, 0.019), 0.46, 0.0, 0.42, bump=0.08, bscale=3.0)
    q = Rc + 2.7; m = Rb * 0.86
    o = fluted(s, [(Rb, 0.3, 0, 0), (Rb, 2.2, 0, 0), (Rb - 0.35, 3.0, 0, 0), (Rb - 1.2, 3.7, 0, 0), (m + 1.0, 7.0, 0, 0), (m, 8.0, 0.1, 0), (m - 0.5, 9.4, 1.5, 0),
                   (q + 0.9, H - 2.6, 1.7, 0), (q + 0.35, H - 0.7, 1.35, 0), (q - 0.15, H - 0.1, 1.2, 1), (q - 0.7, H, 0.9, 1), (Rc + 0.30, H, 0, 1), (Rc + 0.22, H - 0.7, 0, 0), (0.01, H - 0.7, 0, 0)], n, [rub, rim])
    o.rotation_euler[2] = phase
    alu = turned("alu", (0.97, 0.97, 0.975)); edge = mat("edge", (0.75, 0.75, 0.77), 0.22, 1.0)
    lathe(s, [(Rc, H - 0.7, 1), (Rc, H + 0.12, 1), (Rc - 0.35, H + 0.42, 0), (Rc * 0.6, H + 0.43, 0), (0.001, H + 0.44, 0)], [alu, edge])
    w = Rb * 3.4; off = H * math.tan(-TILT)
    camera(s, w, w, w * 0.06, off - w * 0.06, ppu)
    render(s, name)

def box(s, w, h, z0, z1, bev, m, loc=(0, 0), seg=5):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(loc[0], loc[1], (z0 + z1) / 2)); o = bpy.context.object; o.scale = (w, h, z1 - z0)
    bpy.ops.object.transform_apply(scale=True); b = o.modifiers.new("b", "BEVEL"); b.width = bev; b.segments = seg; o.data.materials.append(m)
    for p in o.data.polygons: p.use_smooth = True
    try: o.data.set_sharp_from_angle(angle=math.radians(60))
    except Exception: pass
    return o

def glowing(k, w, h, c0, c1, c2, power):
    """lit from below: brightest in the middle, deeper toward the edge"""
    nt = k.node_tree; p = nt.nodes["Principled BSDF"]
    t = nt.nodes.new("ShaderNodeTexCoord"); mp = nt.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (1.45 / w, 1.10 / h, 0)
    g = nt.nodes.new("ShaderNodeTexGradient"); g.gradient_type = "SPHERICAL"; c = nt.nodes.new("ShaderNodeValToRGB")
    c.color_ramp.elements[0].color = (*c0, 1); c.color_ramp.elements[1].color = (*c2, 1); e = c.color_ramp.elements.new(0.42); e.color = (*c1, 1)
    nt.links.new(t.outputs["Object"], mp.inputs[0]); nt.links.new(mp.outputs[0], g.inputs[0]); nt.links.new(g.outputs[0], c.inputs[0]); nt.links.new(c.outputs[0], p.inputs["Emission Color"]); p.inputs["Emission Strength"].default_value = power

def key(name, w, h, kind, ppu, seed=1):
    """a rubber key in its black frame. kind: dark, pale (translucent white, unlit), lit"""
    s = reset(); s.cycles.seed = seed; catcher(s)
    box(s, w, h, -3, 1.5, 1.4, mat("frame", (0.0035, 0.0035, 0.0038), 0.45, 0.0, 0.35))
    kw, kh = w - 5.6, h - 5.0; dx, dy = -0.5, 0.5
    if kind == "dark": m = mat("key", (0.026, 0.027, 0.029), 0.44, 0.0, 0.45, bump=0.10, bscale=3.4, rvar=0.05)
    elif kind == "pale": m = mat("key", (0.47, 0.50, 0.535), 0.46, 0.0, 0.40, bump=0.06, bscale=3.0, rvar=0.04)
    else:
        m = mat("key", (0.004, 0.07, 0.10), 0.42, 0.0, 0.40, bump=0.06, bscale=3.0); glowing(m, kw, kh, (0.0, 0.20, 0.31), (0.01, 0.52, 0.68), (0.50, 0.95, 1.0), 1.0)
    k = box(s, kw, kh, -2, 4.6, 1.0, m, (dx, dy))
    camera(s, w + 28, h + 28, 0, 0, ppu); render(s, name)

def led(name, on, ppu):
    s = reset(); catcher(s); w, h = 15.6, 5.8
    box(s, w + 1.3, h + 1.3, -2, 0.12, 0.05, mat("hole", (0.004, 0.004, 0.0045), 0.5)).modifiers["b"].width = 0.01
    m = mat("lens", (0.075, 0.080, 0.090), 0.20, 0.0, 0.55, bump=0.03, bscale=0.6) if not on else mat("lens", (0.0, 0.06, 0.09), 0.25, 0.0, 0.4)
    if on: glowing(m, w, h, (0.0, 0.34, 0.58), (0.05, 0.72, 0.95), (0.85, 1.0, 1.0), 1.0)
    for o in [bpy.context.object]: o.modifiers.remove(o.modifiers["b"]); o.hide_render = True
    def pill(w, h, z0, z1, bev, m):
        n = 24; r = h / 2; ring = [(w / 2 - r + r * math.cos(a), r * math.sin(a)) for a in [(-0.5 + i / n) * math.pi for i in range(n + 1)]] + [(-w / 2 + r + r * math.cos(a), r * math.sin(a)) for a in [(0.5 + i / n) * math.pi for i in range(n + 1)]]
        me = bpy.data.meshes.new("p"); N = len(ring); v = [(x, y, z0) for x, y in ring] + [(x, y, z1) for x, y in ring]
        me.from_pydata(v, [], [(i, (i + 1) % N, N + (i + 1) % N, N + i) for i in range(N)] + [tuple(range(N, 2 * N))]); me.materials.append(m)
        o = bpy.data.objects.new("p", me); s.collection.objects.link(o)
        if bev: b = o.modifiers.new("b", "BEVEL"); b.width = bev; b.segments = 6; b.limit_method = "ANGLE"
        for q in me.polygons: q.use_smooth = True
        try: me.set_sharp_from_angle(angle=math.radians(50))
        except Exception: pass
        return o
    pill(w + 1.5, h + 1.5, 0, 0.10, 0, mat("hole", (0.004, 0.004, 0.0045), 0.5)); pill(w, h, 0, 1.3, 0.9, m)
    camera(s, 36, 24, 0, 0, ppu); render(s, name)

def fader(name, ppu, seed):
    """the slider's cap: black, its long sides falling away from a ridge, the white line inlaid along the ridge and down the ends"""
    s = reset(); s.cycles.seed = seed; catcher(s)
    m = mat("cap", (0.018, 0.0185, 0.020), 0.34, 0.0, 0.48, bump=0.07, bscale=2.8, rvar=0.05); wh = mat("line", (0.84, 0.85, 0.86), 0.45)
    W, D, H = 41.0, 33.0, 15.0
    # the section along the travel (y, z): foot, flank, shoulder, the ridge's shallow dip
    sec = [(-D / 2, 1.0), (-D / 2 + 0.6, 6.0), (-D / 2 + 3.4, 11.2), (-6.0, 12.6), (-2.2, H), (-1.15, H + 0.05), (1.15, H + 0.05), (2.2, H), (6.0, 12.6), (D / 2 - 3.4, 11.2), (D / 2 - 0.6, 6.0), (D / 2, 1.0)]
    v, f, mi = [], [], []; N = len(sec)
    ends = [(-W / 2, 0.0), (-W / 2 + 0.5, 0.35), (-W / 2 + 4.6, 1.0), (W / 2 - 4.6, 1.0), (W / 2 - 0.5, 0.35), (W / 2, 0.0)]   # the ends lean in as they rise
    for k, (x, up) in enumerate(ends):
        for y, z in sec: v.append((x, y * (0.97 + 0.03 * up), z if up == 1 else 1.0 + (z - 1.0) * (0.0 if up == 0 else 0.52)))
    for k in range(len(ends) - 1):
        for i in range(N - 1): f.append((k * N + i, k * N + i + 1, (k + 1) * N + i + 1, (k + 1) * N + i)); mi.append(1 if i == 5 else 0)
    me = bpy.data.meshes.new("c"); me.from_pydata(v, [], f); me.materials.append(m); me.materials.append(wh)
    for i, p in enumerate(me.polygons): p.material_index = mi[i]; p.use_smooth = True
    me.validate(); me.update(); o = bpy.data.objects.new("c", me); s.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o; o.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.mesh.normals_make_consistent(inside=False); bpy.ops.object.mode_set(mode="OBJECT")
    b = o.modifiers.new("b", "BEVEL"); b.width = 0.45; b.segments = 3; b.limit_method = "ANGLE"; b.angle_limit = math.radians(22)
    me.set_sharp_from_angle(angle=math.radians(40))
    camera(s, W + 34, D + 34, 2, -2 + 13 * math.tan(-TILT) * 0.5, ppu); render(s, name)

def wood(name, w, h, ppu, seed):
    """an end cheek of oiled walnut, seen from above: long grain, short dark pores, the edges eased"""
    s = reset(); s.cycles.seed = seed; s.render.film_transparent = False
    m = bpy.data.materials.new("w"); m.use_nodes = True; nt = m.node_tree; p = nt.nodes["Principled BSDF"]; p.inputs["Roughness"].default_value = 0.46; p.inputs["Specular IOR Level"].default_value = 0.35
    t = nt.nodes.new("ShaderNodeTexCoord")
    def noise(sc, scale, det, dist=0.0, rough=0.5):
        mp = nt.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = scale; mp.inputs["Location"].default_value = (seed * 37.0, seed * 91.0, 0); nt.links.new(t.outputs["Object"], mp.inputs[0])
        n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = sc; n.inputs["Detail"].default_value = det; n.inputs["Distortion"].default_value = dist; n.inputs["Roughness"].default_value = rough; nt.links.new(mp.outputs[0], n.inputs["Vector"]); return n
    def ramp(src, stops):
        r = nt.nodes.new("ShaderNodeValToRGB"); r.color_ramp.elements[0].position = stops[0][0]; r.color_ramp.elements[0].color = (*stops[0][1], 1); r.color_ramp.elements[1].position = stops[-1][0]; r.color_ramp.elements[1].color = (*stops[-1][1], 1)
        for q, c in stops[1:-1]: r.color_ramp.elements.new(q).color = (*c, 1)
        nt.links.new(src.outputs[0], r.inputs[0]); return r
    def mul(a, b, f=1.0):
        x = nt.nodes.new("ShaderNodeMix"); x.data_type = "RGBA"; x.blend_type = "MULTIPLY"; x.inputs[0].default_value = f; nt.links.new(a, x.inputs[6]); nt.links.new(b, x.inputs[7]); return x.outputs[2]
    figure = ramp(noise(0.13, (1.0, 0.028, 1), 5, 0.6), [(0.30, (0.085, 0.030, 0.016)), (0.46, (0.150, 0.056, 0.030)), (0.58, (0.205, 0.082, 0.045)), (0.74, (0.255, 0.112, 0.064))])
    fine = ramp(noise(1.1, (1.0, 0.035, 1), 4), [(0.36, (0.62, 0.60, 0.58)), (0.60, (1, 1, 1))])
    pore = noise(1.9, (1.0, 0.030, 1), 3, 0.2, 0.45); pores = ramp(pore, [(0.35, (0.16, 0.12, 0.10)), (0.45, (1, 1, 1))])
    c = mul(mul(figure.outputs[0], fine.outputs[0], 0.8), pores.outputs[0], 0.85); nt.links.new(c, p.inputs["Base Color"])
    b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = 0.35; b.inputs["Distance"].default_value = 0.25; nt.links.new(pores.outputs[0], b.inputs["Height"]); nt.links.new(b.outputs[0], p.inputs["Normal"])
    box(s, w, h + 60, -20, 0, 3.0, m)
    camera(s, w, h, 0, 0, ppu); f = os.path.join(OUT, name + ".jpg"); s.render.image_settings.file_format = "JPEG"; s.render.image_settings.color_mode = "RGB"; s.render.image_settings.quality = 92; s.render.filepath = f; bpy.ops.render.render(write_still=True)

N = int(os.environ.get("PHASES", "6"))
if "knob" in WHAT:
    for i in range(N): knob(f"knob{i}", 32.0, 17.8, 25.0, 24, -2 * math.pi / 24 * i / N, PPU or 5, 11 + i)
if "freq" in WHAT:
    for i in range(N): knob(f"freq{i}", 41.5, 27.0, 25.0, 34, -2 * math.pi / 34 * i / N, PPU or 5, 31 + i)
if "led" in WHAT: led("led0", False, PPU or 10); led("led1", True, PPU or 10)
if "key" in WHAT:
    key("key_dark", 51.0, 22.5, "dark", PPU or 6); key("key_pale", 53.0, 23.0, "pale", PPU or 6); key("key_lit", 53.0, 23.0, "lit", PPU or 6)
    key("small_dark", 38.0, 16.0, "dark", PPU or 6, 3); key("pad_pale", 50.0, 44.0, "pale", PPU or 6, 4); key("pad_lit", 50.0, 44.0, "lit", PPU or 6, 4)
if "fader" in WHAT: fader("fader", PPU or 6, 5)
if "wood" in WHAT:
    wood("cheek0", 38.0, 880.0, PPU or 3, 1); wood("cheek1", 38.0, 880.0, PPU or 3, 2)
