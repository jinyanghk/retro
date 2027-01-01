#!/usr/bin/env python3
"""
scripts2json.py - Convert HL2 soundscripts (VDF) to one merged JSON table.

Usage:
    python3 scripts2json.py <scripts_dir> -o soundscripts.json

Output format:
{
  "d1_town.gasjet": {
    "wave": "ambient/gas/cannister_loop.wav",
    "channel": "CHAN_STATIC",
    "volume": "0.800000"
  },
  ...
}
Keys are lowercased. Only entries with a 'wave' field are kept.
Handles:
  - "key" { ... } blocks
  - nested rndwave { "wave" "a.wav" "wave" "b.wav" } (takes first wave)
  - // comments
  - "*#..." wave prefixes (kept as-is; runtime strips)
"""
import os
import sys
import json
import argparse

def tokenize(text):
    tokens = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in ' \t\r\n':
            i += 1; continue
        if c == '/' and i + 1 < n and text[i+1] == '/':
            while i < n and text[i] != '\n':
                i += 1
            continue
        if c in '{}':
            tokens.append(c)
            i += 1
            continue
        if c == '"':
            i += 1
            s = []
            while i < n and text[i] != '"':
                if text[i] == '\\' and i + 1 < n:
                    s.append(text[i+1]); i += 2
                else:
                    s.append(text[i]); i += 1
            i += 1  # skip closing quote
            tokens.append(''.join(s))
            continue
        # bare token (e.g. SNDLVL_70dB without quotes)
        start = i
        while i < n and text[i] not in ' \t\r\n{}"':
            i += 1
        tokens.append(text[start:i])
    return tokens


def parse_vdf_tokens(tokens):
    """Parse token stream into nested dict. Returns list of (key, dict) at top level."""
    pos = 0
    n = len(tokens)

    def parse_block():
        nonlocal pos
        out = {}
        pending_key = None
        while pos < n:
            t = tokens[pos]
            if t == '}':
                pos += 1
                return out
            if t == '{':
                pos += 1
                sub = parse_block()
                if pending_key is not None:
                    # duplicate keys: last wins (VDF semantics vary; soundscripts are unique)
                    out[pending_key] = sub
                pending_key = None
                continue
            # token is key or value
            if pending_key is None:
                pending_key = t
                pos += 1
            else:
                # pending_key = value
                # store as string; if key repeats later it'll overwrite (ok for soundscripts)
                out[pending_key] = t
                pending_key = None
                pos += 1
        return out

    top = {}
    while pos < n:
        if tokens[pos] == '}':
            pos += 1
            continue
        key = tokens[pos]; pos += 1
        if pos < n and tokens[pos] == '{':
            pos += 1
            top[key] = parse_block()
        else:
            # top-level key without block (e.g. manifest)
            if pos < n:
                top[key] = tokens[pos]; pos += 1
    return top


def find_wave(entry):
    """Extract first wave path from a soundscript entry dict (recursing rndwave)."""
    if not isinstance(entry, dict):
        return None
    w = entry.get('wave')
    if isinstance(w, str) and w:
        return w
    # rndwave: nested block whose keys are wave...
    for k, v in entry.items():
        if k.lower() == 'rndwave' and isinstance(v, dict):
            # rndwave may contain "wave" "a.wav" "wave" "b.wav" — parser last-wins,
            # but if it's a dict with 'wave' key we get one.
            w2 = v.get('wave')
            if isinstance(w2, str) and w2:
                return w2
    return None


def convert_file(path, out_table):
    with open(path, 'r', encoding='utf-8', errors='ignore') as f:
        text = f.read()
    tokens = tokenize(text)
    top = parse_vdf_tokens(tokens)
    count = 0
    for key, val in top.items():
        if not isinstance(val, dict):
            continue
        wave = find_wave(val)
        if not wave:
            continue
        kl = key.lower()
        out_table[kl] = {
            'wave': wave,
            'channel': val.get('channel', ''),
            'volume': val.get('volume', ''),
        }
        count += 1
    return count


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('scripts_dir', help='HL2 scripts/ directory')
    ap.add_argument('-o', '--out', required=True, help='output JSON path')
    ap.add_argument('--only', default='', help='comma-separated filename prefixes to include (default: game_sounds_, level_sounds_, npc_sounds_)')
    args = ap.parse_args()

    prefixes = [p.strip() for p in args.only.split(',') if p.strip()]
    if not prefixes:
        prefixes = ['game_sounds_', 'level_sounds_', 'npc_sounds_']

    table = {}
    total_files = 0
    for fname in sorted(os.listdir(args.scripts_dir)):
        if not fname.endswith('.txt'):
            continue
        if not any(fname.startswith(p) for p in prefixes):
            continue
        fpath = os.path.join(args.scripts_dir, fname)
        if not os.path.isfile(fpath):
            continue
        try:
            n = convert_file(fpath, table)
            total_files += 1
            print(f"[scripts2json] {fname}: {n} entries")
        except Exception as e:
            print(f"[scripts2json] {fname}: ERROR {e}")

    with open(args.out, 'w', encoding='utf-8') as f:
        json.dump(table, f, indent=2, ensure_ascii=False)
    print(f"[scripts2json] Wrote {len(table)} entries from {total_files} files -> {args.out}")


if __name__ == '__main__':
    main()