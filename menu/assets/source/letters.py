# Makes the 3D letters of the headers with Blender (Cycles on the graphics card):
# blender -b -P menu/assets/source/letters.py -- <out folder> <iced,chrome,neon,candy,ice,blackout> [samples] [scale]
import bpy, sys, re, math, random, os
from mathutils import Vector
args = sys.argv[sys.argv.index('--')+1:]; out = args[0]; which = args[1].split(','); SAMPLES = int(args[2]) if len(args) > 2 else 96; SC = float(args[3]) if len(args) > 3 else 2
L = {'V': (134, 'M0 0H40L67 76L94 0H134L88 120H46Z'), 'E': (112, 'M0 0H112L101 31H37V45H92L82 74H37V89H112L101 120H0Z'), 'X': (136, 'M0 0H46L68 34L90 0H136L93 60L136 120H90L68 86L46 120H0L43 60Z')}
def pts(d):
    r = []; x = y = 0
    for c, a in re.findall(r'([MLHVZ])([^MLHVZ]*)', d):
        n = [float(v) for v in a.split()]
        if c in 'ML': x, y = n
        elif c == 'H': x = n[0]
        elif c == 'V': y = n[0]
        else: continue
        r.append((x, y))
    return r
polys = []; X = 0
for ch in 'VEXX':
    w, d = L[ch]; polys.append([((X + x) / 100 + (120 - y) / 100 * .21, (120 - y) / 100) for x, y in pts(d)]); X += w + 14
W = max(p[0] for q in polys for p in q); mx = W / 2
polys = [[(x - mx, y - .6) for x, y in q] for q in polys]
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; s.render.engine = 'CYCLES'
    p = bpy.context.preferences.addons['cycles'].preferences
    for t in ('OPTIX', 'CUDA'):
        try: p.compute_device_type = t; break
        except Exception: pass
    p.get_devices()
    for dv in p.devices: dv.use = dv.type != 'CPU'
    s.cycles.device = 'GPU'; s.cycles.samples = SAMPLES; s.cycles.use_denoising = True; s.cycles.max_bounces = 10; s.cycles.sample_clamp_indirect = 6
    s.render.film_transparent = True; s.render.resolution_x = int(806 * SC); s.render.resolution_y = int(218 * SC); s.view_settings.view_transform = 'Standard'
    s.render.image_settings.file_format = 'PNG'; s.render.image_settings.color_mode = 'RGBA'
    c = bpy.data.cameras.new('c'); o = bpy.data.objects.new('c', c); s.collection.objects.link(o); s.camera = o; c.lens = 70; o.location = (0, -.55, 14.2); o.rotation_euler = (math.radians(2.2), 0, 0)
    return s
def outline(q, name, extrude=.0, bevel=.0, res=0, offset=0, fill='BOTH', z=0, scale=1):
    c = bpy.data.curves.new(name, 'CURVE'); c.dimensions = '2D'; c.fill_mode = fill; c.extrude = extrude; c.bevel_depth = bevel; c.bevel_resolution = res; c.offset = offset
    s = c.splines.new('POLY'); s.points.add(len(q) - 1); s.use_cyclic_u = True
    for p, (x, y) in zip(s.points, q): p.co = (x, y, 0, 1)
    o = bpy.data.objects.new(name, c); bpy.context.scene.collection.objects.link(o); o.location.z = z; return o
def mat(name, **k):
    m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
    for n, v in k.items(): b.inputs[n.replace('_', ' ')].default_value = v
    return m
def rgb(h, a=1): h = h.lstrip('#'); return tuple(((int(h[i:i+2], 16) / 255 + .055) / 1.055) ** 2.4 if int(h[i:i+2], 16) > 10 else int(h[i:i+2], 16) / 3294.6 for i in (0, 2, 4)) + (a,)
def world(stops, strength=1):
    w = bpy.data.worlds.new('w'); bpy.context.scene.world = w; w.use_nodes = True; t = w.node_tree; n = t.nodes
    g = n.new('ShaderNodeTexCoord'); s = n.new('ShaderNodeSeparateXYZ'); m = n.new('ShaderNodeMapRange'); m.inputs['From Min'].default_value = -1; r = n.new('ShaderNodeValToRGB')
    t.links.new(g.outputs['Generated'], s.inputs[0]); t.links.new(s.outputs['Y'], m.inputs['Value']); t.links.new(m.outputs[0], r.inputs[0]); t.links.new(r.outputs[0], n['Background'].inputs[0]); n['Background'].inputs[1].default_value = strength
    e = r.color_ramp.elements
    for i, (p, c) in enumerate(stops):
        x = e[i] if i < 2 else e.new(p); x.position = p; x.color = rgb(c)
def light(loc, size, power, color='#ffffff', sy=None):
    l = bpy.data.lights.new('l', 'AREA'); l.energy = power; l.size = size; l.color = rgb(color)[:3]
    if sy: l.shape = 'RECTANGLE'; l.size_y = sy
    o = bpy.data.objects.new('l', l); bpy.context.scene.collection.objects.link(o); o.location = loc; o.rotation_euler = (Vector((0, 0, 0)) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); o.visible_camera = False; return o
def put(o, m): o.data.materials.append(m); return o
def inside(p, q):
    r = False; j = len(q) - 1
    for i in range(len(q)):
        if (q[i][1] > p[1]) != (q[j][1] > p[1]) and p[0] < (q[j][0] - q[i][0]) * (p[1] - q[i][1]) / (q[j][1] - q[i][1]) + q[i][0]: r = not r
        j = i
    return r
def edge(p, q):
    d = 9
    for i in range(len(q)):
        a, b = Vector(q[i]), Vector(q[(i + 1) % len(q)]); t = max(0, min(1, (Vector(p) - a).dot(b - a) / (b - a).length_squared)); d = min(d, (Vector(p) - a - t * (b - a)).length)
    return d
def grad(m, stops):
    t = m.node_tree; n = t.nodes; g = n.new('ShaderNodeTexCoord'); s = n.new('ShaderNodeSeparateXYZ'); a = n.new('ShaderNodeMapRange'); a.inputs['From Min'].default_value = -.6; a.inputs['From Max'].default_value = .6; r = n.new('ShaderNodeValToRGB')
    t.links.new(g.outputs['Object'], s.inputs[0]); t.links.new(s.outputs['Y'], a.inputs['Value']); t.links.new(a.outputs[0], r.inputs[0]); t.links.new(r.outputs[0], n['Principled BSDF'].inputs['Base Color'])
    for i, (p, c) in enumerate(stops): x = r.color_ramp.elements[i] if i < 2 else r.color_ramp.elements.new(p); x.position = p; x.color = rgb(c)
def chrome():
    world([(0, '#1a0633'), (1, '#5b8dff'), (.47, '#5a0f6a'), (.5, '#ff3f8e'), (.54, '#ffd08a'), (.6, '#fff6e6'), (.75, '#a9c4ff')], 1.0)
    m = mat('c', Base_Color=(.96, .96, 1, 1), Metallic=1, Roughness=.045); d = mat('d', Base_Color=rgb('#160428'), Metallic=.6, Roughness=.25)
    for q in polys: put(outline(q, 'b', .14, .06, 0, .045), d).location.z = -.22; put(outline(q, 'f', .05, .11, 5, -.09), m)
    light((-4, 5, 6), 3, 260); light((5, -3, 5), 2, 120, '#ff5fae')
def neon():
    world([(0, '#05030c'), (1, '#0d0a20')], .5)
    p = mat('p', Base_Color=rgb('#ff2f92'), Emission_Color=rgb('#ff2a8a'), Emission_Strength=5); b = mat('b', Base_Color=rgb('#24d7ff'), Emission_Color=rgb('#1fc4ff'), Emission_Strength=4); k = mat('k', Base_Color=rgb('#120a22'), Metallic=.7, Roughness=.32)
    g = mat('g', Base_Color=rgb('#4a4358'), Metallic=1, Roughness=.3)
    for q in polys:
        put(outline(q, 'k', .08, .02, 1, .1), k).location.z = -.3
        for off, mm, r in ((.07, p, .034), (-.085, b, .024)):
            o = outline(q, 'n', 0, 0, 0, off, 'NONE'); o.data.dimensions = '3D'; o.data.offset = 0
            # offset by hand: tubes follow a moved outline
            n = len(q); s = o.data.splines[0]; area = sum(q[i][0] * q[(i + 1) % n][1] - q[(i + 1) % n][0] * q[i][1] for i in range(n)); sg = -1 if area > 0 else 1
            for i in range(n):
                a, v, c = Vector(q[i - 1]), Vector(q[i]), Vector(q[(i + 1) % n]); e1 = (v - a).normalized(); e2 = (c - v).normalized(); n1 = Vector((-e1.y, e1.x)) * sg; n2 = Vector((-e2.y, e2.x)) * sg; h = (n1 + n2).normalized(); f = v + h * off / max(.45, h.dot(n1)); s.points[i].co = (f.x, f.y, 0, 1)
            o.data.bevel_depth = r; o.data.bevel_resolution = 6; put(o, mm)
        for x, y in q[::3]: bpy.ops.mesh.primitive_cylinder_add(radius=.02, depth=.24, location=(x, y, -.12)); bpy.context.object.data.materials.append(g)
def iced():
    world([(0, '#1a1206'), (1, '#ffffff'), (.45, '#5a3a10'), (.55, '#ffe2a0'), (.7, '#8a6a3a')], .9)
    g = mat('g', Base_Color=rgb('#ffb52e'), Metallic=1, Roughness=.12); dm = mat('m', Base_Color=(1, 1, 1, 1), Metallic=1, Roughness=.02, Emission_Color=(.75, .88, 1, 1), Emission_Strength=.16); bed = mat('bed', Base_Color=rgb('#d9e2ee'), Metallic=1, Roughness=.25)
    random.seed(4); bpy.ops.mesh.primitive_cone_add(vertices=8, radius1=.031, radius2=.015, depth=.026); gem = bpy.context.object; gem.data.materials.append(dm); gem.location = (0, 0, -50)
    for q in polys:
        put(outline(q, 'back', .16, .05, 4, .03), g).location.z = -.2; put(outline(q, 'bed', .01, 0, 0, -.05), bed).location.z = .02
        rim = outline(q, 'rim', 0, 0, 0, 0, 'NONE'); rim.data.dimensions = '3D'; rim.data.bevel_depth = .05; rim.data.bevel_resolution = 5; rim.location.z = .02; put(rim, g)
        st = .058; x0 = min(p[0] for p in q); x1 = max(p[0] for p in q); r = 0; y = -.6
        while y < .62:
            x = x0 + (st / 2 if r % 2 else 0)
            while x < x1:
                if inside((x, y), q) and edge((x, y), q) > .07:
                    o = gem.copy(); bpy.context.scene.collection.objects.link(o); o.location = (x, y, .045); o.rotation_euler = (random.uniform(-.32, .32), random.uniform(-.32, .32), random.uniform(0, 3))
                x += st
            y += st * .87; r += 1
    for i in range(16): light((random.uniform(-8, 8), random.uniform(-6, 6), random.uniform(4, 9)), .9, 110)
    light((0, 6, 5), 5, 260, '#fff2d8', 1)
def candy():
    world([(0, '#40106a'), (1, '#ffffff'), (.5, '#c86bff')], .55)
    m = mat('m', Roughness=.16, Coat_Weight=1, Coat_Roughness=.03, Subsurface_Weight=.15); grad(m, [(0, '#ff7a1a'), (1, '#6a2bff'), (.5, '#ff1f8f')]); d = mat('d', Base_Color=rgb('#fff4fb'), Roughness=.25, Coat_Weight=1)
    for q in polys: put(outline(q, 'b', .02, .09, 6, .055), d).location.z = -.2; put(outline(q, 'f', .015, .15, 12, -.125), m).location.z = .02
    light((-2, 5, 7), 5, 420, '#ffffff', .7); light((4, -4, 6), 2, 140, '#ffb0e0'); light((-6, -1, 5), 1.2, 120, '#9ad0ff')
def ice():
    world([(0, '#06264f'), (1, '#ffffff'), (.45, '#1677d6'), (.56, '#bfe9ff'), (.7, '#ffffff')], .8)
    m = mat('m', Roughness=.1, IOR=1.31, Transmission_Weight=.35, Subsurface_Weight=.5, Coat_Weight=1, Coat_Roughness=.03); m.node_tree.nodes['Principled BSDF'].inputs['Subsurface Radius'].default_value = (.1, .3, .6)
    t = m.node_tree; n = t.nodes; g = n.new('ShaderNodeTexCoord'); v = n.new('ShaderNodeTexVoronoi'); v.feature = 'DISTANCE_TO_EDGE'; v.inputs['Scale'].default_value = 2.6; nz = n.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 3; nz.inputs['Detail'].default_value = 6
    mx1 = n.new('ShaderNodeVectorMath'); mx1.operation = 'MULTIPLY_ADD'; mx1.inputs[1].default_value = (.5, .5, .5); t.links.new(nz.outputs['Color'], mx1.inputs[0]); t.links.new(g.outputs['Object'], mx1.inputs[2]); t.links.new(mx1.outputs[0], v.inputs['Vector']); t.links.new(g.outputs['Object'], nz.inputs['Vector'])
    s = n.new('ShaderNodeSeparateXYZ'); a = n.new('ShaderNodeMapRange'); a.inputs['From Min'].default_value = -.6; a.inputs['From Max'].default_value = .6; c = n.new('ShaderNodeValToRGB'); t.links.new(g.outputs['Object'], s.inputs[0]); t.links.new(s.outputs['Y'], a.inputs['Value']); t.links.new(a.outputs[0], c.inputs[0])
    for i, (p, h) in enumerate([(0, '#0b52c9'), (1, '#f4fcff'), (.45, '#3fb4ff'), (.75, '#bdeaff')]): x = c.color_ramp.elements[i] if i < 2 else c.color_ramp.elements.new(p); x.position = p; x.color = rgb(h)
    k = n.new('ShaderNodeValToRGB'); k.color_ramp.elements[0].color = (1, 1, 1, 1); k.color_ramp.elements[1].color = (0, 0, 0, 1); k.color_ramp.elements[1].position = .035; t.links.new(v.outputs['Distance'], k.inputs[0])
    mix = n.new('ShaderNodeMix'); mix.data_type = 'RGBA'; mix.inputs[7].default_value = (1, 1, 1, 1); t.links.new(k.outputs[0], mix.inputs[0]); t.links.new(c.outputs[0], mix.inputs[6]); b = n['Principled BSDF']; t.links.new(mix.outputs[2], b.inputs['Base Color'])
    bp = n.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = .35; bp.inputs['Distance'].default_value = .06; t.links.new(nz.outputs[0], bp.inputs['Height']); t.links.new(bp.outputs[0], b.inputs['Normal'])
    d = mat('d', Base_Color=rgb('#041d45'), Metallic=.5, Roughness=.2, Coat_Weight=1)
    for q in polys: put(outline(q, 'b', .12, .05, 1, .05), d).location.z = -.24; put(outline(q, 'f', .05, .11, 2, -.095), m)
    light((-3, 5, 6), 3, 260, '#eaf8ff', .6); light((5, -2, 5), 1.5, 160, '#58b8ff')
def blackout():
    world([(0, '#020304'), (1, '#cfd8dd'), (.5, '#0a0d0f'), (.56, '#59646b'), (.62, '#14181b')], .8)
    m = mat('m', Base_Color=rgb('#0b0d0f'), Metallic=.9, Roughness=.2, Coat_Weight=1, Coat_Roughness=.05); g = mat('g', Base_Color=rgb('#b6ff1f'), Emission_Color=rgb('#a4ff14'), Emission_Strength=1.0)
    for q in polys: put(outline(q, 'led', .02, 0, 0, .075), g).location.z = -.2; put(outline(q, 'f', .06, .1, 2, -.1), m)
    light((-3, 5, 5), 4, 300, '#ffffff', .5); light((4, 4, 6), 2, 120, '#dfffe0', .4)
for n in which:
    s = reset(); globals()[n](); s.render.filepath = os.path.join(out, n + '.png'); bpy.ops.render.render(write_still=True); print('DONE', n)
