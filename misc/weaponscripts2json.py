#!/usr/bin/env python3
"""
weaponscripts2json.py - Convert HL2 weapon_*.txt (WeaponData VDF) to weaponscripts.json.
Usage: python3 weaponscripts2json.py <scripts_dir> -o weaponscripts.json
Output: { "weapon_pistol": { "printname", "viewmodel", "playermodel", "clip_size",
                            "primary_ammo", "secondary_ammo",
                            "sound_single_shot", "sound_reload", "sound_empty", ... } }
"""
import os, sys, json, argparse

def tokenize(text):
    tokens = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in ' \t\r\n': i += 1; continue
        if c == '/' and i + 1 < n and text[i+1] == '/':
            while i < n and text[i] != '\n': i += 1
            continue
        if c in '{}':
            tokens.append(c); i += 1; continue
        if c == '"':
            i += 1; s = []
            while i < n and text[i] != '"':
                if text[i] == '\\' and i + 1 < n:
                    s.append(text[i+1]); i += 2
                else:
                    s.append(text[i]); i += 1
            i += 1
            tokens.append(''.join(s)); continue
        start = i
        while i < n and text[i] not in ' \t\r\n{}"': i += 1
        tokens.append(text[start:i])
    return tokens

def parse_vdf_tokens(tokens):
    pos, n = 0, len(tokens)
    def parse_block():
        nonlocal pos
        out = {}
        pending_key = None
        while pos < n:
            t = tokens[pos]
            if t == '}': pos += 1; return out
            if t == '{':
                pos += 1; sub = parse_block()
                if pending_key is not None: out[pending_key] = sub
                pending_key = None; continue
            if pending_key is None:
                pending_key = t; pos += 1
            else:
                out[pending_key] = t; pending_key = None; pos += 1
        return out
    top = {}
    while pos < n:
        if tokens[pos] == '}': pos += 1; continue
        key = tokens[pos]; pos += 1
        if pos < n and tokens[pos] == '{':
            pos += 1; top[key] = parse_block()
        else:
            if pos < n: top[key] = tokens[pos]; pos += 1
    return top

def convert_file(path, out_table):
    with open(path, 'r', encoding='utf-8', errors='ignore') as f:
        text = f.read()
    top = parse_vdf_tokens(tokenize(text))
    wd = top.get('WeaponData')
    if not isinstance(wd, dict):
        return 0
    name = os.path.splitext(os.path.basename(path))[0].lower()  # weapon_pistol
    entry = {
        'printname': wd.get('printname', ''),
        'viewmodel': wd.get('viewmodel', ''),
        'playermodel': wd.get('playermodel', ''),
        'clip_size': int(wd.get('clip_size', 0) or 0),
        'primary_ammo': wd.get('primary_ammo', ''),
        'secondary_ammo': wd.get('secondary_ammo', ''),
    }
    sd = wd.get('SoundData')
    if isinstance(sd, dict):
        for k, v in sd.items():
            if isinstance(v, str):
                entry['sound_' + k.lower()] = v
    out_table[name] = entry
    return 1

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('scripts_dir')
    ap.add_argument('-o', '--out', required=True)
    args = ap.parse_args()
    table = {}
    total = 0
    for fname in sorted(os.listdir(args.scripts_dir)):
        if not (fname.startswith('weapon_') and fname.endswith('.txt')):
            continue
        fpath = os.path.join(args.scripts_dir, fname)
        if not os.path.isfile(fpath): continue
        try:
            n = convert_file(fpath, table)
            total += n
            print(f"[weaponscripts2json] {fname}: {n}")
        except Exception as e:
            print(f"[weaponscripts2json] {fname}: ERROR {e}")
    with open(args.out, 'w', encoding='utf-8') as f:
        json.dump(table, f, indent=2, ensure_ascii=False)
    print(f"[weaponscripts2json] Wrote {len(table)} weapons -> {args.out}")

if __name__ == '__main__':
    main()