#!/usr/bin/env python3
"""
vcd2json.py - Convert Source VCD (Faceposer text) to JSON.
Line-based scanner (VCD is line-oriented).
"""
import re, json, argparse

def parse_vcd(path):
    with open(path, 'r', encoding='utf-8', errors='ignore') as f:
        lines = f.readlines()

    actor = None
    actors = []
    current_event = None
    event_type = None
    stoppoint_time = 0.0

    for line in lines:
        s = line.strip()
        if not s or s.startswith('//'):
            continue

        m = re.match(r'^actor\s+"([^"]+)"', s)
        if m:
            actor = {'name': m.group(1), 'speak': [], 'gestures': [], 'movetos': [], 'lookats': []}
            actors.append(actor)
            current_event = None
            continue

        m = re.match(r'^event\s+(\w+)\s+"([^"]*)"', s)
        if m:
            event_type = m.group(1)
            current_event = {'type': event_type, 'name': m.group(2),
                             'time': 0.0, 'end': 0.0, 'param': ''}
            continue

        if s.startswith('event stoppoint'):
            event_type = 'stoppoint'
            current_event = {'type': 'stoppoint', 'name': '', 'time': 0.0, 'end': 0.0, 'param': ''}
            continue

        m = re.match(r'^time\s+([-\d.]+)\s+([-\d.]+)', s)
        if m and current_event is not None:
            current_event['time'] = float(m.group(1))
            current_event['end']  = float(m.group(2))
            continue
        m = re.match(r'^time\s+([-\d.]+)', s)
        if m and current_event is not None:
            current_event['time'] = float(m.group(1))
            continue

        m = re.match(r'^param\s+"([^"]*)"', s)
        if m and current_event is not None:
            current_event['param'] = m.group(1)
            continue

        if s == '}' and current_event is not None:
            if event_type == 'speak' and actor is not None:
                if current_event['param']:
                    actor['speak'].append(current_event)
            elif event_type == 'gesture' and actor is not None:
                if current_event['param'] and current_event['param'] != 'NULL':
                    actor['gestures'].append(current_event)
            elif event_type == 'moveto' and actor is not None:
                if current_event['param']:
                    actor['movetos'].append(current_event)
            elif event_type == 'lookat' and actor is not None:
                if current_event['param']:
                    actor['lookats'].append(current_event)
            elif event_type == 'stoppoint':
                stoppoint_time = max(stoppoint_time, current_event['time'])
            current_event = None
            event_type = None
            continue

    return {
        'scene': path.replace('\\', '/'),
        'duration': stoppoint_time,
        'actors': actors,
    }

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('vcd', help='input .vcd file')
    ap.add_argument('-o', '--out', default=None, help='output .json')
    args = ap.parse_args()
    out = parse_vcd(args.vcd)
    out_path = args.out or (args.vcd.rsplit('.', 1)[0] + '.json')
    with open(out_path, 'w', encoding='utf-8') as f:
        json.dump(out, f, indent=2)
    print(f"[vcd2json] Wrote {out_path}")