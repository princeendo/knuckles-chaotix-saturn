"""Translate 68000 routines of a user-supplied ROM to C, for the comparison in docs/porting.md. The output holds code made from
the game: build/ only, never commit it.

Usage: uv run --no-project --with capstone --python 3.12 python tools/m68c.py local/ju.32x out.c 891D2A [more routine addresses]
ONLY=file keeps the routines listed there, one address a line, and leaves the rest as stubs.
ZONES="file ..." has such a list for each zone: what three or more need stays in out.c, the rest goes to out-0.c and so on (saturn/play).
SLOW=file lists routines that only run while a stage loads, for low work RAM.
HAND="address ..." leaves out routines that are written by hand elsewhere.
Each routine becomes one C function. Calls push their return address, so code that drops it to skip its caller still works.
"""
import collections
import copy
import os
import re
import struct
import sys

import capstone

from contents import ROUTINES, at

MD = capstone.Cs(capstone.CS_ARCH_M68K, capstone.CS_MODE_BIG_ENDIAN | capstone.CS_MODE_M68K_000)
SIZE = {'b': 8, 'w': 16, 'l': 32}
COND = {'eq': '!fz', 'ne': 'fz', 'cs': 'fc', 'cc': '!fc', 'mi': 'fn', 'pl': '!fn', 'vs': 'fv', 'vc': '!fv', 'hi': '(!fc && fz)',
        'ls': '(fc || !fz)', 'ge': '(!fn == !fv)', 'lt': '(!fn != !fv)', 'gt': '(fz && !fn == !fv)', 'le': '(!fz || !fn != !fv)',
        't': '1', 'f': '0', 'ra': '1'}
rom = b''
word = lambda a: struct.unpack_from('>H', rom, at(a))[0]
long = lambda a: struct.unpack_from('>I', rom, at(a))[0]
inside = lambda a: 0x880200 <= a < 0xA00000 and not a & 1


def split(text):
    out, depth, cur = [], 0, ''
    for ch in text:
        depth += (ch == '(') - (ch == ')')
        if ch == ',' and not depth:
            out.append(cur.strip())
            cur = ''
        else: cur += ch
    return out + [cur.strip()] if cur.strip() else out


def table(base):
    """Targets of a jump through base(pc, dN.w): bra.w entries, or word offsets from base."""
    if word(base) in (0x4EFB, 0x4EBB): base += 4       # counted from the jump itself
    out, a = [], base
    while word(a) >> 8 == 0x60:            # bra.w or bra.b entries
        out.append(a)
        a += 2 if word(a) & 0xFF else 4
    if out: return out
    end = base + 0x400
    while a < end:
        t = base + (word(a) ^ 0x8000) - 0x8000
        if not inside(t) or t <= a: break
        out.append(t)
        end, a = min(end, t), a + 2
    return out


class Operand:
    """One operand: pre code, an address or a register, post code."""
    def __init__(self, text, size):
        self.s, self.pre, self.post, self.addr, self.reg, self.imm = size, '', '', None, None, None
        n = max(size // 8, 1)
        hexa = lambda t: int(t.replace('$', '0x').replace('#', ''), 0)
        idx = lambda t: f'cpu_{t[:2]}' if t.endswith('.l') else f'SX16(cpu_{t[:2]})'
        if re.fullmatch(r'[ad][0-7]', text): self.reg = text
        elif text.startswith('#'): self.imm = hexa(text) & (2 ** size - 1)
        elif m := re.fullmatch(r'\((a[0-7])\)', text): self.addr = f'cpu_{m[1]}'
        elif m := re.fullmatch(r'\((a[0-7])\)\+', text):
            self.addr, self.post = f'cpu_{m[1]}', f'cpu_{m[1]} += {2 if n == 1 and m[1] == "a7" else n};'
        elif m := re.fullmatch(r'-\((a[0-7])\)', text):
            self.pre, self.addr = f'cpu_{m[1]} -= {2 if n == 1 and m[1] == "a7" else n};', f'cpu_{m[1]}'
        elif m := re.fullmatch(r'(-?\$?[0-9a-f]+)?\((a[0-7]|pc)(?:, ([ad][0-7]\.[wl])(?: \* 1)?)?\)', text):
            base = hexa(m[1]) if m[1] else 0
            self.addr = f'{base & 0xffffffff:#x}u' + ('' if m[2] == 'pc' else f' + cpu_{m[2]}') + (f' + {idx(m[3])}' if m[3] else '')
        elif m := re.fullmatch(r'\$([0-9a-f]+)\.([wl])', text):
            v = int(m[1], 16)
            self.addr = f'{(v | 0xffff0000 if m[2] == "w" and v & 0x8000 else v) & 0xffffffff:#x}u'
        else: raise ValueError(text)

    def read(self):
        mask = f' & M{self.s}' if self.s < 32 else ''
        if self.imm is not None: return f'{self.imm:#x}u'
        return f'(cpu_{self.reg}{mask})' if self.reg else f'R{self.s}(ea)'

    def write(self, value):
        if self.reg and self.reg[0] == 'a': return f'cpu_{self.reg} = SX{self.s}({value});'
        if self.reg: return f'cpu_{self.reg} = {value};' if self.s == 32 else f'cpu_{self.reg} = (cpu_{self.reg} & ~M{self.s}) | ({value} & M{self.s});'
        return f'W{self.s}(ea, {value});'


def reglist(text):
    out = []
    for part in text.split('/'):
        a, _, b = part.partition('-')
        out += [f'{a[0]}{n}' for n in range(int(a[1]), int((b or a)[1]) + 1)]
    return out


class Routine:
    def __init__(self, start):
        self.start, self.code, self.calls, self.pushed, self.todo = start, {}, set(), set(), [start]
        while self.todo:
            a = self.todo.pop()
            while a not in self.code:
                i = next(MD.disasm(rom[at(a):at(a) + 10], a, 1), None)
                if i is None or i.mnemonic.startswith('dc'):
                    self.code[a] = f'missing({a:#x}u); goto done;'
                    break
                try: text, stop = self.one(i)
                except ValueError as e: text, stop = f'missing({a:#x}u); goto done; /* {i.mnemonic} {e} */', True
                if rom[at(a):at(a) + 6] in WAITS: text = 'SAVE; game_wait(); LOAD; ' + text
                elif rom[at(a):at(a) + 5] == WAITS[0][:5]: text = 'SAVE; game_poll(); LOAD; ' + text
                if a in HOOKS: text = f'SAVE; {HOOKS[a]}; LOAD; ' + text
                self.code[a] = text if stop else f'{text} goto L_{a + i.size:x};'
                if stop: break
                a += i.size

    def one(self, i):
        name, _, sz = i.mnemonic.partition('.')
        S = SIZE.get(sz, 16)
        text = i.op_str
        if '(pc' in text and (name == 'movem' or name == 'btst' and text[0] == '#'):
            # capstone forgets the word before the address and is 2 too low
            d = word(i.address + 4)
            d = (d ^ 0x8000) - 0x8000 if word(i.address) & 7 == 2 else (d & 0xFF ^ 0x80) - 0x80
            text = re.sub(r'-?\$?[0-9a-f]+\(pc', f'${i.address + 4 + d:x}(pc', text)
        ops, nxt = split(text), i.address + i.size
        target = lambda: int(re.search(r'\$([0-9a-f]+)', ops[-1])[1], 16)
        both = lambda s, d, body: f'{{ {s.pre} u32 {"ea = " + s.addr + "; u32 " if s.addr else ""}s = {s.read()}; {s.post} {{ {d.pre} {"u32 ea = " + d.addr + "; " if d.addr else ""}u32 t = {d.read()}, r; {body} {d.post} }} }}'
        if name in ('rts',): return 'cpu.pc = R32(cpu_a7); cpu_a7 += 4; goto back;', True
        if name == 'rte': return 'cpu.pc = R32(cpu_a7 + 2); cpu_a7 += 6; goto back;', True
        if name in ('jsr', 'bsr', 'jmp'):
            indirect = '(' in ops[0]
            call = lambda what: f'cpu_a7 -= 4; W32(cpu_a7, {nxt:#x}u); SAVE; {what} LOAD; if (cpu.pc != {nxt:#x}u) goto back;'
            if not indirect:
                t = target()
                if t >> 15 == 1: t |= 0xFF0000
                if not inside(t):       # the game keeps a jmp in work RAM and changes its address
                    ea = f'{{ u32 ea = R16({t:#x}u) == 0x4ef9 ? R32({t + 2:#x}u) : {t:#x}u; '
                    return (ea + 'SAVE; dispatch(ea); LOAD; goto back; }', True) if name == 'jmp' else (ea + call('dispatch(ea);') + ' }', False)
                self.calls.add(t)
                return (f'SAVE; F_{t:x}(); LOAD; goto back;', True) if name == 'jmp' else (call(f'F_{t:x}();'), False)
            o = Operand(ops[0], 32)
            if name == 'jmp' and ('pc' in ops[0] or i.address in LOOPS):
                ts = LOOPS.get(i.address) or table(target())
                if i.address in APART:
                    self.calls.update(ts)
                    return f'{{ u32 ea = {o.addr}; SAVE; dispatch(ea); LOAD; goto back; }}', True
                self.todo += ts
                return f'switch ({o.addr}) {{ ' + ' '.join(f'case {t:#x}u: goto L_{t:x};' for t in dict.fromkeys(ts)) + f' }} {{ u32 ea = {o.addr}; SAVE; dispatch(ea); LOAD; goto back; }}', True
            if 'pc' in ops[0]: self.calls.update(table(target()))
            if name == 'jmp': return f'{{ u32 ea = {o.addr}; SAVE; dispatch(ea); LOAD; goto back; }}', True
            return f'{{ u32 ea = {o.addr}; {call("dispatch(ea);")} }}', False
        if name == 'dbra': name = 'dbf'         # 'ra' means always for a branch, but never stop early for a loop
        if name.startswith('db') and name[2:] in COND:
            self.todo.append(target())
            r = f'cpu_{ops[0]}'
            return f'if (!{COND[name[2:]]}) {{ u32 r = ({r} - 1) & 0xffff; {r} = ({r} & 0xffff0000u) | r; if (r != 0xffff) goto L_{target():x}; }}', False
        if name[0] == 'b' and name[1:] in COND:
            self.todo.append(target())
            return (f'goto L_{target():x};', True) if name == 'bra' else (f'if ({COND[name[1:]]}) goto L_{target():x};', False)
        if name[0] == 's' and name[1:] in COND:
            d = Operand(ops[0], 8)
            return f'{{ {d.pre} {"u32 ea = " + d.addr + ";" if d.addr else ""} {d.write(f"({COND[name[1:]]} ? 0xffu : 0u)")} {d.post} }}', False
        if name == 'nop': return ';', False
        if name in ('move', 'andi', 'ori', 'eori') and ops[-1] in ('sr', 'ccr'):      # flags only, there is no interrupt mask
            o, op = Operand(ops[0], 16), {'move': '', 'andi': 'FLAGS & ', 'ori': 'FLAGS | ', 'eori': 'FLAGS ^ '}[name]
            return f'{{ {o.pre} u32 {"ea = " + o.addr + "; u32 " if o.addr else ""}s = {op}{o.read()}; {o.post} SETFLAGS(s); }}', False
        if name == 'move' and ops[0] == 'sr':
            d = Operand(ops[1], 16)
            return f'{{ {d.pre} {"u32 ea = " + d.addr + ";" if d.addr else ""} u32 r = FLAGS; {d.write("r")} {d.post} }}', False
        if name == 'movem':
            n, load = S // 8, not re.match(r'[ad]\d', ops[0])
            regs, mem = reglist(ops[1 if load else 0]), ops[0 if load else 1]
            if m := re.fullmatch(r'-\((a\d)\)', mem):
                return ' '.join(f'cpu_{m[1]} -= {n}; W{S}(cpu_{m[1]}, cpu_{r});' for r in reversed(regs)), False
            o = Operand(mem.rstrip('+') if mem.endswith('+') else mem, S)
            out = f'{{ u32 ea = {o.addr}; ' + ' '.join((f'cpu_{r} = SX{S}(R{S}(ea + {k * n}));' if load else f'W{S}(ea + {k * n}, cpu_{r});') for k, r in enumerate(regs))
            return out + (f' cpu_{mem[1:3]} = ea + {n * len(regs)};' if mem.endswith('+') else '') + ' }', False
        if name == 'pea' and (m := re.fullmatch(r'\$([0-9a-f]+)(\(pc\)|\.l)', ops[0])) and 0x880000 <= int(m[1], 16) < 0xA00000 and not int(m[1], 16) & 1:
            self.pushed.add(int(m[1], 16))      # the game returns to it with rts
            self.todo.append(int(m[1], 16))
        if name in ('lea', 'pea'):
            o = Operand(ops[0], 32)
            return (f'cpu_{ops[1]} = {o.addr};' if name == 'lea' else f'{{ u32 ea = {o.addr}; cpu_a7 -= 4; W32(cpu_a7, ea); }}'), False
        if name == 'movep' and S == 16 and ops[1][0] == 'd': return f'{{ u32 ea = {Operand(ops[0], 8).addr}; cpu_{ops[1]} = (cpu_{ops[1]} & 0xffff0000u) | R8(ea) << 8 | R8(ea + 2); }}', False
        if name == 'exg': return f'{{ u32 t = cpu_{ops[0]}; cpu_{ops[0]} = cpu_{ops[1]}; cpu_{ops[1]} = t; }}', False
        if name == 'swap': return f'{{ u32 r = cpu_{ops[0]}; r = r >> 16 | r << 16; cpu_{ops[0]} = r; LOGIC(32); }}', False
        if name == 'ext':
            d = Operand(ops[0], S)
            return f'{{ u32 r = SX{S // 2}(cpu_{ops[0]}); LOGIC({S}); {d.write("r")} }}', False
        if name in ('clr', 'tst', 'not', 'neg', 'tas'):
            d = Operand(ops[0], 8 if name == 'tas' else S)
            body = {'clr': 'r = 0; LOGIC(%d);', 'tst': 'r = t; LOGIC(%d);', 'not': 'r = ~t; LOGIC(%d);', 'neg': '{ u32 s = t; t = 0; SUB(%d); }', 'tas': 'r = t; LOGIC(%d); r |= 0x80;'}[name] % d.s
            return f'{{ {d.pre} {"u32 ea = " + d.addr + "; " if d.addr else ""}u32 t = {d.read() if name != "clr" else 0}, r; (void)t; {body} {d.write("r") if name != "tst" else ""} {d.post} }}', False
        if name in ('move', 'movea', 'moveq'):
            if name == 'moveq': return f'{{ u32 r = {(int(ops[0][1:].replace("$", "0x"), 0) ^ 0x80) - 0x80 & 0xffffffff:#x}u; LOGIC(32); cpu_{ops[1]} = r; }}', False
            s, d = Operand(ops[0], S), Operand(ops[1], S)
            flags = '' if ops[1][0] == 'a' else f'LOGIC({S});'
            return f'{{ {s.pre} u32 {"ea = " + s.addr + ", " if s.addr else ""}r = {s.read()}; {s.post} {{ {d.pre} {"u32 ea = " + d.addr + ";" if d.addr else ""} {flags} {d.write("r")} {d.post} }} }}', False
        if name in ('add', 'addi', 'addq', 'adda', 'sub', 'subi', 'subq', 'suba', 'cmp', 'cmpi', 'cmpa', 'cmpm', 'and', 'andi', 'or', 'ori', 'eor', 'eori'):
            s, d = Operand(ops[0], S), Operand(ops[1], S)
            kind = name[:3] if name[:2] != 'or' and name[:3] != 'eor' else name.rstrip('i')
            if ops[1][0] == 'a' and '(' not in ops[1]:
                d = Operand(ops[1], 32)
                return both(s, d, f's = SX{S}(s); ' + {'add': f'(void)r; cpu_{ops[1]} = t + s;', 'sub': f'(void)r; cpu_{ops[1]} = t - s;', 'cmp': 'CMP(32);'}[kind]), False
            op = {'add': 'ADD(%d);', 'sub': 'SUB(%d);', 'cmp': 'CMP(%d);', 'and': 'r = t & s; LOGIC(%d);', 'or': 'r = t | s; LOGIC(%d);', 'eor': 'r = t ^ s; LOGIC(%d);'}[kind] % S
            return both(s, d, op + ('' if kind == 'cmp' else ' ' + d.write('r'))), False
        if name in ('btst', 'bset', 'bclr', 'bchg'):
            d = Operand(ops[1], 32 if re.fullmatch(r'd\d', ops[1]) else 8)
            s = Operand(ops[0], 32)
            do = {'btst': '', 'bset': d.write('(t | s)'), 'bclr': d.write('(t & ~s)'), 'bchg': d.write('(t ^ s)')}[name]
            return f'{{ {d.pre} {"u32 ea = " + d.addr + "; " if d.addr else ""}u32 s = 1u << ({s.read()} & {d.s - 1}), t = {d.read()}; fz = t & s; {do} {d.post} }}', False
        if name in ('asl', 'asr', 'lsl', 'lsr', 'rol', 'ror', 'roxl', 'roxr'):
            d = Operand(ops[-1], S)
            count = '1' if len(ops) == 1 else f'({Operand(ops[0], 32).read()} & 63)'
            step = {'asl': 'fc = t & H{0}; r = (t << 1) & M{0}; fv |= (r ^ t) & H{0}; fx = fc;', 'lsl': 'fc = t & H{0}; r = (t << 1) & M{0}; fx = fc;',
                    'asr': 'fc = t & 1; r = t >> 1 | (t & H{0}); fx = fc;', 'lsr': 'fc = t & 1; r = t >> 1; fx = fc;',
                    'rol': 'fc = t & H{0}; r = ((t << 1) & M{0}) | !!fc;', 'ror': 'fc = t & 1; r = t >> 1 | (fc ? H{0} : 0);',
                    'roxl': 'fc = t & H{0}; r = ((t << 1) & M{0}) | !!fx; fx = fc;', 'roxr': 'fc = t & 1; r = t >> 1 | (fx ? H{0} : 0); fx = fc;'}[name].format(S)
            return f'{{ {d.pre} {"u32 ea = " + d.addr + "; " if d.addr else ""}u32 t = {d.read()}, r = t, n = {count}; fv = 0; fc = {"!!fx" if "x" in name else 0}; while (n--) {{ {step} t = r; }} fn = r & H{S}; fz = r; {d.write("r")} {d.post} }}', False
        if name in ('muls', 'mulu', 'divs', 'divu'):
            s, d = Operand(ops[0], 16), f'cpu_{ops[1]}'
            get = f'{s.pre} u32 {"ea = " + s.addr + ", " if s.addr else ""}s = {s.read()}, r; {s.post}'
            if name == 'muls': return f'{{ {get} r = (u32)((s32)(s16)s * (s32)(s16){d}); LOGIC(32); {d} = r; }}', False
            if name == 'mulu': return f'{{ {get} r = s * ({d} & 0xffff); LOGIC(32); {d} = r; }}', False
            if name == 'divu': return f'{{ {get} if (!s) missing({i.address:#x}u); else {{ u32 q = {d} / s; fc = 0; if (q > 0xffff) fv = 1; else {{ r = q; {d} = ({d} % s) << 16 | q; LOGIC(16); }} }} (void)r; }}', False
            return f'{{ {get} if (!s) missing({i.address:#x}u); else {{ int64_t t = (s32){d}, q = t / (s16)s; fc = 0; if (q != (s16)q) fv = 1; else {{ {d} = (u32)((s32)(t % (s16)s) << 16) | ((u32)q & 0xffff); r = (u32)q; LOGIC(16); }} }} (void)r; }}', False
        if name in ('addx', 'subx') and ops[0][0] == 'd':
            s, d = Operand(ops[0], S), Operand(ops[1], S)
            op = f'u64_{name}'
            return both(s, d, f'{{ uint64_t w = {"(uint64_t)t + s + !!fx" if name == "addx" else "(uint64_t)t - s - !!fx"}; r = (u32)w & M{S}; fx = fc = (u32)(w >> {S}) & 1; fn = r & H{S}; fz |= r; fv = {"(s ^ r) & (t ^ r)" if name == "addx" else "(s ^ t) & (r ^ t)"} & H{S}; }} {d.write("r")}'), False
        raise ValueError(i.op_str)

    def compared(self, entries):
        """The code, where a signed branch that is only reached from the comparison before it tests fl, which SUB and CMP set, in place of N and V."""
        lines, came = dict(self.code), collections.defaultdict(list)
        for a in lines:
            for t in re.findall(r'goto L_([0-9a-f]+)', lines[a]): came[int(t, 16)].append(a)
        for a in sorted(lines):
            if not lines[a].startswith('if (') or 'fn' not in lines[a] or 'fv' not in lines[a]: continue
            b = a
            while b not in entries | self.pushed and len(came[b]) == 1 and came[b][0] < b:
                b = came[b][0]
                if re.search(r'\b(SUB|CMP)\(', lines[b]): lines[a] = lines[a].replace('!fn == !fv', '!fl').replace('!fn != !fv', 'fl')
                if not self.code[b].startswith('if ('): break
        return lines

    def text(self, *entries):
        """One routine, or one with several entries if some share code. Only registers the routine names are copied in, only those it changes are copied back.
        Flags always are: the game often tests the flags a called routine left."""
        lines = self.compared({self.start, *entries})
        code = '\n'.join(f'L_{a:x}: {lines[a]}' for a in sorted(lines))
        used = sorted(set(re.findall(r'cpu_([ad][0-7])', code)))
        changed = [r for r in used if re.search(rf'cpu_{r} (?:=|\+=|-=) ', code)]
        save = ' '.join(f'cpu.{r[0]}[{r[1]}] = cpu_{r};' for r in changed) + ' cpu.n = fn; cpu.z = fz; cpu.v = fv; cpu.c = fc; cpu.x = fx;'
        load = ' '.join(f'cpu_{r} = cpu.{r[0]}[{r[1]}];' for r in used) + ' fn = cpu.n; fz = cpu.z; fv = cpu.v; fc = cpu.c; fx = cpu.x;'
        head = ('u32 ' + ', '.join(f'cpu_{r} = cpu.{r[0]}[{r[1]}]' for r in used) + '; ' if used else '') + 'u32 fn = cpu.n, fz = cpu.z, fv = cpu.v, fc = cpu.c, fx = cpu.x, fl;'
        back = 'back: switch (cpu.pc) { ' + ' '.join(f'case {t:#x}u: goto L_{t:x};' for t in sorted(self.pushed)) + ' }\n' if self.pushed else 'back:\n'
        first = f'static void F_{self.start:x}(void) {{\n    {head}\n    goto L_{self.start:x};\n'
        if entries: first = f'static void B_{self.start:x}(u32 at) {{\n    {head}\n    switch (at) {{ {" ".join(f"case {a:#x}u: goto L_{a:x};" for a in entries)} }}\n'
        return (first + re.sub(r'\bLOAD;', load, re.sub(r'\bSAVE;', save, code)) + f'\n{back}done: {save}\n}}' +
                ''.join(f'\nstatic void F_{a:x}(void) {{\n    B_{self.start:x}({a:#x}u);\n}}' for a in entries))


def merged(routines):
    """The game jumps into the middle of long routines: those that share SHARED instructions become one with several entries.
    Gives the entries and the text of each."""
    group, owner = {a: a for a in routines}, {}
    def top(a):
        while group[a] != a: a = group[a]
        return a
    shared = collections.Counter()
    for a in sorted(routines):
        for at in routines[a].code: owner.setdefault(at, []).append(a)
    for who in owner.values(): shared.update((who[0], b) for b in who[1:])
    for (a, b), n in shared.items():
        if n >= SHARED: group[max(top(a), top(b))] = min(top(a), top(b))
    for a in sorted(routines):
        if group[a] != a: continue
        entries = [b for b in sorted(routines) if top(b) == a]
        for b in entries[1:]:
            routines[a].code.update(routines[b].code)
            routines[a].pushed |= routines[b].pushed
        yield entries, routines[a].text(*(entries if entries[1:] else ()))


SHARED = 20


# Jumps that are part of a loop. As calls they would nest, once for each row of a tile.
LOOPS = {0x8f4992: [0x8f49b8, 0x8f49c2, 0x8f49ce, 0x8f49d8], 0x8f4d2a: list(range(0x8f4d2e, 0x8f4dae, 16))}
# The jump to one of 34 parts of all bosses. As one routine they would all be in memory in every zone.
APART = {0x8acbfc}
# The bonus stage runs inside a stage: its picture replaces the stage's, and the other way round. docs/bonus.md
HOOKS = {0x8bcd46: 'game_bonus(1)', 0x8be1ac: 'game_bonus(0)'}
WAITS = [bytes.fromhex(h) for h in ('4a38ffd16afa', '4a38ffd167fa', '4a38ffd166fa', 'b078e00467fa')]
                                            # tst.b FFD1, bpl, beq or bne to itself; cmp.w E004,d0, beq to itself: how the modes wait for the next frame.
                                            # With another target, bpl is work that goes on until the frame comes


def write(path, done, elsewhere, here, texts, zones):
    """One C file. With zones it is the part that stays in memory: what it lacks is looked up in the block of a zone, game_block.
    Without (None) it is such a block, whose table of routines comes first."""
    away = 'missing' if zones == [] else 'dispatch'
    with open(path, 'w') as f:
        print('/* Made from the game by tools/m68c.py. Private, never commit. */\n#include "m68c.h"', file=f)
        for a in sorted(done): print(f'{"" if a in elsewhere or zones and a in here else "static "}void F_{a:x}(void);', file=f)
        for a in sorted(set(done) - elsewhere - here): print(f'static void F_{a:x}(void) {{ {away}({a:#x}u); }}', file=f)
        for text in texts: print(re.sub(r'(?m)^(SLOW )?static void F_', r'\1void F_', text) if zones else text, file=f)
        table = '\n'.join(f'    {{{a:#x}, F_{a:x}}},' for a in sorted(here & set(done)))
        if zones is None:
            print(f'__attribute__((section(".head"), used)) const struct block block = {{{len(here)}, {{\n{table}\n}}}};', file=f)
            return
        print(f'static const struct block table = {{{len(here & set(done))}, {{\n{table}\n}}}};', file=f)
        print('''static int search(const struct block *b, u32 a)
{
    u32 low = 0, high = b->count;
    while (low < high) {
        u32 i = (low + high) >> 1, at = b->routine[i].at;
        if (at == a) { b->routine[i].run(); return 1; }
        if (at < a) low = i + 1; else high = i;
    }
    return 0;
}
void dispatch(u32 a) {
    a &= 0xffffff;
    if (!search(&table, a)''' + (' && !(game_block && search(game_block, a))' if zones else '') + ') missing(a);\n}', file=f)


def main():
    global rom
    rom = open(sys.argv[1], 'rb').read()
    hand = {0x8f4000, 0x8f4084, 0x8f41b4, 0x8f492a, 0x883262, 0x885850, 0xff0200} | {int(a, 16) for a in os.environ.get('HAND', '').split()}     # saturn/engine/video.c, game.c
    todo, done = [int(a, 16) for a in sys.argv[3:]], {}
    todo += [long(ROUTINES + 4 * k) for k in range(201)]
    while todo:
        a = todo.pop()
        if a in done: continue
        done[a] = None if a in hand else Routine(a)
        if done[a]: todo += done[a].calls - set(done)
    read = lambda path: {int(l, 16) for l in open(path)}
    zones = [read(p) for p in os.environ.get('ZONES', '').split()]
    only = set().union(*zones) if zones else read(os.environ['ONLY']) if 'ONLY' in os.environ else set(done)
    stays = {a for a in only if done.get(a) and (not zones or sum(a in z for z in zones) > 2)}
    # Merged apart for each file: the bosses share code, and as one routine for all zones it would have to stay in memory.
    texts = lambda which: list(merged({a: copy.deepcopy(done[a]) for a in which if done.get(a)}))
    slow = read(os.environ['SLOW']) if 'SLOW' in os.environ else set()
    resident = hand | stays
    write(sys.argv[2], done, hand, resident, [re.sub(r'(?m)^static void ', 'SLOW static void ', t) if set(e) <= slow else t for e, t in texts(stays)], zones)
    for n, zone in enumerate(zones):
        write(re.sub(r'\.c$', f'-{n}.c', sys.argv[2]), done, resident, {a for a in zone - stays if done.get(a)}, [t for _, t in texts(zone - stays)], None)
    done = {a: r for a, r in done.items() if r}
    bad = [t for r in done.values() for t in r.code.values() if t.startswith('missing')]
    print(f'{len(done)} routines, {sum(len(r.code) for r in done.values())} instructions, {len(bad)} not translated')
    for t in sorted(set(bad))[:20]: print('  ', t)


if __name__ == '__main__':
    main()
