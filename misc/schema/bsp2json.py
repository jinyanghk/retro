#!/usr/bin/env python3
"""
bsp2json.py - Convert Source Engine (HL2) v19/v20 BSP to RetroEngine Canonical Map JSON v1.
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

# Source BSP Lump Indices
LUMP_ENTITIES = 0
LUMP_PLANES = 1
LUMP_TEXDATA = 2
LUMP_VERTEXES = 3
LUMP_NODES = 5
LUMP_TEXINFO = 6
LUMP_FACES = 7
LUMP_MODELS = 14
LUMP_DISPINF = 26
LUMP_DISP_VERTS = 33
LUMP_TEXDATA_STRING_DATA = 43
LUMP_TEXDATA_STRING_TABLE = 44

UNIT_SCALE = 1.0  # Keep Source Hammer units (matches retro_editor / MapLoader)


def src_to_yup(x, y, z):
    """Source (X=east, Y=north, Z=up) -> RetroEngine Y-up [x, z, -y]."""
    return [
        round(float(x) * UNIT_SCALE, 4),
        round(float(z) * UNIT_SCALE, 4),
        round(float(-y) * UNIT_SCALE, 4),
    ]


def src_angles_to_yup(angles_str):
    """Source 'pitch yaw roll' -> RetroEngine Y-up [pitch, yaw, roll]."""
    if not angles_str:
        return [0.0, 0.0, 0.0]
    parts = angles_str.strip().split()
    if len(parts) < 3:
        return [0.0, 0.0, 0.0]
    try:
        pitch = float(parts[0])
        yaw = float(parts[1])
        roll = float(parts[2])
        # Source yaw rotates around +Z (up); in Y-up (+Y up, -Z forward), yaw maps directly
        return [round(pitch, 3), round(yaw, 3), round(roll, 3)]
    except ValueError:
        return [0.0, 0.0, 0.0]


def parse_vec3_str(s, default=(0.0, 0.0, 0.0)):
    if not s:
        return list(default)
    parts = s.strip().split()
    if len(parts) < 3:
        return list(default)
    try:
        return [float(parts[0]), float(parts[1]), float(parts[2])]
    except ValueError:
        return list(default)


def load_fgd_schema(schema_path):
    """Build lookup: classname -> set of lowercase output names."""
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
    """
    Parse Source I/O connection string:
      'target,input,param,delay,refire' or ESC ('\x1b') separated.
    Returns dict or None if not a valid 5-field I/O connection.
    """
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


def parse_entities_lump(raw_bytes, outputs_by_class):
    """Parse Source entity lump text into canonical entities + logic graph."""
    text = raw_bytes.decode('latin-1', errors='ignore').rstrip('\x00')
    blocks = re.findall(r'\{([^{}]*)\}', text, re.DOTALL)

    entities = []
    raw_links = []
    node_meta = {}  # targetname -> nodeType (0=Source, 1=Logic, 2=Target)

    for idx, blk in enumerate(blocks):
        ent_id = idx + 1
        kv_pairs = re.findall(r'"([^"]*)"\s*"([^"]*)"', blk)
        classname = ''
        raw_kv = []
        for k, v in kv_pairs:
            if k.lower() == 'classname':
                classname = v
            raw_kv.append((k, v))

        if not classname:
            continue

        known_outs = outputs_by_class.get(classname.lower(), set())
        props = {}
        ent_outputs = []

        for k, v in raw_kv:
            kl = k.lower()
            if kl == 'classname':
                continue
            is_known_out = kl in known_outs or kl.startswith('on')
            parsed_io = parse_io_target_str(v) if is_known_out else None
            if parsed_io is not None:
                ent_outputs.append((k, parsed_io))
            else:
                # Keep last value for duplicate non-I/O keys
                props[k] = v

        origin_src = parse_vec3_str(props.get('origin', '0 0 0'))
        origin = src_to_yup(*origin_src)
        angles = src_angles_to_yup(props.get('angles', '0 0 0'))

        # Ensure source entity has a targetname if it fires outputs
        tname = props.get('targetname', '').strip()
        if ent_outputs and not tname:
            tname = f"__auto_{ent_id}"
            props['targetname'] = tname

        is_logic_cls = classname.lower().startswith(('logic_', 'math_', 'func_brush', 'env_'))
        if tname:
            node_meta.setdefault(tname, 1 if is_logic_cls else 0)

        for event_name, io_data in ent_outputs:
            link = {
                'source': tname,
                'target': io_data['target'],
                'event': event_name,
                'input': io_data['input'],
                'param': io_data['param'],
                'delay': io_data['delay'],
                'repeat': io_data['repeat'],
                'type': io_data['type'],
            }
            raw_links.append(link)
            node_meta.setdefault(io_data['target'], 2)

        entities.append({
            'id': ent_id,
            'classname': classname,
            'origin': origin,
            'angles': angles,
            'type': 0,
            'bbox_mins': [-16.0, -16.0, -16.0],
            'bbox_maxs': [16.0, 16.0, 16.0],
            'properties': props,
            '_model_str': props.get('model', ''),
        })

    # Layout logic nodes cleanly on a 2D grid for retro_editor Graph panel
    nodes = []
    cols = max(1, int(math.ceil(math.sqrt(max(1, len(node_meta))))))
    for i, (name, ntype) in enumerate(node_meta.items()):
        col = i % cols
        row = i // cols
        nodes.append({
            'targetname': name,
            'nodeType': ntype,
            'x': float(100 + col * 240),
            'y': float(100 + row * 140),
        })

    return entities, {'nodes': nodes, 'links': raw_links}


class BspReader:
    def __init__(self, path):
        with open(path, 'rb') as f:
            self.data = f.read()
        magic, version = struct.unpack_from('<4sI', self.data, 0)
        if magic != b'VBSP':
            raise ValueError(f"Not a valid Source VBSP file: {magic}")
        self.version = version
        self.lumps = []
        offset = 8
        for _ in range(64):
            fileofs, filelen, lumpver, fourcc = struct.unpack_from('<3i4s', self.data, offset)
            self.lumps.append((fileofs, filelen, lumpver))
            offset += 16

    def lump_bytes(self, idx):
        ofs, length, _ = self.lumps[idx]
        if ofs <= 0 or length <= 0 or ofs + length > len(self.data):
            return b''
        return self.data[ofs:ofs + length]

    def parse_textures(self):
        str_data = self.lump_bytes(LUMP_TEXDATA_STRING_DATA)
        tbl_bytes = self.lump_bytes(LUMP_TEXDATA_STRING_TABLE)
        texdata_bytes = self.lump_bytes(LUMP_TEXDATA)
        texinfo_bytes = self.lump_bytes(LUMP_TEXINFO)

        str_offsets = struct.unpack(f'<{len(tbl_bytes)//4}i', tbl_bytes) if tbl_bytes else ()
        texdata_names = []
        for i in range(0, len(texdata_bytes), 32):
            _, _, _, name_id = struct.unpack_from('<3fi', texdata_bytes, i)
            if 0 <= name_id < len(str_offsets):
                s_ofs = str_offsets[name_id]
                end = str_data.find(b'\x00', s_ofs)
                name = str_data[s_ofs:end].decode('ascii', errors='ignore').lower()
                texdata_names.append(name or 'dev/dev_measuregeneric01')
            else:
                texdata_names.append('dev/dev_measuregeneric01')

        texinfos = []
        for i in range(0, len(texinfo_bytes), 72):
            # 2x4 floats (64 bytes) + flags (int) + texdata (int)
            u0, u1, u2, u3, v0, v1, v2, v3, flags, td_idx = struct.unpack_from('<8fii', texinfo_bytes, i)
            mat = texdata_names[td_idx] if 0 <= td_idx < len(texdata_names) else 'dev/dev_measuregeneric01'
            texinfos.append({
                'material': mat,
                'flags': flags,
                'uaxis': f"[{u0:.4f} {u2:.4f} {-u1:.4f} {u3:.4f}] 1",
                'vaxis': f"[{v0:.4f} {v2:.4f} {-v1:.4f} {v3:.4f}] 1",
            })
        return texinfos

    def parse_geometry(self, texinfos, entities):
        v_bytes = self.lump_bytes(LUMP_VERTEXES)
        verts = [
            src_to_yup(*struct.unpack_from('<3f', v_bytes, i))
            for i in range(0, len(v_bytes), 12)
        ]

        # Surfedges (lump 13) & Edges (lump 12)
        edge_bytes = self.lump_bytes(12)
        edges = [struct.unpack_from('<2H', edge_bytes, i) for i in range(0, len(edge_bytes), 4)]
        se_bytes = self.lump_bytes(13)
        surfedges = struct.unpack(f'<{len(se_bytes)//4}i', se_bytes) if se_bytes else ()

        # Models (lump 14): mins(3f), maxs(3f), origin(3f), headnode(i), firstface(i), numfaces(i) -> 48 bytes
        m_bytes = self.lump_bytes(LUMP_MODELS)
        models = []
        for i in range(0, len(m_bytes), 48):
            vals = struct.unpack_from('<9f3i', m_bytes, i)
            mins_y = src_to_yup(vals[0], vals[1], vals[2])
            maxs_y = src_to_yup(vals[3], vals[4], vals[5])
            bmin = [min(mins_y[k], maxs_y[k]) for k in range(3)]
            bmax = [max(mins_y[k], maxs_y[k]) for k in range(3)]
            models.append({
                'bbox_mins': bmin,
                'bbox_maxs': bmax,
                'firstface': vals[10],
                'numfaces': vals[11],
            })

        # Assign model bounds to brush entities (*1, *2, ...)
        for ent in entities:
            mstr = ent.pop('_model_str', '')
            if mstr.startswith('*'):
                try:
                    m_idx = int(mstr[1:])
                    if 0 <= m_idx < len(models):
                        ent['bbox_mins'] = models[m_idx]['bbox_mins']
                        ent['bbox_maxs'] = models[m_idx]['bbox_maxs']
                except ValueError:
                    pass

        # Worldspawn faces (model 0) -> thin brush slabs for compiler BVH
        f_bytes = self.lump_bytes(LUMP_FACES)
        brushes = []
        if models:
            m0 = models[0]
            brush_id = 1
            for f_idx in range(m0['firstface'], m0['firstface'] + m0['numfaces']):
                f_ofs = f_idx * 56
                if f_ofs + 56 > len(f_bytes):
                    break
                # planenum(H), side(B), onNode(B), firstedge(i), numedges(h), texinfo(h), dispinfo(h)
                _, _, _, firstedge, numedges, ti_idx, disp_idx = struct.unpack_from('<HBBihhh', f_bytes, f_ofs)
                if numedges < 3:
                    continue
                ti = texinfos[ti_idx] if 0 <= ti_idx < len(texinfos) else {
                    'material': 'dev/dev_measuregeneric01',
                    'flags': 0,
                    'uaxis': '[1 0 0 0] 1',
                    'vaxis': '[0 1 0 0] 1',
                }
                # Skip tool/sky/nodraw faces (SURF_SKY=0x4, SURF_NODRAW=0x80, SURF_TRIGGER=0x400)
                if ti['flags'] & (0x4 | 0x80 | 0x400):
                    continue

                poly = []
                for se_i in range(firstedge, firstedge + numedges):
                    if se_i >= len(surfedges):
                        break
                    se = surfedges[se_i]
                    v_i = edges[se][0] if se >= 0 else edges[-se][1]
                    if 0 <= v_i < len(verts):
                        poly.append(verts[v_i])

                if len(poly) < 3:
                    continue

                # Compute face normal & AABB
                e1 = [poly[1][k] - poly[0][k] for k in range(3)]
                e2 = [poly[2][k] - poly[0][k] for k in range(3)]
                nx = e1[1] * e2[2] - e1[2] * e2[1]
                ny = e1[2] * e2[0] - e1[0] * e2[2]
                nz = e1[0] * e2[1] - e1[1] * e2[0]
                nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
                if nlen < 1e-6:
                    continue
                normal = [round(nx / nlen, 5), round(ny / nlen, 5), round(nz / nlen, 5)]

                pmin = [min(p[k] for p in poly) for k in range(3)]
                pmax = [max(p[k] for p in poly) for k in range(3)]
                pos = [round((pmin[k] + pmax[k]) * 0.5, 4) for k in range(3)]
                half = [round(max(0.5, (pmax[k] - pmin[k]) * 0.5), 4) for k in range(3)]

                brushes.append({
                    'id': brush_id,
                    'material': ti['material'],
                    'position': pos,
                    'halfSize': half,
                    'angles': [0.0, 0.0, 0.0],
                    'vertices': poly,
                    'faces': [{
                        'normal': normal,
                        'material': ti['material'],
                        'uaxis': ti['uaxis'],
                        'vaxis': ti['vaxis'],
                        'vertices': poly,
                    }],
                })
                brush_id += 1

        return brushes


def extract_nav_nodes(entities):
    """Extract info_node entities into top-level nav_nodes list."""
    nav_nodes = []
    for ent in entities:
        if ent['classname'].lower() in ('info_node', 'info_node_hint'):
            nav_nodes.append(ent['origin'])
    return nav_nodes


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('bsp', help='Input Source .bsp file')
    ap.add_argument('-o', '--out', default=None, help='Output .json file path')
    ap.add_argument('--schema', default='schema_1.json', help='Path to fgd2json output schema (editor.json)')
    args = ap.parse_args()

    outputs_by_class = load_fgd_schema(args.schema)
    if outputs_by_class:
        print(f"[bsp2json] loaded FGD schema ({len(outputs_by_class)} classes) from {args.schema}")
    else:
        print("[bsp2json] WARN no FGD schema loaded; falling back to heuristic I/O detection")

    bsp = BspReader(args.bsp)
    entities, logic = parse_entities_lump(bsp.lump_bytes(LUMP_ENTITIES), outputs_by_class)
    texinfos = bsp.parse_textures()
    brushes = bsp.parse_geometry(texinfos, entities)
    nav_nodes = extract_nav_nodes(entities)

    out_doc = {
        'version': 1,
        'brushes': brushes,
        'entities': entities,
        'logic': logic,
        'nav_nodes': nav_nodes,
        'nav_links': [],
    }

    out_path = args.out or (os.path.splitext(args.bsp)[0] + '.json')
    with open(out_path, 'w', encoding='utf-8') as f:
        json.dump(out_doc, f, indent=2)

    print(
        f"[bsp2json] wrote {out_path}: "
        f"{len(brushes)} brushes, {len(entities)} entities, "
        f"{len(logic['nodes'])} logic nodes, {len(logic['links'])} logic links, "
        f"{len(nav_nodes)} nav nodes"
    )


if __name__ == '__main__':
    main()
