#!/usr/bin/env python3
"""
bsp2json.py - Convert Source Engine (HL2) v19/v20 BSP to RetroEngine Canonical Map JSON v1.

Based on bsp2json_old.py (validated geometry/material/disp pipeline) + incremental schema alignment:
  - --schema <fgd.json> to precisely classify I/O outputs vs plain keyvalues
  - top-level 'logic' = {nodes, links} (source/target/event/input/param/delay/repeat/type)
  - keeps everything else from old script: dual-sided brushes, displacements, groups, nav_nodes,
    clean_material_name, conv_axis, NODRAW kept, origin/angles blacklisted from properties.

Usage:
    python3 bsp2json.py d1_town_01.bsp -o out.json --schema schema.json
"""
import os
import re
import sys
import json
import math
import struct
import argparse

# Source BSP v19/v20 Lump Indices
LUMP_ENTITIES = 0
LUMP_PLANES = 1
LUMP_TEXDATA = 2
LUMP_VERTEXES = 3
LUMP_TEXINFO = 6
LUMP_FACES = 7
LUMP_EDGES = 12
LUMP_SURFEDGES = 13
LUMP_MODELS = 14
LUMP_DISPINFO = 26
LUMP_DISP_VERTS = 33
LUMP_TEXDATA_STRING_DATA = 43
LUMP_TEXDATA_STRING_TABLE = 44

SURF_LIGHT = 0x0001
SURF_SKY2D = 0x0002
SURF_SKY = 0x0004
SURF_WARP = 0x0008
SURF_NODRAW = 0x0080
SURF_HINT = 0x0100
SURF_SKIP = 0x0200
SURF_TRIGGER = 0x0400

# 保持旧版成功的跳过逻辑，不剔除 NODRAW 导致碰撞丢失
SKIP_FLAGS = SURF_SKY2D | SURF_SKY | SURF_HINT | SURF_SKIP | SURF_TRIGGER


def read_lump(data, lumps, idx):
    offset, length, version, fourcc = lumps[idx]
    return data[offset:offset + length]


def conv_pt(x, y, z):
    # Source Z-up -> RetroEngine Y-up
    return [float(x), float(z), float(-y)]


def conv_axis(vec4, scale_hint=1.0):
    nx, ny, nz, shift = vec4
    rx, ry, rz = float(nx), float(nz), float(-ny)
    length = math.sqrt(rx * rx + ry * ry + rz * rz)
    if length > 1e-6:
        scale = 1.0 / length
        rx *= scale
        ry *= scale
        rz *= scale
    else:
        scale = scale_hint
    return f"[{rx:.6f} {ry:.6f} {rz:.6f} {float(shift):.6f}] {scale:.6f}"


# 保留旧版成功的贴图清洗逻辑
_AUTO_TEX_RE = re.compile(r'^maps/[^/]+/(.+?)_(-?\d+)_(-?\d+)_(-?\d+)$', re.IGNORECASE)
_WVT_PATCH_RE = re.compile(r'^maps/[^/]+/(.+?)_wvt_patch$', re.IGNORECASE)


def clean_material_name(mat):
    if not mat:
        return "dev/dev_measuregeneric01"
    m = _AUTO_TEX_RE.match(mat)
    if not m:
        m = _WVT_PATCH_RE.match(mat)
    if m:
        mat = m.group(1)
    return mat.lower()


def parse_bsp(bsp_path):
    with open(bsp_path, 'rb') as f:
        data = f.read()

    magic, version = struct.unpack_from('<4sI', data, 0)
    if magic != b'VBSP':
        raise ValueError(f"Not a valid Source VBSP file: {magic}")
    print(f"[BSP] Loaded VBSP version {version}")

    lumps = []
    for i in range(64):
        lumps.append(struct.unpack_from('<III4s', data, 8 + i * 16))

    # 1. Vertexes (12 bytes: float x, y, z)
    v_raw = read_lump(data, lumps, LUMP_VERTEXES)
    num_verts = len(v_raw) // 12
    verts = [struct.unpack_from('<fff', v_raw, i * 12) for i in range(num_verts)]

    # 2. Edges (4 bytes: uint16 v0, v1)
    e_raw = read_lump(data, lumps, LUMP_EDGES)
    num_edges = len(e_raw) // 4
    edges = [struct.unpack_from('<HH', e_raw, i * 4) for i in range(num_edges)]

    # 3. Surfedges (4 bytes: int32)
    se_raw = read_lump(data, lumps, LUMP_SURFEDGES)
    num_se = len(se_raw) // 4
    surfedges = struct.unpack_from(f'<{num_se}i', se_raw, 0)

    # 4. Planes (20 bytes: float nx, ny, nz, dist; int32 type)
    p_raw = read_lump(data, lumps, LUMP_PLANES)
    num_planes = len(p_raw) // 20
    planes = [struct.unpack_from('<fffi', p_raw, i * 20) for i in range(num_planes)]

    # 5. Textures
    str_data = read_lump(data, lumps, LUMP_TEXDATA_STRING_DATA)
    str_tbl_raw = read_lump(data, lumps, LUMP_TEXDATA_STRING_TABLE)
    num_strs = len(str_tbl_raw) // 4
    str_offsets = struct.unpack_from(f'<{num_strs}i', str_tbl_raw, 0)

    def get_tex_name(str_id):
        if str_id < 0 or str_id >= len(str_offsets):
            return "DEV/DEV_MEASUREGENERIC01"
        start = str_offsets[str_id]
        end = str_data.find(b'\x00', start)
        if end == -1:
            end = len(str_data)
        return str_data[start:end].decode('ascii', errors='ignore')

    td_raw = read_lump(data, lumps, LUMP_TEXDATA)
    num_td = len(td_raw) // 32
    texdatas = [struct.unpack_from('<fffiiiII', td_raw, i * 32) for i in range(num_td)]

    ti_raw = read_lump(data, lumps, LUMP_TEXINFO)
    num_ti = len(ti_raw) // 72
    texinfos = []
    for i in range(num_ti):
        off = i * 72
        uvec = struct.unpack_from('<ffff', ti_raw, off)
        vvec = struct.unpack_from('<ffff', ti_raw, off + 16)
        flags, td_idx = struct.unpack_from('<ii', ti_raw, off + 64)
        texinfos.append((uvec, vvec, flags, td_idx))

    # 6. Displacements
    di_raw = read_lump(data, lumps, LUMP_DISPINFO)
    num_di = len(di_raw) // 176
    dispinfos = []
    for i in range(num_di):
        off = i * 176
        sx, sy, sz = struct.unpack_from('<fff', di_raw, off)
        disp_vert_start, disp_tri_start, power = struct.unpack_from('<iii', di_raw, off + 12)
        dispinfos.append(((sx, sy, sz), disp_vert_start, power))

    dv_raw = read_lump(data, lumps, LUMP_DISP_VERTS)
    num_dv = len(dv_raw) // 20
    dispverts = [struct.unpack_from('<fffff', dv_raw, i * 20) for i in range(num_dv)]

    # 7. Faces
    f_raw = read_lump(data, lumps, LUMP_FACES)
    num_faces = len(f_raw) // 56
    faces = []
    for i in range(num_faces):
        off = i * 56
        planenum, side, onNode = struct.unpack_from('<HBB', f_raw, off)
        firstedge, numedges, texinfo_idx, dispinfo_idx = struct.unpack_from('<ihhh', f_raw, off + 4)
        faces.append((planenum, side, firstedge, numedges, texinfo_idx, dispinfo_idx))

    # 8. Models
    m_raw = read_lump(data, lumps, LUMP_MODELS)
    num_models = len(m_raw) // 48
    models = []
    for i in range(num_models):
        off = i * 48
        mn = struct.unpack_from('<fff', m_raw, off)
        mx = struct.unpack_from('<fff', m_raw, off + 12)
        org = struct.unpack_from('<fff', m_raw, off + 24)
        headnode, firstface, numfaces = struct.unpack_from('<iii', m_raw, off + 36)
        models.append({'mins': mn, 'maxs': mx, 'origin': org, 'firstface': firstface, 'numfaces': numfaces})

    # 9. Entities
    ent_text = read_lump(data, lumps, LUMP_ENTITIES).decode('latin1', errors='ignore')

    # 10. Static props (LUMP_GAME_LUMP -> prps)
    static_props = []
    glump_off, glump_len, _, _ = lumps[35]
    if glump_len > 0:
        glump_count = struct.unpack_from('<I', data, glump_off)[0]
        for gi in range(glump_count):
            g_off = glump_off + 4 + gi * 16
            gid = data[g_off:g_off+4]
            gver = struct.unpack_from('<H', data, g_off + 6)[0]
            g_offset = struct.unpack_from('<I', data, g_off + 8)[0]
            g_len = struct.unpack_from('<I', data, g_off + 12)[0]
            if gid == b'prps':
                p = g_offset  # 绝对偏移
                dict_entries = struct.unpack_from('<I', data, p)[0]
                p += 4
                dict = []
                for di in range(dict_entries):
                    s = data[p + di*128 : p + di*128 + 128].split(b'\x00')[0]
                    dict.append(s.decode('ascii', errors='ignore'))
                p += dict_entries * 128
                leaf_count = struct.unpack_from('<I', data, p)[0]
                p += 4 + leaf_count * 2
                prop_count = struct.unpack_from('<I', data, p)[0]
                p += 4

                stride = 60
                if gver >= 10: stride += 4
                if gver >= 11: stride += 4

                # prps v6: StaticProp = 64 字节（实测 19094-9046 = 10048 = 157*64）
                stride = 64

                for pi in range(prop_count):
                    q = p + pi * stride
                    ox, oy, oz = struct.unpack_from('<fff', data, q)
                    ax, ay, az = struct.unpack_from('<fff', data, q + 12)
                    prop_type = struct.unpack_from('<H', data, q + 24)[0]
                    model = dict[prop_type] if prop_type < len(dict) else ""
                    static_props.append({
                        'origin': conv_pt(ox, oy, oz),
                        'angles': [float(ax), float(az), -float(ay)],
                        'model': model,
                    })
                print(f"[prps] dict={dict_entries} leaves={leaf_count} props={prop_count} ver={gver}")
                break

    return {
        'verts': verts, 'edges': edges, 'surfedges': surfedges,
        'planes': planes, 'texinfos': texinfos, 'texdatas': texdatas,
        'get_tex_name': get_tex_name, 'dispinfos': dispinfos,
        'dispverts': dispverts, 'faces': faces, 'models': models,
        'ent_text': ent_text, 'static_props': static_props
    }


def parse_entities_text(ent_text):
    entities = []
    cur = {}
    for raw_line in ent_text.splitlines():
        line = raw_line.strip()
        if line == '{':
            cur = {}
        elif line == '}':
            if cur:
                entities.append(cur)
            cur = {}
        elif line.startswith('"'):
            parts = line.split('"')
            if len(parts) >= 4:
                cur[parts[1]] = parts[3]
    return entities


def build_face_poly(bsp, face_idx):
    planenum, side, firstedge, numedges, texinfo_idx, dispinfo_idx = bsp['faces'][face_idx]
    if texinfo_idx < 0 or texinfo_idx >= len(bsp['texinfos']):
        return None

    uvec, vvec, flags, td_idx = bsp['texinfos'][texinfo_idx]
    if flags & SKIP_FLAGS:
        return None

    mat_name = "DEV/DEV_MEASUREGENERIC01"
    if 0 <= td_idx < len(bsp['texdatas']):
        str_id = bsp['texdatas'][td_idx][3]
        mat_name = bsp['get_tex_name'](str_id)

    mat_name = clean_material_name(mat_name)
    if 'tools/' in mat_name:
        return None

    poly_verts = []
    for k in range(numedges):
        se = bsp['surfedges'][firstedge + k]
        if se >= 0:
            v_idx = bsp['edges'][se][0]
        else:
            v_idx = bsp['edges'][-se][1]
        poly_verts.append(bsp['verts'][v_idx])

    if len(poly_verts) < 3:
        return None

    nx, ny, nz, _ = bsp['planes'][planenum]
    if side != 0:
        nx, ny, nz = -nx, -ny, -nz

    return {
        'verts': poly_verts,
        'normal': (nx, ny, nz),
        'uaxis': conv_axis(uvec),
        'vaxis': conv_axis(vvec),
        'material': mat_name,
        'dispinfo_idx': dispinfo_idx
    }


def make_wedge_brush(t0, t1, t2, mat, uaxis, vaxis, thickness=16.0):
    e1 = (t1[0] - t0[0], t1[1] - t0[1], t1[2] - t0[2])
    e2 = (t2[0] - t0[0], t2[1] - t0[1], t2[2] - t0[2])
    nx = e1[1] * e2[2] - e1[2] * e2[1]
    ny = e1[2] * e2[0] - e1[0] * e2[2]
    nz = e1[0] * e2[1] - e1[1] * e2[0]
    nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
    if nlen < 1e-5:
        return None
    nx, ny, nz = nx / nlen, ny / nlen, nz / nlen

    b0 = (t0[0], t0[1], t0[2] - thickness)
    b1 = (t1[0], t1[1], t1[2] - thickness)
    b2 = (t2[0], t2[1], t2[2] - thickness)

    pts = [t0, t1, t2, b0, b1, b2]
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    zs = [p[2] for p in pts]
    mn = (min(xs), min(ys), min(zs))
    mx = (max(xs), max(ys), max(zs))
    center = ((mn[0] + mx[0]) * 0.5, (mn[1] + mx[1]) * 0.5, (mn[2] + mx[2]) * 0.5)
    half = ((mx[0] - mn[0]) * 0.5, (mx[1] - mn[1]) * 0.5, (mx[2] - mn[2]) * 0.5)

    faces = [
        {
            'normal': [nx, nz, -ny],
            'material': mat,
            'vertices': [conv_pt(*t0), conv_pt(*t2), conv_pt(*t1)],
            'uaxis': uaxis,
            'vaxis': vaxis,
        },
        {
            'normal': [-nx, -nz, ny],
            'material': mat,
            'vertices': [conv_pt(*b0), conv_pt(*b1), conv_pt(*b2)],
            'uaxis': uaxis,
            'vaxis': vaxis,
        }
    ]
    return {
        'position': conv_pt(*center),
        'halfSize': [half[0], half[2], half[1]],
        'material': mat,
        'faces': faces
    }


# ---------- New: schema + I/O helpers (from bsp2json_new.py) ----------

def load_fgd_schema(schema_path):
    if not schema_path or not os.path.exists(schema_path):
        return {}
    with open(schema_path, 'r', encoding='utf-8') as f:
        data = json.load(f)
    outputs_by_class = {}
    for cls_name, cls_def in data.items():
        outs = {o['name'].lower() for o in cls_def.get('outputs', []) if 'name' in o}
        outputs_by_class[cls_name.lower()] = outs
    return outputs_by_class


def parse_io_target_str(val):
    """Parse Source I/O connection string 'target,input,param,delay,refire' or ESC-separated."""
    sep = '\x1b' if '\x1b' in val else ','
    parts = val.split(sep)
    if len(parts) != 5:
        return None
    target, inp, param, delay_s, repeat_s = [p.strip() for p in parts]
    if not target or not inp:
        return None
    try:
        delay = max(0.0, float(delay_s)) if delay_s else 0.0
        repeat = int(float(repeat_s)) if repeat_s else -1
    except ValueError:
        return None
    return {
        'target': target,
        'input': inp,
        'param': param,
        'delay': round(delay, 4),
        'repeat': repeat,
        'type': 0,
    }


def export_to_json(bsp, out_path, outputs_by_class):
    out = {'version': 1, 'brushes': [], 'entities': [], 'nav_nodes': [], 'nav_links': []}

    out['static_props'] = bsp.get('static_props', [])

    world_model = bsp['models'][0]
    first_face = world_model['firstface']
    num_faces = world_model['numfaces']

    face_brushes = 0
    disp_brushes = 0

    # ================= 1. 世界几何（双面 + 厚度 + disp） =================
    for fi in range(first_face, first_face + num_faces):
        fp = build_face_poly(bsp, fi)
        if not fp:
            continue

        di_idx = fp['dispinfo_idx']
        if di_idx >= 0 and di_idx < len(bsp['dispinfos']) and len(fp['verts']) == 4:
            start_pos, dv_start, power = bsp['dispinfos'][di_idx]
            dim = (1 << power) + 1
            corners = fp['verts']
            start_c = min(range(4), key=lambda idx: (
                (corners[idx][0] - start_pos[0]) ** 2 +
                (corners[idx][1] - start_pos[1]) ** 2 +
                (corners[idx][2] - start_pos[2]) ** 2
            ))
            c00 = corners[start_c]
            c10 = corners[(start_c + 1) % 4]
            c11 = corners[(start_c + 2) % 4]
            c01 = corners[(start_c + 3) % 4]

            grid = []
            for r in range(dim):
                vf = r / float(dim - 1)
                row = []
                for c in range(dim):
                    uf = c / float(dim - 1)
                    bx = (1 - uf) * (1 - vf) * c00[0] + uf * (1 - vf) * c10[0] + uf * vf * c11[0] + (1 - uf) * vf * c01[0]
                    by = (1 - uf) * (1 - vf) * c00[1] + uf * (1 - vf) * c10[1] + uf * vf * c11[1] + (1 - uf) * vf * c01[1]
                    bz = (1 - uf) * (1 - vf) * c00[2] + uf * (1 - vf) * c10[2] + uf * vf * c11[2] + (1 - uf) * vf * c01[2]
                    vx, vy, vz, dist, _ = bsp['dispverts'][dv_start + r * dim + c]
                    row.append((bx + vx * dist, by + vy * dist, bz + vz * dist))
                grid.append(row)

            for r in range(dim - 1):
                for c in range(dim - 1):
                    p00, p10, p11, p01 = grid[r][c], grid[r][c + 1], grid[r + 1][c + 1], grid[r + 1][c]
                    for tri in ((p00, p10, p11), (p00, p11, p01)):
                        wb = make_wedge_brush(tri[0], tri[1], tri[2], fp['material'], fp['uaxis'], fp['vaxis'])
                        if wb:
                            wb['id'] = len(out['brushes']) + 1
                            out['brushes'].append(wb)
                            disp_brushes += 1
        else:
            nx, ny, nz = fp['normal']
            front = fp['verts']
            back = [(v[0] - nx * 8.0, v[1] - ny * 8.0, v[2] - nz * 8.0) for v in front]
            all_p = front + back
            xs = [p[0] for p in all_p]
            ys = [p[1] for p in all_p]
            zs = [p[2] for p in all_p]
            mn = (min(xs), min(ys), min(zs))
            mx = (max(xs), max(ys), max(zs))
            center = ((mn[0] + mx[0]) * 0.5, (mn[1] + mx[1]) * 0.5, (mn[2] + mx[2]) * 0.5)
            half = ((mx[0] - mn[0]) * 0.5, (mx[1] - mn[1]) * 0.5, (mx[2] - mn[2]) * 0.5)

            json_faces = [
                {
                    'normal': [nx, nz, -ny],
                    'material': fp['material'],
                    'vertices': [conv_pt(*v) for v in reversed(front)],
                    'uaxis': fp['uaxis'],
                    'vaxis': fp['vaxis'],
                },
                {
                    'normal': [-nx, -nz, ny],
                    'material': fp['material'],
                    'vertices': [conv_pt(*v) for v in back],
                    'uaxis': fp['uaxis'],
                    'vaxis': fp['vaxis'],
                }
            ]
            out['brushes'].append({
                'id': len(out['brushes']) + 1,
                'position': conv_pt(*center),
                'halfSize': [half[0], half[2], half[1]],
                'material': fp['material'],
                'faces': json_faces,
            })
            face_brushes += 1

    # ================= 2. 实体 + 逻辑图 =================
    raw_ents = parse_entities_text(bsp['ent_text'])
    nodeid_to_idx = {}
    node_links_raw = []
    logic_links = []
    node_meta = {}  # targetname -> nodeType (0=source, 1=logic_cls, 2=target)

    for idx, kv in enumerate(raw_ents):
        cn = kv.get('classname', '')
        ent_id = idx + 1

        if cn == 'info_node_link':
            node_links_raw.append(kv)
            continue

        o_parts = [float(x) for x in kv.get('origin', '0 0 0').split()]
        origin = o_parts if len(o_parts) == 3 else [0.0, 0.0, 0.0]

        bbox_mins = [-16.0, 0.0, -16.0]
        bbox_maxs = [16.0, 72.0, 16.0]

        model_str = kv.get('model', '')
        if model_str.startswith('*'):
            try:
                m_idx = int(model_str[1:])
                if 0 < m_idx < len(bsp['models']):
                    m = bsp['models'][m_idx]
                    mn, mx = m['mins'], m['maxs']
                    # mn/mx 是相对实体 origin 的局部坐标（Source Z-up）
                    # 转 Y-up 并重新取 min/max（conv_pt 的 -y 会翻转）
                    p1 = conv_pt(*mn)
                    p2 = conv_pt(*mx)
                    bbox_mins = [min(p1[i], p2[i]) for i in range(3)]
                    bbox_maxs = [max(p1[i], p2[i]) for i in range(3)]

                    if origin == [0.0, 0.0, 0.0]:
                        origin = [(mn[0] + mx[0]) * 0.5,
                                (mn[1] + mx[1]) * 0.5,
                                (mn[2] + mx[2]) * 0.5]
            except ValueError:
                pass

        if cn == 'info_node':
            node_idx = len(out['nav_nodes'])
            if 'nodeid' in kv:
                nodeid_to_idx[kv['nodeid']] = node_idx
            out['nav_nodes'].append(conv_pt(origin[0], origin[1], origin[2] + 8.0))

        y_lift = 8.0 if cn == 'info_node' else 0.0

        blacklist = {'origin', 'angles', 'classname', 'bbox_mins', 'bbox_maxs', 'hammerid'}

        known_outs = outputs_by_class.get(cn.lower(), set())
        props = {}
        tname = kv.get('targetname', '').strip()
        ent_outputs = []
        for k, v in kv.items():
            kl = k.lower()
            if kl in blacklist:
                continue
            is_known_out = kl in known_outs or kl.startswith('on')
            parsed_io = parse_io_target_str(v) if is_known_out else None
            if parsed_io is not None:
                ent_outputs.append((k, parsed_io))
            else:
                props[k] = v

        if ent_outputs and not tname:
            tname = f"__auto_{ent_id}"
            props['targetname'] = tname

        is_logic_cls = cn.lower().startswith(('logic_', 'math_', 'func_brush', 'env_'))
        if tname:
            node_meta.setdefault(tname, 1 if is_logic_cls else 0)

        for event_name, io_data in ent_outputs:
            logic_links.append({
                'source': tname,
                'target': io_data['target'],
                'event': event_name,
                'input': io_data['input'],
                'param': io_data['param'],
                'delay': io_data['delay'],
                'repeat': io_data['repeat'],
                'type': io_data['type'],
            })
            node_meta.setdefault(io_data['target'], 2)

        out['entities'].append({
            'id': ent_id,
            'classname': cn,
            'origin': conv_pt(origin[0], origin[1], origin[2] + y_lift),
            'angles': [0.0, 0.0, 0.0],
            'bbox_mins': bbox_mins,
            'bbox_maxs': bbox_maxs,
            'properties': props,
        })

    # nav links
    for lk in node_links_raw:
        if lk.get('initialstate', '0') == '1':
            continue
        s_id = lk.get('StartNode', '')
        e_id = lk.get('EndNode', '')
        if s_id in nodeid_to_idx and e_id in nodeid_to_idx:
            out['nav_links'].append([nodeid_to_idx[s_id], nodeid_to_idx[e_id]])

    # ================= 3. logic.nodes + targetname -> index =================
    logic_nodes = []
    tname_to_idx = {}
    cols = max(1, int(math.ceil(math.sqrt(max(1, len(node_meta))))))
    for i, (name, ntype) in enumerate(node_meta.items()):
        col = i % cols
        row = i // cols
        tname_to_idx[name] = i
        logic_nodes.append({
            'targetname': name,
            'nodeType': ntype,
            'x': float(100 + col * 240),
            'y': float(100 + row * 140),
        })

    # ================= 4. logic.links（双字段：editor + Source/compiler） =================
    logic_links_out = []
    for lnk in logic_links:
        src = lnk['source']
        dst = lnk['target']
        from_idx = tname_to_idx.get(src, -1)
        to_idx   = tname_to_idx.get(dst, -1)
        logic_links_out.append({
            # editor Graph.cpp::LoadFromJson
            'fromNodeIndex': from_idx,
            'toNodeIndex':   to_idx,
            'fromTarget':    src,
            'toTarget':      dst,
            'eventName':     lnk['event'],
            'inputName':     lnk['input'],
            'param':         lnk['param'],
            'delay':         lnk['delay'],
            # Source/compiler JsonParser::pushLogic + validate_map.py
            'source':        src,
            'target':        dst,
            'event':         lnk['event'],
            'input':         lnk['input'],
            'repeat':        lnk['repeat'],
            'type':          lnk['type'],
        })

    out['logic'] = {'nodes': logic_nodes, 'links': logic_links_out}

    # ================= 5. 自动分组 =================
    groups = []
    nav_entities = []
    enemy_entities = []
    light_entities = []
    spawn_entities = []
    infodecal_entities = []
    env_entities = []
    rope_entities = []

    for ent in out['entities']:
        cn = ent['classname']
        eid = ent['id']
        if cn == 'info_node':
            nav_entities.append(eid)
        elif cn == 'npc_zombie':
            enemy_entities.append(eid)
        elif cn in ('light', 'light_spot', 'light_environment'):
            light_entities.append(eid)
        elif cn == 'info_player_start':
            spawn_entities.append(eid)
        elif cn == 'infodecal':
            infodecal_entities.append(eid)
        elif cn in ('keyframe_rope', 'move_rope'):
            rope_entities.append(eid)
        elif cn in ('env_fire', 'env_firesource', 'env_firesensor', 'env_microphone',
                    'env_spark', 'env_steam', 'env_soundscape'):
            env_entities.append(eid)

    def add_group(name, entities):
        if not entities:
            return
        groups.append({
            "name": name,
            "visible": True,
            "brushes": [],
            "entities": entities
        })

    add_group("Nav_Nodes", nav_entities)
    add_group("Enemy_Spawns", enemy_entities)
    add_group("Lighting", light_entities)
    add_group("Player_Spawn", spawn_entities)
    add_group("Infodecal", infodecal_entities)
    add_group("Environment", env_entities)
    add_group("Ropes", rope_entities)

    out['groups'] = groups

    with open(out_path, 'w', encoding='utf-8') as f:
        json.dump(out, f, indent=2)
    print(f"[BSP->JSON] Wrote {face_brushes} world faces + {disp_brushes} disp triangles, "
          f"{len(out['entities'])} entities, {len(out['nav_nodes'])} nav_nodes, "
          f"{len(out['nav_links'])} explicit links, {len(groups)} groups, "
          f"{len(logic_nodes)} logic nodes, {len(logic_links_out)} logic links")


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('bsp', help='Input Source .bsp file')
    ap.add_argument('-o', '--out', default=None, help='Output .json file path')
    ap.add_argument('--schema', default=None, help='Path to fgd2json output schema (schema.json)')
    args = ap.parse_args()

    outputs_by_class = load_fgd_schema(args.schema)
    if outputs_by_class:
        print(f"[bsp2json] loaded FGD schema ({len(outputs_by_class)} classes) from {args.schema}")
    else:
        print("[bsp2json] WARN no FGD schema loaded; falling back to heuristic I/O detection")

    bsp_file = args.bsp
    json_file = args.out or (bsp_file.rsplit('.', 1)[0] + '.json')

    parsed = parse_bsp(bsp_file)
    export_to_json(parsed, json_file, outputs_by_class)