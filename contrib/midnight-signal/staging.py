"""Scenery, lighting and particles for the private event module."""

import math
import struct

from pykotor.extract.installation import Installation, SearchLocation
from pykotor.resource.formats.gff import bytes_gff, read_gff
from pykotor.resource.formats.mdl import read_mdl, write_mdl
from pykotor.resource.formats.mdl.mdl_data import (
    MDL, MDLController, MDLControllerRow, MDLEmitter, MDLFace, MDLLight, MDLMesh, MDLNode,
)
from pykotor.resource.formats.mdl.mdl_types import MDLClassification, MDLControllerType as C, MDLDynamicType
from pykotor.resource.formats.twoda import TwoDA, bytes_2da, read_2da
from pykotor.resource.type import ResourceType as T
from utility.common.geometry import Vector2, Vector3, Vector4


PALETTE = {
    "ms_hull": (157, 177, 182), "ms_trim": (33, 54, 65), "ms_glass": (82, 214, 235),
    "ms_orange": (234, 133, 57), "ms_cable": (34, 30, 30), "ms_gold": (255, 180, 63),
    "ms_green": (45, 136, 103), "ms_red": (209, 58, 72), "ms_blue": (77, 155, 224),
    "ms_fabric": (151, 40, 55),
}


def texture(size, color, alpha):
    header = struct.pack("<BBB5xHHHHBB", 0, 0, 2, 0, 0, size, size, 32, 0x28)
    r, g, b = color
    pixels = bytes(channel for y in range(size) for x in range(size)
                   for channel in (b, g, r, alpha(x, y)))
    return header + pixels


def model(name, half_width, half_length, height):
    result = MDL()
    result.name = result.root.name = name
    result.classification = MDLClassification.PLACEABLE
    result.supermodel = "NULL"
    result.bmin = Vector3(-half_width, -half_length, -height)
    result.bmax = Vector3(half_width, half_length, height)
    result.radius = math.hypot(half_width, half_length, height)
    return result


def child(parent, name, xyz):
    node = MDLNode()
    node.name = name
    node.position = Vector3(*xyz)
    parent.children.append(node)
    return node


def controllers(node, values):
    for kind, value in values.items():
        parts = list(value) if isinstance(value, tuple) else [value]
        node.controllers.append(MDLController(kind, [MDLControllerRow(0.0, parts)]))


def panel(parent, name, material, vertices, quads, glow=None):
    node = child(parent, name, (0, 0, 0))
    mesh = node.mesh = MDLMesh()
    mesh.texture_1 = material
    mesh.bb_min = Vector3(*(min(p[axis] for p in vertices) for axis in range(3)))
    mesh.bb_max = Vector3(*(max(p[axis] for p in vertices) for axis in range(3)))
    mesh.radius = max(math.hypot(*p) for p in vertices)
    for quad in quads:
        corners = [Vector3(*vertices[index]) for index in quad]
        edge_a, edge_b = corners[1] - corners[0], corners[2] - corners[0]
        normal = Vector3(edge_a.y * edge_b.z - edge_a.z * edge_b.y,
                         edge_a.z * edge_b.x - edge_a.x * edge_b.z,
                         edge_a.x * edge_b.y - edge_a.y * edge_b.x)
        length = math.hypot(normal.x, normal.y, normal.z)
        normal = Vector3(normal.x / length, normal.y / length, normal.z / length)
        start = len(mesh.vertex_positions)
        mesh.vertex_positions.extend(corners)
        mesh.vertex_normals.extend([normal] * 4)
        mesh.vertex_uv1.extend([Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1)])
        for a, b, c in ((0, 1, 2), (0, 2, 3)):
            face = MDLFace()
            face.v1, face.v2, face.v3 = start + a, start + b, start + c
            face.normal = normal
            mesh.faces.append(face)
    mesh.indices_counts = [3 * len(mesh.faces)]
    mesh.indices_offsets = [0]
    if glow:
        controllers(node, {C.SELFILLUMCOLOR: glow})


def tapered_box(parent, name, material, center, half, taper=(1, 1), glow=None):
    x, y, z = center
    a, b, c = half
    vertices = [(x + sign_x * a * (taper[0] if top else 1),
                 y + sign_y * b * (taper[1] if top else 1), z + (c if top else -c))
                for top in (False, True)
                for sign_x, sign_y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    panel(parent, name, material, vertices,
          ((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)), glow)


def shuttle():
    result = model("ms_shuttle", 2.3, 3.2, 2.4)
    root = result.root
    tapered_box(root, "hull", "ms_hull", (0, 0, .74), (1.05, 2.12, .43), (.84, .89))
    tapered_box(root, "cockpit", "ms_glass", (0, -1.05, 1.24), (.72, .74, .26),
                (.75, .7), (.10, .45, .60))
    tapered_box(root, "cabin", "ms_trim", (0, .57, 1.17), (.87, .83, .23), (.87, .9))
    for sign, side in ((-1, "port"), (1, "starboard")):
        tapered_box(root, "nacelle_" + side, "ms_trim", (sign * 1.17, .58, .69), (.33, 1.03, .34), (.80, .89))
        tapered_box(root, "paint_" + side, "ms_orange", (sign * 1.17, .52, 1.02), (.25, .48, .026))
        tapered_box(root, "nav_" + side, "ms_glass", (sign * 1.21, 1.59, .70), (.23, .046, .17),
                    glow=(.06, .48, .7))
        tapered_box(root, "skid_" + side, "ms_trim", (sign * .77, 0, .18), (.14, 1.23, .13))
    return result


def festive_hall():
    result = model("ms_hall", 6.2, 5.3, 3.7)
    root = result.root
    for side, sign in (("west", -1), ("east", 1)):
        x = sign * 4.7
        for led in range(12):
            y = -2.6 + led * .47
            z = 2.66 + .14 * math.cos(led * math.pi / 5.5)
            tapered_box(root, f"{side}_wire_{led}", "ms_cable", (x, y, z), (.018, .27, .018))
            color = ("ms_gold", "ms_red", "ms_blue", "ms_green")[led % 4]
            glow = tuple(channel / 255 for channel in PALETTE[color])
            tapered_box(root, f"{side}_lamp_{led}", color, (x, y, z - .096), (.063, .063, .11), (.52, .52), glow)
        light = child(root, side + "_light", (sign * 3.7, .4, 2.5))
        light.light = MDLLight()
        light.light.light_priority = 4
        light.light.affect_dynamic = True
        controllers(light, {C.COLOR: (1, .53, .25), C.RADIUS: 7.0, C.MULTIPLIER: 2.0})
        # Keep the display behind the crew, clear of the transmitter and cargo consoles.
        tree_x, tree_y = (-2.85, 4.1) if sign < 0 else (4.25, 4.4)
        tapered_box(root, side + "_base", "ms_trim", (tree_x, tree_y, .15), (.45, .45, .15), (.84, .84))
        for tier in range(3):
            width = .77 - tier * .18
            tapered_box(root, f"{side}_tree_{tier}", "ms_green", (tree_x, tree_y, .58 + .45 * tier),
                        (width, width, .32), (.18, .18))
        tapered_box(root, side + "_star", "ms_gold", (tree_x, tree_y, 1.9), (.13, .13, .16), (.4, .4), (.9, .53, .15))
        gift_x = tree_x - sign * 1.03
        tapered_box(root, side + "_parcel", "ms_fabric", (gift_x, tree_y, .18), (.32, .27, .18))
        tapered_box(root, side + "_ribbon", "ms_gold", (gift_x, tree_y, .372), (.07, .27, .014))
    return result


def emitter(root, name, xyz, angles, values, blend, render="Normal"):
    node = child(root, name, xyz)
    pitch, yaw = (math.radians(angle) / 2 for angle in angles)
    node.orientation = Vector4(math.sin(pitch) * math.cos(yaw), math.sin(pitch) * math.sin(yaw),
                               math.cos(pitch) * math.sin(yaw), math.cos(pitch) * math.cos(yaw))
    fx = node.emitter = MDLEmitter()
    fx.update, fx.render, fx.blend = "Fountain", render, blend
    fx.x_grid = fx.y_grid = 1
    fx.texture = "ms_flake"
    fx.loop = 1
    controllers(node, {C.FRAMESTART: 0, C.FRAMEEND: 0, C.PERCENTMID: .5, **values})


def snow():
    result = model("ms_snow", 5, 12, 4)
    for j, (pitch, yaw, rate, size) in enumerate(((110, 13, 195, .13), (104, -8, 115, .085))):
        emitter(result.root, f"snow_{j}", (0, 0, 0), (pitch, yaw), {
            C.BIRTHRATE: rate, C.LIFEEXP: 1.12, C.VELOCITY: 6.0, C.RANDVEL: 3.0,
            C.XSIZE: 720, C.YSIZE: 350, C.SPREAD: .39,
            C.SIZESTART: size, C.SIZEMID: size, C.SIZEEND: size * .5,
            C.ALPHASTART: .16, C.ALPHAMID: .80, C.ALPHAEND: 0,
            C.COLORSTART: (.69, .81, 1), C.COLORMID: (.88, .95, 1), C.COLOREND: (.69, .81, 1),
        }, "Normal", "Motion_Blur" if j == 0 else "Normal")
    return result


def frost_models():
    def round_part(asset,name,center,radii,tex,glow=None):
        pts,faces=[],[]
        for j in range(13):
            v=(j/12-.5)*3.125
            for i in range(24):
                u=math.pi*i/12
                pts.append(tuple(a+b*c for a,b,c in zip(center,radii,(math.cos(v)*math.cos(u),math.cos(v)*math.sin(u),math.sin(v)))))
                if j:
                    p=(j-1)*24+i
                    q=(j-1)*24+(i+1)%24
                    faces.append((p,q,q+24,p+24))
        panel(asset.root,name,tex,pts,faces,glow or ((.85,.89,.92) if tex=="ms_icewhite" else (.46,.04,.05) if tex=="ms_redwool" else (.055,.055,.07)))
    body=model("ms_sbody",1,1,2)
    round_part(body,"packed",(0,0,.49),(.59,.59,.56),"ms_icewhite")
    round_part(body,"chest",(0,0,1.13),(.44,.44,.44),"ms_icewhite")
    for j in range(3):
        round_part(body,"button"+str(j),(0,-.415,1.0+j*.14),(.055,.06,.055),"ms_cable")
    yield body
    dome=scene_lights("ms_shead",[((0,-.38,1.82),(.18,.79,1),.6,.33)])
    round_part(dome,"dome",(0,0,1.64),(.395,.395,.34),"ms_icewhite")
    round_part(dome,"band",(0,0,1.64),(.41,.41,.13),"ms_cable")
    round_part(dome,"sensor",(0,-.396,1.66),(.102,.07,.092),"ms_gold",(.1,1,1))
    round_part(dome,"scarf",(0,0,1.409),(.39,.39,.082),"ms_redwool")
    tapered_box(dome.root,"tail","ms_redwool",(.19,-.38,1.22),(.074,.042,.19))
    yield dome
    star=model("ms_bauble",.2,.2,.3)
    round_part(star,"bauble",(0,0,0),(.085,.085,.098),"ms_gold",(1,.52,.11))
    tapered_box(star.root,"thread","ms_gold",(0,0,.16),(.006,.006,.08))
    yield star
    steam=model("ms_steam",1,1,2)
    emitter(steam.root,"vapor",(0,0,0),(0,0),{
        C.BIRTHRATE:22,C.LIFEEXP:1.55,C.VELOCITY:.76,C.SPREAD:.43,C.RANDVEL:.22,C.GRAV:0,
        C.SIZESTART:.18,C.SIZEMID:.60,C.SIZEEND:1.04,C.ALPHASTART:.21,C.ALPHAMID:.12,C.ALPHAEND:0,
        C.COLORSTART:(.87,.94,1),C.COLORMID:(.83,.91,1),C.COLOREND:(1,1,1)
    },"Normal","Normal")
    yield steam
    cap=model("ms_warmcap",.3,.3,.3)
    round_part(cap,"wool",(0,0,.057),(.132,.134,.109),"ms_redwool")
    round_part(cap,"trim",(0,0,0),(.143,.148,.029),"ms_icewhite")
    round_part(cap,"pompom",(.04,0,.167),(.045,.044,.042),"ms_icewhite")
    yield cap


def action_effects():
    for name in ("ms_ball", "ms_powder", "ms_repair"):
        fx = model(name, 2, 2, 2)
        ball, hot = name == "ms_ball", name == "ms_repair"
        size = .29 if ball else .105 if hot else .19
        color = (1, .52, .13) if hot else (.85, .95, 1)
        for i, yaw in enumerate([0] if ball else [0, 120, 240]):
            emitter(fx.root, f"fx_{i}", (0,0,0), (62, yaw), {
                C.BIRTHRATE: 96 if ball else 51, C.LIFEEXP: .09 if ball else .32,
                C.VELOCITY: .01 if ball else 2.7 if hot else 1.65,
                C.RANDVEL: 0 if ball else 1.0, C.SPREAD: 1.4, C.GRAV: 0 if ball else 4,
                C.SIZESTART: size, C.SIZEMID: size * .82, C.SIZEEND: .015,
                C.ALPHASTART: 1, C.ALPHAMID: .86, C.ALPHAEND: 0,
                C.COLORSTART: (1,1,.9) if hot else color, C.COLORMID: color,
                C.COLOREND: (1,.16,.03) if hot else (.53,.73,1),
            }, "Lighten" if hot else "Normal", "Motion_Blur" if hot else "Normal")
        yield fx


def fireworks(cinematic=False):
    result = model("ms_fireworks", 3, 3, 3)
    for i, (angles, color) in enumerate((((64, 0), (1, .58, .10)), ((72, 125), (.36, .86, 1)),
                                         ((78, 240), (1, .24, .45)))):
        emitter(result.root, f"spark_{i}", (0, 0, 0), angles, {
            C.BIRTHRATE: 135 if cinematic else 112, C.LIFEEXP: .86 if cinematic else .72,
            C.VELOCITY: 5.2 if cinematic else 3.3, C.RANDVEL: 2,
            C.SPREAD: 1.65, C.GRAV: 1.6,
            C.SIZESTART: .3 if cinematic else .16, C.SIZEMID: .16 if cinematic else .12, C.SIZEEND: .015,
            C.ALPHASTART: 1, C.ALPHAMID: .78, C.ALPHAEND: 0,
            C.COLORSTART: color, C.COLORMID: color, C.COLOREND: color,
        }, "Lighten")
    return result


def add_scene_lights(root, lamps, ambient, prefix="light"):
    for index, (position, color, radius, brightness) in enumerate(lamps):
        light = child(root, f"{prefix}_{index}", position)
        light.light = MDLLight()
        light.light.light_priority = 0
        light.light.dynamic_type = MDLDynamicType.DYNAMIC
        light.light.ambient_only = ambient
        light.light.affect_dynamic = True
        controllers(light, {C.COLOR: color, C.RADIUS: radius, C.MULTIPLIER: brightness})


def scene_lights(name, lamps, ambient=False):
    result = model(name, 7, 7, 5)
    add_scene_lights(result.root, lamps, ambient)
    return result


def telos_tree(installation, hall):
    """Keep the original tree meshes and diffuse textures, without the room lightmap."""
    get = lambda kind: installation.resource("231tela", kind, [SearchLocation.CHITIN]).data
    mdl, mdx = get(T.MDL), get(T.MDX)
    original = read_mdl(mdl, source_ext=mdx)
    names = {"tree_small01", "tree_small_leaves01"}
    nodes = {node.name.lower(): node for node in original.root.children if node.name.lower() in names}
    if nodes.keys() != names:
        raise ValueError("The two Telos tree meshes were not found in 231tela")

    data_start = 12
    root = data_start + struct.unpack_from("<I", mdl, data_start + 40)[0]
    children, count = struct.unpack_from("<II", mdl, root + 44)
    node_offsets = struct.unpack_from(f"<{count}I", mdl, data_start + children)
    offsets_by_id = {struct.unpack_from("<H", mdl, data_start + offset + 2)[0]: offset for offset in node_offsets}
    trunk = nodes["tree_small01"]
    ground = trunk.position.z + trunk.mesh.bb_min.z
    treetop = max(node.position.z + node.mesh.bb_max.z for node in nodes.values())
    scale = 2.76 / (treetop - ground)
    tree_x, tree_y = -0.75, 4.0
    for node in nodes.values():
        # The K2 room keeps the render vertices in MDX. PyKotor returns zero UVs
        # for these nodes, so take the diffuse UV channel from the same buffer.
        header = data_start + offsets_by_id[node.node_id] + 80
        stride, _, position, normal, _, uv = struct.unpack_from("<6I", mdl, header + 252)
        vertices = struct.unpack_from("<H", mdl, header + 304)[0]
        start = struct.unpack_from("<I", mdl, header + 332)[0]
        mesh = node.mesh
        mesh.vertex_positions = [Vector3(*(v * scale for v in struct.unpack_from(
            "<3f", mdx, start + row * stride + position))) for row in range(vertices)]
        mesh.vertex_normals = [Vector3(*struct.unpack_from("<3f", mdx, start + row * stride + normal))
                               for row in range(vertices)]
        mesh.vertex_uv1 = [Vector2(*struct.unpack_from("<2f", mdx, start + row * stride + uv))
                           for row in range(vertices)]
        mesh.texture_2 = ""
        mesh.has_lightmap = False
        mesh.vertex_uv2 = []
        mesh.bb_min = Vector3(mesh.bb_min.x * scale, mesh.bb_min.y * scale, mesh.bb_min.z * scale)
        mesh.bb_max = Vector3(mesh.bb_max.x * scale, mesh.bb_max.y * scale, mesh.bb_max.z * scale)
        mesh.radius *= scale
        mesh.indices_counts = [3 * len(mesh.faces)]
        mesh.indices_offsets = [0]
        mesh.inverted_counters = []
        tree_part = child(hall.root, node.name, (
            tree_x + (node.position.x - trunk.position.x) * scale,
            tree_y + (node.position.y - trunk.position.y) * scale,
            (node.position.z - ground) * scale,
        ))
        tree_part.orientation = node.orientation
        tree_part.mesh = mesh
        if node.name.lower() == "tree_small_leaves01":
            # Retain the stock leaf mesh's low self illumination after moving it indoors.
            controllers(tree_part, {C.SELFILLUMCOLOR: (.149, .149, .149)})

    # One amber strand winds inward as it climbs the stock canopy.
    strand = []
    for index in range(21):
        rotation = index * math.tau / 14 - 1.1
        radius = .77 - .012 * index
        strand.append((tree_x + radius * math.cos(rotation), tree_y + radius * math.sin(rotation),
                       1.53 + index * .043))
    for index, (x, y, z) in enumerate(strand):
        tapered_box(hall.root, f"strand_{index}", "ms_gold", (x, y, z), (.023, .023, .032),
                    (.65, .65), (.87, .46, .14))
        if index + 1 < len(strand):
            nx, ny, nz = strand[index + 1]
            panel(hall.root, f"tree_cable_{index}", "ms_cable",
                  [(x, y, z + .018), (nx, ny, nz + .018), (nx, ny, nz + .034), (x, y, z + .034)],
                  [(0, 1, 2, 3), (3, 2, 1, 0)])


def reception_garland(hall):
    for index in range(17):
        x = -2.72 + index * .34
        y = 6.0 - .098 * x * x
        z = 2.43 + .22 * (x / 2.72) ** 2
        tapered_box(hall.root, f"strand_{index}", "ms_gold", (x, y, z), (.028, .028, .039),
                    (.65, .65), (1, .56, .19))
        if index < 16:
            next_x = x + .34
            next_y = 6.0 - .098 * next_x * next_x
            next_z = 2.43 + .22 * (next_x / 2.72) ** 2
            panel(hall.root, f"cable_{index}", "ms_cable",
                  [(x, y, z + .032), (next_x, next_y, next_z + .032),
                   (next_x, next_y, next_z + .048), (x, y, z + .048)],
                  [(0, 1, 2, 3), (3, 2, 1, 0)])


def apparition(installation, archive):
    """Pose the four retail skin meshes as a single, shadowless vision for shot 113."""
    get = lambda kind: installation.resource("c_rakghoul", kind, [SearchLocation.CHITIN]).data
    mdl, mdx = get(T.MDL), get(T.MDX)
    original = read_mdl(mdl, source_ext=mdx)
    nodes = {node.node_id: node for node in original.root.children}
    root = 12 + struct.unpack_from("<I", mdl, 52)[0]
    children, count = struct.unpack_from("<II", mdl, root + 44)
    figure = model("ms_starweird", 1.6, 1.6, 2.5)
    archive.set_data("ms_umbra", T.TGA, texture(4, (2, 4, 8), lambda x, y: 255))

    # Local +Y points up the corridor towards the lens.
    def oriented(x, y, z):
        return (.8 * x - .6 * y, .6 * x + .8 * y, z)

    def pose(x, y, z):
        x -= .017
        if z > 1.15 and abs(x) > .26:
            # Drop the extended arms from their bind pose and let the claws hang.
            side = math.copysign(1, x)
            reach, height = abs(x) - .26, z - 1.34
            x = side * (.26 + .40 * reach + .9165 * height)
            z = 1.34 - .9165 * reach + .40 * height
        elif z < .94:
            # Draw the legs together and taper the trailing feet into the darkness.
            x *= .20 + .80 * (z / .94) ** 2
        return oriented(x * .86, -y, 1.22 * z)

    for offset in struct.unpack_from(f"<{count}I", mdl, 12 + children):
        node = nodes[struct.unpack_from("<H", mdl, 14 + offset)[0]]
        if node.name.lower() not in {"ghoul", "head", "larm", "rarm"}:
            continue
        header = 12 + offset + 80
        stride, _, position = struct.unpack_from("<3I", mdl, header + 252)
        size = struct.unpack_from("<H", mdl, header + 304)[0]
        start = struct.unpack_from("<I", mdl, header + 332)[0]
        part = child(figure.root, node.name, (0, 0, 0))
        mesh = part.mesh = MDLMesh()
        mesh.texture_1 = "ms_umbra"
        mesh.shadow = False
        mesh.faces = node.mesh.faces
        mesh.indices_counts = [len(mesh.faces) * 3]
        mesh.indices_offsets = [0]
        for i in range(size):
            point = struct.unpack_from("<3f", mdx, start + i * stride + position)
            mesh.vertex_positions.append(Vector3(*pose(*point)))
            mesh.vertex_normals.append(Vector3(-.6, .8, 0))
            mesh.vertex_uv1.append(Vector2(.5, .5))
        mesh.bb_min, mesh.bb_max = figure.bmin, figure.bmax
        mesh.radius = figure.radius
    if len(figure.root.children) != 4:
        raise ValueError("Incomplete apparition geometry")

    # Feathered blue-white eyes, with a bright core and a faint outer bloom.
    def glow(x, y):
        r = math.hypot((x - 63.5) / 63.5, (y - 63.5) / 63.5)
        return int(255 * min(1, 2 * math.exp(-24 * r*r) + .32 * math.exp(-5 * r*r)))

    eye = bytearray(texture(128, (170, 235, 255), glow))
    for offset in range(18, len(eye), 4):
        intensity = eye[offset + 3]
        eye[offset:offset+4] = bytes((intensity, intensity * 235 // 255, intensity * 170 // 255, 255))
    archive.set_data("ms_eyes", T.TGA, bytes(eye))
    archive.set_data("ms_eyes", T.TXI, b"blending additive\n")
    for side in (-1, 1):
        corners = [oriented(side * .058 + x, .315, 1.992 + z + side * x * .25)
                   for x, z in ((-.103, -.058), (.103, -.058), (.103, .058), (-.103, .058))]
        panel(figure.root, "eye_l" if side < 0 else "eye_r", "ms_eyes", corners,
              [(3, 2, 1, 0)], (1, 1, 1))

    # Darken the baked corridor lighting only while the apparition is on camera.
    shade = model("ms_arg_rim", 2, 2, 2)
    def darkness(x, y):
        radius = math.hypot((x - 127.5) / 50, (y - 127.5) / 48)
        return int(255 * (.995 - .24 * math.exp(-radius * radius)))

    archive.set_data("ms_dusk", T.TGA, texture(256, (1, 4, 9), darkness))
    panel(shade.root, "dusk", "ms_dusk",
          [oriented(x, 0, z) for x, z in ((-1, -.65), (1, -.65), (1, .65), (-1, .65))],
          [(3, 2, 1, 0)], (1, 1, 1))
    controllers(shade.root.children[-1], {C.ALPHA: .94})
    return figure, shade


def serialize(asset):
    for index, node in enumerate(asset.all_nodes()):
        node.node_id = index
    mdl, mdx = bytearray(), bytearray()
    write_mdl(asset, mdl, target_ext=mdx)

    # PyKotor reserves the index pointer, but leaves it zero for newly built meshes.
    # These models have only direct children and each mesh has one index array.
    data_start = 12
    root = data_start + struct.unpack_from("<I", mdl, data_start + 40)[0]
    children, count = struct.unpack_from("<II", mdl, root + 44)
    offsets = struct.unpack_from(f"<{count}I", mdl, data_start + children)
    for node, offset in zip(asset.root.children, offsets, strict=True):
        if node.mesh:
            mesh_header = data_start + offset + 80
            index_pointer, array_count = struct.unpack_from("<II", mdl, mesh_header + 188)
            index_data = index_pointer + 4
            indices = [index for face in node.mesh.faces for index in (face.v1, face.v2, face.v3)]
            assert array_count == 1
            assert struct.unpack_from(f"<{len(indices)}H", mdl, data_start + index_data) == tuple(indices)
            struct.pack_into("<I", mdl, data_start + index_pointer, index_data)
    return mdl, mdx or b"\x00"


def add_staging(game, mod_root, archive, git, panel_template, rescue=False, tree_preview=False, production=False,
                cinematic=False):
    installation = Installation(game)
    table_asset = installation.resource("placeables", T.TwoDA, [SearchLocation.CHITIN])
    table = read_2da(table_asset.data)
    placeable_patch = TwoDA(table.get_headers())
    appearances = {}
    if rescue:
        if tree_preview:
            hall = scene_lights("ms_hall", [
                ((-2.7, 0.6, 2.8), (1, .73, .49), 9.0, .62),
                ((3.0, 1.0, 2.5), (1, .71, .47), 9.0, .69),
                ((0, -2.9, 2.3), (1, .75, .52), 8.0, .32),
            ], ambient=True)
            add_scene_lights(hall.root, [
                ((-2.0, 3.2, 3.3), (1, .82, .56), 3.3, .50),
            ], ambient=False, prefix="tree_light")
            telos_tree(installation, hall)
        else:
            hall = scene_lights("ms_hall", [
                ((-2.7, 0.6, 2.8), (1, .63, .34), 10.0, 1.35),
                ((3.0, 1.0, 2.5), (1, .60, .30), 10.0, 1.45),
                ((0, -2.9, 2.3), (1, .69, .37), 9.0, .8),
            ], ambient=True)
            reception_garland(hall)
        landing = (
            scene_lights("ms_beacon_glow", [((0, 0, .8), (.2, .95, .63), 3.2, 2.8)]),
            scene_lights("ms_approach", [((0, 0, 1.8), (1, .40, .095), 6.5, 3.0)]),
            scene_lights("ms_route_light", [((0, 0, .68), (.04, 1.0, .24), 4.8, 2.45)]),
            hall,
        )
    else:
        landing = (shuttle(), festive_hall())
    if cinematic:
        ornaments = scene_lights("ms_tree_stars", [((0,0,2.1), (1,.62,.22), 2.0,.38)])
        for i in range(9):
            angle = i * 2.4
            z = 1.28 + i * .15
            radius = .80 - .045 * i
            tapered_box(ornaments.root, f"bead_{i}", "ms_gold",
                        (radius * math.sin(angle), radius * math.cos(angle), z),
                        (.04,.04,.055), (.8,.8), (1,.65,.16))
        landing += (
            ornaments,*frost_models(),
            scene_lights("ms_power_lamp", [((0, 0, 1.5), (.31, .75, .88), 4.2, 1.1)]),
            scene_lights("ms_heat_lamp", [((0, 0, 1.05), (1.0, .52, .23), 5.4, .77)]),
            scene_lights("ms_pad_lamp", [((0, 0, .7), (.30, .93, .66), 7.0, 2.2)]),
            scene_lights("ms_final_lamp", [
                ((-2.8, 0, 2.5), (.23, .62, 1), 4.2, .75),
                ((1.7, 0, 2.8), (1, .47, .24), 5.2, .62),
            ]),
            *apparition(installation, archive),
        )
    for asset in (snow(), fireworks(cinematic), *landing, *action_effects()):
        mdl, mdx = serialize(asset)
        archive.set_data(asset.name, T.MDL, mdl)
        archive.set_data(asset.name, T.MDX, mdx)
        appearances[asset.name] = table.add_row(cells={"label": asset.name, "modelname": asset.name})
        placeable_patch.add_row(str(appearances[asset.name]), {"label": asset.name, "modelname": asset.name})
    if cinematic:
        # A decorative gift uses the stock case art without its blocking PWK.
        model_name = "ms_gift_art"
        for kind in (T.MDL, T.MDX):
            stock = installation.resource("plc_bag02", kind, [SearchLocation.CHITIN])
            archive.set_data(model_name, kind, stock.data)
        appearances["ms_giftbox"] = table.add_row(cells={"label": "ms_giftbox", "modelname": model_name})
        placeable_patch.add_row(str(appearances["ms_giftbox"]), {"label": "ms_giftbox", "modelname": model_name})
    if cinematic:
        appearances["ms_glimpse"]=appearances["ms_starweird"]
        for material,rgb in (("ms_icewhite",(202,222,230)),("ms_redwool",(169,29,30))):
            archive.set_data(material,T.TGA,texture(8,rgb,lambda x,y:255))
    override = mod_root / "Override"
    override.mkdir(exist_ok=True, parents=True)
    if cinematic:
        for name,kind,ext in [('ms_warmcap',T.MDL,'mdl'),('ms_warmcap',T.MDX,'mdx'),('ms_redwool',T.TGA,'tga'),('ms_icewhite',T.TGA,'tga')]:
            (override/f'{name}.{ext}').write_bytes(archive.get(name,kind))
    (override / ("ms_placeables.2da" if production else "placeables.2da")).write_bytes(
        bytes_2da(placeable_patch if production else table))
    arrival_sound = radio_sound = heater_sound = radio_static = 0
    if rescue:
        if tree_preview:
            # The retail foliage uses numeric TXI mode 2. Match its cutout in this engine.
            if production:
                archive.set_data("tel_bra01", T.TXI, b"blending punchthrough\n")
            else:
                (override / "tel_bra01.txi").write_text("blending punchthrough\n", encoding="ascii")
        else:
            (override / "tel_bra01.txi").unlink(missing_ok=True)
        effects = read_2da(installation.resource("visualeffects", T.TwoDA, [SearchLocation.CHITIN]).data)
        arrival_sound = max(int(label) for label in effects.get_labels() if label.isdecimal()) + 1
        if production:
            effects = TwoDA(effects.get_headers())
        effects.add_row(str(arrival_sound), {"label": "MS_AIRLOCK_ARRIVAL", "type_fd": "F",
                                             "soundimpact": "mgs_engine_01"})
        if tree_preview:
            radio_sound = arrival_sound + 1
            effects.add_row(str(radio_sound), {"label": "MS_AIRLOCK_RADIO", "type_fd": "F",
                                               "soundimpact": "al_beeplight"})
        if cinematic:
            heater_sound = radio_sound + 1
            radio_static = heater_sound + 1
            effects.add_row(str(heater_sound), {"label": "MS_HEATER_RESTART", "type_fd": "F",
                                                "soundimpact": "amb_compa_03"})
            effects.add_row(str(radio_static), {"label": "MS_RADIO_LOST", "type_fd": "F",
                                                "soundimpact": "amb_radioa_02"})
            effects.add_row(str(radio_static + 1), {"label": "MS_RATCHET", "type_fd": "F",
                                                    "soundimpact": "ms_ratchet"})
        (override / ("ms_vfx.2da" if production else "visualeffects.2da")).write_bytes(bytes_2da(effects))
    for name, appearance in appearances.items():
        obj = read_gff(panel_template)
        obj.root.set_string("Tag", name)
        obj.root.set_resref("TemplateResRef", name)
        obj.root.set_resref("Conversation", "")
        obj.root.set_resref("OnUsed", "")
        obj.root.set_uint8("Useable", 0)
        obj.root.set_uint8("Static", 0)
        obj.root.set_uint32("Appearance", appearance)
        archive.set_data(name, T.UTP, bytes_gff(obj, T.UTP))
        if cinematic and name == "ms_snow":
            obj.root.set_string("Tag", "ms_pad_snow")
            obj.root.set_resref("TemplateResRef", "ms_pad_snow")
            archive.set_data("ms_pad_snow", T.UTP, bytes_gff(obj, T.UTP))
    if not rescue:
        for name, color in PALETTE.items():
            archive.set_data(name, T.TGA, texture(4, color, lambda x, y: 255))
    else:
        for name in ("ms_gold", "ms_cable"):
            archive.set_data(name, T.TGA, texture(4, PALETTE[name], lambda x, y: 255))
    archive.set_data("ms_flake", T.TGA, texture(32, (255, 255, 255), lambda x, y: int(
        255 * max(0, 1 - math.hypot((x - 15.5) / 15.5, (y - 15.5) / 15.5)) ** .85)))

    storm = git.root.get("Placeable List").add(9)
    storm.set_resref("TemplateResRef", "ms_snow")
    for coordinate, value in (("X", 2.8), ("Y", 39.3), ("Z", 22.9), ("Bearing", 0.0)):
        storm.set_single(coordinate, value)
    return arrival_sound, radio_sound, heater_sound, radio_static
