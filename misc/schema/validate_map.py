#!/usr/bin/env python3
"""
validate_map.py - Validate a RetroEngine Canonical Map JSON v1 file against
structural rules and the FGD schema (schema_1.json / editor.json).

Usage:
    python validate_map.py map.json --schema schema_1.json
"""
import sys
import json
import argparse

BUILTIN_TARGETS = {'!player', '!self', '!activator', '!caller'}


def is_vec3(v):
    return (
        isinstance(v, list)
        and len(v) == 3
        and all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in v)
    )


def validate_map(map_path, schema_path=None):
    errors = []
    warnings = []

    with open(map_path, 'r', encoding='utf-8') as f:
        doc = json.load(f)

    if not isinstance(doc, dict):
        return ["Root JSON must be an object"], []

    if doc.get('version') != 1:
        errors.append(f"Expected root 'version': 1, got {doc.get('version')!r}")

    for req in ('brushes', 'entities', 'logic'):
        if req not in doc:
            errors.append(f"Missing required top-level key: '{req}'")

    fgd = {}
    if schema_path:
        with open(schema_path, 'r', encoding='utf-8') as f:
            fgd = json.load(f)

    # Validate brushes
    brushes = doc.get('brushes', [])
    if not isinstance(brushes, list):
        errors.append("'brushes' must be a list")
    else:
        seen_brush_ids = set()
        for i, b in enumerate(brushes):
            bid = b.get('id')
            if not isinstance(bid, int) or bid < 1:
                errors.append(f"brushes[{i}]: invalid id {bid!r}")
            elif bid in seen_brush_ids:
                errors.append(f"brushes[{i}]: duplicate brush id {bid}")
            seen_brush_ids.add(bid)

            for vec_key in ('position', 'halfSize'):
                if not is_vec3(b.get(vec_key)):
                    errors.append(f"brushes[{i}] (id={bid}): '{vec_key}' must be a 3-float array")

            faces = b.get('faces', [])
            if isinstance(faces, list):
                for fi, face in enumerate(faces):
                    if not is_vec3(face.get('normal')):
                        errors.append(f"brushes[{i}].faces[{fi}]: invalid normal")
                    fverts = face.get('vertices', [])
                    if not isinstance(fverts, list) or len(fverts) < 3:
                        errors.append(f"brushes[{i}].faces[{fi}]: must have >= 3 vertices")

    # Validate entities & collect targetnames
    entities = doc.get('entities', [])
    targetname_to_classes = {}
    if not isinstance(entities, list):
        errors.append("'entities' must be a list")
    else:
        seen_ent_ids = set()
        for i, e in enumerate(entities):
            eid = e.get('id')
            cls = e.get('classname', '')
            if not isinstance(eid, int) or eid < 1:
                errors.append(f"entities[{i}]: invalid id {eid!r}")
            elif eid in seen_ent_ids:
                errors.append(f"entities[{i}]: duplicate entity id {eid}")
            seen_ent_ids.add(eid)

            if not cls:
                errors.append(f"entities[{i}] (id={eid}): missing classname")

            for vec_key in ('origin', 'angles', 'bbox_mins', 'bbox_maxs'):
                if not is_vec3(e.get(vec_key)):
                    errors.append(f"entities[{i}] ({cls}): '{vec_key}' must be a 3-float array")

            bmin = e.get('bbox_mins')
            bmax = e.get('bbox_maxs')
            if is_vec3(bmin) and is_vec3(bmax):
                if any(bmin[k] > bmax[k] for k in range(3)):
                    errors.append(f"entities[{i}] ({cls}): bbox_mins > bbox_maxs ({bmin} > {bmax})")

            props = e.get('properties', {})
            if not isinstance(props, dict):
                errors.append(f"entities[{i}] ({cls}): 'properties' must be an object")
            else:
                tname = props.get('targetname', '').strip()
                if tname:
                    targetname_to_classes.setdefault(tname, []).append(cls)

            if fgd and cls and cls not in fgd:
                warnings.append(f"entities[{i}] (id={eid}): classname '{cls}' not found in FGD schema")

    # Validate logic graph
    logic = doc.get('logic', {})
    if not isinstance(logic, dict):
        errors.append("'logic' must be an object with 'nodes' and 'links'")
    else:
        nodes = logic.get('nodes', [])
        links = logic.get('links', [])
        if not isinstance(nodes, list) or not isinstance(links, list):
            errors.append("'logic.nodes' and 'logic.links' must be arrays")
        else:
            for ni, n in enumerate(nodes):
                if not n.get('targetname'):
                    errors.append(f"logic.nodes[{ni}]: missing targetname")

            for li, lnk in enumerate(links):
                src = lnk.get('source', '')
                dst = lnk.get('target', '')
                ev = lnk.get('event', '')
                inp = lnk.get('input', '')

                if not src or not dst or not ev or not inp:
                    errors.append(f"logic.links[{li}]: source, target, event, and input are all required")
                    continue

                if src not in targetname_to_classes and src.lower() not in BUILTIN_TARGETS:
                    warnings.append(f"logic.links[{li}]: source '{src}' does not match any entity targetname")

                if dst not in targetname_to_classes and dst.lower() not in BUILTIN_TARGETS and '*' not in dst:
                    warnings.append(f"logic.links[{li}]: target '{dst}' does not match any entity targetname")

                if fgd:
                    for src_cls in targetname_to_classes.get(src, []):
                        cls_def = fgd.get(src_cls)
                        if cls_def:
                            valid_outs = {o['name'].lower() for o in cls_def.get('outputs', [])}
                            if ev.lower() not in valid_outs:
                                warnings.append(
                                    f"logic.links[{li}]: '{src}' ({src_cls}) has no FGD output '{ev}'"
                                )

                    for dst_cls in targetname_to_classes.get(dst, []):
                        cls_def = fgd.get(dst_cls)
                        if cls_def:
                            valid_ins = {x['name'].lower() for x in cls_def.get('inputs', [])}
                            if inp.lower() not in valid_ins:
                                warnings.append(
                                    f"logic.links[{li}]: '{dst}' ({dst_cls}) has no FGD input '{inp}'"
                                )

    return errors, warnings


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('map_json', help='Path to canonical map JSON v1')
    ap.add_argument('--schema', default=None, help='Path to FGD JSON schema (schema_1.json)')
    ap.add_argument('--strict', action='store_true', help='Treat warnings as errors')
    args = ap.parse_args()

    errors, warnings = validate_map(args.map_json, args.schema)

    for w in warnings:
        print(f"[WARN]  {w}")
    for e in errors:
        print(f"[ERROR] {e}")

    print(f"[validate_map] {len(errors)} error(s), {len(warnings)} warning(s)")
    if errors or (args.strict and warnings):
        sys.exit(1)


if __name__ == '__main__':
    main()