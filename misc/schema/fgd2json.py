#!/usr/bin/env python3
"""
FGD -> JSON (with KeyValues, Inputs, Outputs, and BaseClass inheritance)
Usage:
    python fgd2json.py base.fgd halflife2.fgd -o out_dir/
    python fgd2json.py base.fgd halflife2.fgd -o out_dir/ --name schema.json
"""
import os
import json
import argparse


# ---------- Tokenizer ----------
class Tok:
    def __init__(self, s, i):
        self.s, self.i = s, i

    def eof(self):
        return self.i >= len(self.s)

    def peek(self):
        return self.s[self.i] if not self.eof() else ''

    def next(self):
        c = self.peek()
        self.i += 1
        return c


def skip_ws(t):
    while not t.eof():
        if t.peek() in ' \t\r\n':
            t.i += 1
        elif t.peek() == '/' and t.i + 1 < len(t.s) and t.s[t.i + 1] == '/':
            while not t.eof() and t.peek() != '\n':
                t.i += 1
        elif t.peek() == '/' and t.i + 1 < len(t.s) and t.s[t.i + 1] == '*':
            t.i += 2
            while t.i + 1 < len(t.s) and not (t.s[t.i] == '*' and t.s[t.i + 1] == '/'):
                t.i += 1
            t.i += 2
        else:
            break


def read_ident(t):
    skip_ws(t)
    start = t.i
    while not t.eof() and (t.peek().isalnum() or t.peek() == '_'):
        t.i += 1
    return t.s[start:t.i]


def read_string(t):
    """Read a quoted string ("...") or an unquoted token."""
    skip_ws(t)
    if t.peek() == '"':
        t.i += 1
        buf = []
        while not t.eof() and t.peek() != '"':
            if t.peek() == '\\' and t.i + 1 < len(t.s):
                t.i += 1
                buf.append(t.next())
            else:
                buf.append(t.next())
        if not t.eof():
            t.i += 1  # closing "
        return ''.join(buf)
    start = t.i
    specials = ' \t\r\n[]()":=,+'
    while not t.eof() and t.peek() not in specials:
        t.i += 1
    return t.s[start:t.i]


def read_string_concat(t):
    """Read a quoted string, supporting "a" + "b" concatenation."""
    s = read_string(t)
    while True:
        save = t.i
        skip_ws(t)
        if t.peek() == '+':
            t.i += 1
            s += read_string(t)
        else:
            t.i = save
            break
    return s


def expect(t, ch):
    skip_ws(t)
    if t.peek() != ch:
        raise SyntaxError(f"expected '{ch}' at {t.i}, got '{t.peek()}'")
    t.i += 1


# ---------- Parser ----------
class FgdParser:
    def __init__(self, path, include_stack=None):
        self.path = path
        with open(path, 'r', encoding='utf-8', errors='ignore') as f:
            self.text = f.read()
        self.t = Tok(self.text, 0)
        self.includes = []
        self.classes = {}
        self.include_stack = include_stack or []

    def parse(self):
        while True:
            skip_ws(self.t)
            if self.t.eof():
                break
            if self.t.peek() != '@':
                self.t.i += 1
                continue
            self.t.i += 1
            kw = read_ident(self.t)
            if kw == 'include':
                path = read_string(self.t)
                self._handle_include(path)
            elif kw in ('BaseClass', 'PointClass', 'SolidClass', 'NPCClass',
                        'FilterClass', 'KeyFrameClass', 'MoveClass'):
                self._parse_class(kw)
            elif kw in ('mapsize', 'materialexclusion', 'autovisgroup'):
                skip_ws(self.t)
                if self.t.peek() == '(':
                    depth = 0
                    while not self.t.eof():
                        c = self.t.next()
                        if c == '(':
                            depth += 1
                        elif c == ')':
                            depth -= 1
                            if depth == 0:
                                break
            else:
                while not self.t.eof() and self.t.peek() != '@':
                    self.t.i += 1
        return self.classes, self.includes

    def _merge_raw_class(self, existing, incoming):
        """Merge duplicate class definitions across included FGD files."""
        merged = dict(existing)
        for b in incoming.get('bases', []):
            if b not in merged['bases']:
                merged['bases'].append(b)
        for field in ('size', 'studio', 'color', 'description'):
            if incoming.get(field):
                merged[field] = incoming[field]
        if incoming.get('kind') != 'BaseClass':
            merged['kind'] = incoming['kind']

        for section in ('keyvalues', 'inputs', 'outputs'):
            by_name = {item['name']: item for item in merged.get(section, [])}
            for item in incoming.get(section, []):
                by_name[item['name']] = item
            merged[section] = list(by_name.values())
        return merged

    def _handle_include(self, rel):
        base_dir = os.path.dirname(os.path.abspath(self.path))
        p = os.path.normpath(os.path.join(base_dir, rel))
        if p in self.include_stack:
            print(f"[fgd2json] skip cyclic include: {p}")
            return
        if not os.path.exists(p):
            print(f"[fgd2json] WARN include not found: {p}")
            return
        self.includes.append(p)
        sub = FgdParser(p, self.include_stack + [p])
        sub_classes, sub_includes = sub.parse()
        for k, v in sub_classes.items():
            if k in self.classes:
                self.classes[k] = self._merge_raw_class(self.classes[k], v)
            else:
                self.classes[k] = v
        self.includes.extend(sub_includes)

    def _parse_class(self, kind):
        skip_ws(self.t)
        bases, size, studio, color = [], None, None, None
        while True:
            skip_ws(self.t)
            if self.t.eof() or self.t.peek() == '=':
                break
            ident = read_ident(self.t)
            if not ident:
                break
            skip_ws(self.t)
            if self.t.peek() == '(':
                arg = self._read_paren_group()
                if ident == 'base':
                    for x in arg.split(','):
                        x = x.strip()
                        if x and x not in bases:
                            bases.append(x)
                elif ident == 'size':
                    size = arg
                elif ident == 'studio':
                    studio = arg
                elif ident == 'color':
                    color = arg

        expect(self.t, '=')
        classname = read_ident(self.t)
        skip_ws(self.t)
        desc = ''
        if self.t.peek() == ':':
            self.t.i += 1
            desc = read_string_concat(self.t)
        skip_ws(self.t)
        if self.t.peek() != '[':
            self._record(kind, classname, bases, size, studio, color, desc, [], [], [])
            return
        self.t.i += 1  # '['
        kvs, inputs, outputs = self._parse_body()
        self._record(kind, classname, bases, size, studio, color, desc, kvs, inputs, outputs)

    def _read_paren_group(self):
        assert self.t.peek() == '('
        self.t.i += 1
        depth = 1
        start = self.t.i
        while not self.t.eof() and depth > 0:
            c = self.t.next()
            if c == '(':
                depth += 1
            elif c == ')':
                depth -= 1
                if depth == 0:
                    return self.t.s[start:self.t.i - 1]
        return self.t.s[start:]

    def _unquote(self, s):
        s = s.strip()
        if len(s) >= 2 and s[0] == '"' and s[-1] == '"':
            return s[1:-1]
        return s

    def _parse_io_decl(self):
        """Parse: input|output <Name>(<param_type>) [: "<description>"]"""
        skip_ws(self.t)
        io_name = read_ident(self.t)
        skip_ws(self.t)
        param_type = 'void'
        if self.t.peek() == '(':
            raw_type = self._read_paren_group().strip()
            param_type = raw_type.split()[0] if raw_type else 'void'
        skip_ws(self.t)
        io_desc = ''
        if self.t.peek() == ':':
            self.t.i += 1
            io_desc = read_string_concat(self.t)
        return {
            'name': io_name,
            'type': param_type,
            'desc': io_desc,
        }

    def _parse_body(self):
        """Parse [ ... ] body -> (keyvalues, inputs, outputs)"""
        kvs = []
        inputs = []
        outputs = []

        while True:
            skip_ws(self.t)
            if self.t.eof():
                break
            c = self.t.peek()
            if c == ']':
                self.t.i += 1
                break

            ident = read_ident(self.t)
            if not ident:
                self.t.i += 1
                continue

            if ident == 'input':
                decl = self._parse_io_decl()
                if decl['name']:
                    inputs.append(decl)
                continue

            if ident == 'output':
                decl = self._parse_io_decl()
                if decl['name']:
                    outputs.append(decl)
                continue

            # keyvalue: <name>(<type>) [: "<desc>" [: <default> [: "<long>"]]] [= [ choices ]]
            name = ident
            skip_ws(self.t)
            if self.t.peek() != '(':
                continue
            ktype = self._read_paren_group().strip()
            ktype = ktype.split()[0] if ktype else ''
            kv = {
                'name': name,
                'type': ktype,
                'desc': '',
                'default': '',
                'long': '',
                'choices': [],
            }
            skip_ws(self.t)
            if self.t.peek() == ':':
                self.t.i += 1
                kv['desc'] = read_string_concat(self.t)
            skip_ws(self.t)
            if self.t.peek() == ':':
                self.t.i += 1
                kv['default'] = read_string_concat(self.t)
            skip_ws(self.t)
            if self.t.peek() == ':':
                self.t.i += 1
                kv['long'] = read_string_concat(self.t)
            skip_ws(self.t)
            if self.t.peek() == '=':
                self.t.i += 1
                skip_ws(self.t)
                if self.t.peek() == '[':
                    self.t.i += 1
                    while True:
                        skip_ws(self.t)
                        if self.t.eof():
                            break
                        if self.t.peek() == ']':
                            self.t.i += 1
                            break
                        val = read_string(self.t)
                        skip_ws(self.t)
                        caption = ''
                        if self.t.peek() == ':':
                            self.t.i += 1
                            caption = read_string_concat(self.t)
                        skip_ws(self.t)
                        if self.t.peek() == ':':
                            self.t.i += 1
                            read_string_concat(self.t)  # default flag ignored
                        kv['choices'].append({'value': val, 'caption': caption or val})
            kvs.append(kv)

        return kvs, inputs, outputs

    def _record(self, kind, classname, bases, size, studio, color, desc, kvs, inputs, outputs):
        entry = {
            'kind': kind,
            'bases': bases,
            'size': self._unquote(size) if size else '',
            'studio': self._unquote(studio) if studio else '',
            'color': self._unquote(color) if color else '',
            'description': desc,
            'keyvalues': kvs,
            'inputs': inputs,
            'outputs': outputs,
        }
        if classname in self.classes:
            self.classes[classname] = self._merge_raw_class(self.classes[classname], entry)
        else:
            self.classes[classname] = entry


def resolve_inheritance(classes):
    """Recursively merge base class keyvalues, inputs, and outputs. Child overrides parent."""
    resolved = {}

    def resolve(name, stack):
        if name in resolved:
            return resolved[name]
        if name in stack:
            print(f"[fgd2json] WARN cyclic base: {name}")
            return classes.get(name, {})
        c = classes.get(name)
        if not c:
            return {}
        stack = stack + [name]

        merged_kv = {}
        merged_in = {}
        merged_out = {}

        for b in c.get('bases', []):
            base_cls = resolve(b, stack)
            for kv in base_cls.get('keyvalues', []):
                merged_kv[kv['name']] = kv
            for inp in base_cls.get('inputs', []):
                merged_in[inp['name']] = inp
            for outp in base_cls.get('outputs', []):
                merged_out[outp['name']] = outp

        for kv in c.get('keyvalues', []):
            merged_kv[kv['name']] = kv
        for inp in c.get('inputs', []):
            merged_in[inp['name']] = inp
        for outp in c.get('outputs', []):
            merged_out[outp['name']] = outp

        out = dict(c)
        out['keyvalues'] = list(merged_kv.values())
        out['inputs'] = list(merged_in.values())
        out['outputs'] = list(merged_out.values())
        resolved[name] = out
        return out

    for name in list(classes.keys()):
        resolve(name, [])
    return resolved


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('inputs', nargs='+')
    ap.add_argument('-o', '--out', default='.')
    ap.add_argument('--name', default=None, help='Output JSON filename (default: <first_input>.json)')
    ap.add_argument('--compact', action='store_true', help='Minify JSON output to reduce file size')
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)

    parser_helper = FgdParser.__new__(FgdParser)
    all_classes = {}
    for inp in args.inputs:
        p = FgdParser(inp)
        cs, _ = p.parse()
        for k, v in cs.items():
            if k in all_classes:
                all_classes[k] = parser_helper._merge_raw_class(all_classes[k], v)
            else:
                all_classes[k] = v
        print(f"[fgd2json] parsed {inp}: {len(cs)} classes")

    resolved = resolve_inheritance(all_classes)

    total_in = sum(len(c.get('inputs', [])) for c in resolved.values())
    total_out = sum(len(c.get('outputs', [])) for c in resolved.values())

    out_name = args.name or (os.path.splitext(os.path.basename(args.inputs[0]))[0] + '.json')
    out_path = os.path.join(args.out, out_name)
    with open(out_path, 'w', encoding='utf-8') as f:
        if args.compact:
            json.dump(resolved, f, separators=(',', ':'), ensure_ascii=False)
        else:
            json.dump(resolved, f, indent=2, ensure_ascii=False)
    print(f"[fgd2json] wrote {out_path} ({len(resolved)} classes, {total_in} inputs, {total_out} outputs)")


if __name__ == '__main__':
    main()
