"""Usage: python3 tools/gen_half_life_classes.py HALF_LIFE_FOLDER > src/fixes/half_life_classes.h (needs capstone)

Finds what src/fixes/half_life_classes.c changes in the Mac libraries of Half-Life's 25th anniversary build: the
tables of virtual functions with the entry CBaseEntity::MyTogglePointer, and the calls that reach the wrong entry.
Which source files were compiled again is known from the dates in the debug symbols. What a call goes through is
followed from register to register, because the engine's function table and the game rules are called the same way."""
import bisect
import collections
import os
import struct
import sys

import capstone
from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_OP_REG

COMPILED_AGAIN = 0x652e0000  # October 17, 2023
SLOT = 17            # CBaseEntity::MyTogglePointer, new
MONSTER_SLOT = 58    # the first entry of CBaseMonster; IsAllowedToSpeak is new there
SENTENCE_SLOT = 89   # PlaySentence, PlayScriptedSentence and SentenceStop, gone from CBaseMonster
WEAPON_SLOTS = 90    # no weapon has more entries
LIBRARIES = (('server', 'valve/dlls/hl.dylib'), ('client', 'valve/cl_dlls/client.dylib'))
PARTS = {'al': 'eax', 'ah': 'eax', 'ax': 'eax', 'bl': 'ebx', 'bh': 'ebx', 'bx': 'ebx', 'cl': 'ecx', 'ch': 'ecx',
         'cx': 'ecx', 'dl': 'edx', 'dh': 'edx', 'dx': 'edx', 'si': 'esi', 'di': 'edi'}
NOT_OBJECTS = {('global', '_g_pGameRules'), ('global', '_gEngfuncs'), ('global', '_g_engfuncs')}
UNKNOWN = ('other', frozenset(['?']))
decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
decoder.detail = True


class Library:
    def __init__(self, path):
        self.data = open(path, 'rb').read()
        self.segments, self.sections, symbols = [], [], []
        at = 28
        for _ in range(struct.unpack_from('<I', self.data, 16)[0]):
            command, size = struct.unpack_from('<II', self.data, at)
            if command == 1:
                address, _, offset, length, _, _, count, _ = struct.unpack_from('<8I', self.data, at + 24)
                self.segments.append((address, offset, length))
                for k in range(count):
                    section = at + 56 + 68 * k
                    name = self.data[section:section + 16].rstrip(b'\0').decode()
                    self.sections.append((name,) + struct.unpack_from('<2I', self.data, section + 32))
            elif command == 2:
                table, count, strings, _ = struct.unpack_from('<4I', self.data, at + 8)
                for k in range(count):
                    name, kind, _, _, value = struct.unpack_from('<IBBHI', self.data, table + 12 * k)
                    end = self.data.index(b'\0', strings + name)
                    symbols.append((self.data[strings + name:end].decode('latin1'), kind, value))
            at += size
        self.names = {}
        self.functions = {}  # address -> (size, name, source file, compiled again)
        again, tables, started, source = False, {}, None, None
        for name, kind, value in symbols:
            if kind == 0x66:
                again, source = value >= COMPILED_AGAIN, name.split('/')[-1]
            elif kind == 0x24 and name:
                started = value, name
            elif kind == 0x24:
                self.functions[started[0]] = (value, started[1], source, again)
            elif kind in (0x20, 0x26) and name.startswith('__ZTV'):
                tables[name] = again
            elif not kind & 0xe0 and kind & 0xe == 0xe:
                self.names.setdefault(value, name)
        self.addresses = sorted(self.names)
        self.text = next(s for s in self.sections if s[0] == '__text')
        self.tables = []
        for address, name in self.names.items():
            if not name.startswith('__ZTV'):
                continue
            entries = self.entries(address + 8)
            names = [self.names.get(entry, '') for entry in entries]
            if len(names) <= SLOT or not names[4].endswith('7RestoreER8CRestore'):
                continue
            newer = names[SLOT].endswith('15MyTogglePointerEv')
            assert newer == tables[name], name
            if newer:
                self.tables.append((address + 8, len(entries)))

    def word(self, address):
        for start, offset, length in self.segments:
            if start <= address < start + length:
                return struct.unpack_from('<I', self.data, address - start + offset)[0]
        return 0

    def entries(self, address):
        end = self.addresses[bisect.bisect_right(self.addresses, address)]
        found = []
        while address < end and (not self.word(address) or self.word(address) in self.names):
            found.append(self.word(address))
            address += 4
        return found

    def code(self, address, size):
        start, offset, _ = next(s for s in self.segments if s[0] <= address < s[0] + s[2])
        return self.data[address - start + offset:address - start + offset + size]


def origin(value):
    if value is None:
        return frozenset(['?'])
    return frozenset([value]) if value[0] in ('constant', 'global') else value[1]


def is_table(value):
    """The first word of an object: read through a pointer, or from an object that has a name."""
    return bool(value) and (value[0] == 'table' or (value[0] == 'global' and value[1] is not None))


def join(a, b):
    if a == b:
        return a
    if a and b and a[0] == b[0] and a[0] in ('table', 'function', 'other'):
        return (a[0], a[1] | b[1])
    if a and b and {a[0], b[0]} <= {'other', 'global', 'constant'}:
        return ('other', origin(a) | origin(b))
    return None


def calls_through_tables(library, start, size):
    """The calls and loads in one function that go through a table of virtual functions, as {address: (offset, origin)}."""
    code = list(decoder.disasm(library.code(start, size), start))
    index = {i.address: k for k, i in enumerate(code)}
    targets = {i.operands[0].imm for i in code if i.mnemonic[0] == 'j' and i.operands[0].type == X86_OP_IMM}
    states, work, called, loaded, used = {0: {}}, [0], {}, {}, set()

    def value(state, operand, i):
        if operand.type == X86_OP_REG:
            return state.get(i.reg_name(operand.reg))
        if operand.type == X86_OP_IMM:
            return ('constant', operand.imm & 0xffffffff)
        memory = operand.mem
        if not memory.base or memory.index:
            return UNKNOWN
        base = i.reg_name(memory.base)
        if base in ('ebp', 'esp'):
            return state.get((base, memory.disp), UNKNOWN)
        held = state.get(base)
        if held and held[0] == 'constant':
            address = (held[1] + memory.disp) & 0xffffffff
            section = next((s[0] for s in library.sections if s[1] <= address < s[1] + s[2]), '')
            return ('constant', library.word(address)) if 'symbol_ptr' in section else ('global', library.names.get(address))
        if memory.disp == 0:
            return ('table', origin(held))
        if is_table(held) and memory.disp >= 4 * SLOT:
            loaded[i.address] = (memory.disp, origin(held))
            return ('function', frozenset([i.address]))
        return UNKNOWN

    def go(state, operand, i):
        if operand.type == X86_OP_MEM and operand.mem.base:
            held = state.get(i.reg_name(operand.mem.base))
            if is_table(held) and not operand.mem.index:
                called[i.address] = (operand.mem.disp, origin(held))
        target = value(state, operand, i)
        if target and target[0] == 'function':
            used.update(target[1])
            return True
        return False

    while work:
        k = work.pop()
        state = dict(states[k])
        while True:
            i = code[k]
            name, operands, following = i.mnemonic, i.operands, [k + 1]
            if name == 'call':
                go(state, operands[0], i)
                if operands[0].type == X86_OP_IMM and operands[0].imm == i.address + i.size:
                    state['pushed'] = ('constant', operands[0].imm)
                else:
                    state.update(eax=UNKNOWN, ecx=None, edx=None)
            elif name == 'pop':
                state[i.reg_name(operands[0].reg)] = state.pop('pushed', None)
            elif name == 'mov':
                target, source = operands
                moved = value(state, source, i) if source.size == 4 else None
                if target.type == X86_OP_REG:
                    register = i.reg_name(target.reg)
                    state[PARTS.get(register, register)] = moved
                elif target.mem.base and i.reg_name(target.mem.base) in ('ebp', 'esp') and not target.mem.index:
                    state[(i.reg_name(target.mem.base), target.mem.disp)] = moved
            elif name == 'lea':
                memory = operands[1].mem
                held = state.get(i.reg_name(memory.base)) if memory.base else None
                known = held and held[0] == 'constant' and not memory.index
                state[i.reg_name(operands[0].reg)] = ('constant', held[1] + memory.disp & 0xffffffff) if known else UNKNOWN
            elif name.startswith('cmov'):
                register = i.reg_name(operands[0].reg)
                state[register] = join(state.get(register), value(state, operands[1], i))
            elif name[0] == 'j':
                if operands[0].type == X86_OP_IMM:
                    following = ([index[operands[0].imm]] if operands[0].imm in index else []) + ([] if name == 'jmp' else [k + 1])
                elif go(state, operands[0], i) or operands[0].type != X86_OP_REG:
                    following = []
                else:
                    following = [q for q in range(1, len(code))
                                 if code[q - 1].mnemonic in ('jmp', 'ret') and code[q].address not in targets]
            elif name in ('ret', 'hlt', 'ud2'):
                following = []
            elif operands and operands[0].type == X86_OP_REG and name not in ('cmp', 'test', 'push'):
                register = i.reg_name(operands[0].reg)
                register, held = PARTS.get(register, register), state.get(register)
                if name in ('add', 'sub') and operands[1].type == X86_OP_IMM and held and held[0] == 'constant':
                    state[register] = ('constant', held[1] + operands[1].imm * (1 if name == 'add' else -1) & 0xffffffff)
                elif register != 'esp':
                    state[register] = UNKNOWN
            changed = []
            for q in following:
                if q >= len(code):
                    continue
                if q not in states:
                    states[q] = dict(state)
                    changed.append(q)
                    continue
                joined = {key: join(held, state.get(key)) for key, held in states[q].items()}
                if joined != states[q]:
                    states[q] = joined
                    changed.append(q)
            if following == [k + 1] and changed:
                k += 1
                state = dict(states[k])
                continue
            work += changed
            break
    called.update({address: loaded[address] for address in used})
    return called


def new_offset(offset, again, monster):
    """Where a call from a source file finds its function once MyTogglePointer is out of the tables."""
    slot = offset // 4
    if again:
        return offset - 4 if slot > SLOT else offset
    if not monster or slot < MONSTER_SLOT:
        return offset
    assert not SENTENCE_SLOT <= slot < SENTENCE_SLOT + 3
    return offset + 4 if slot < SENTENCE_SLOT else offset - 8


def hash_of(data):
    value = 2166136261
    for byte in data:
        value = (value ^ byte) * 16777619 & 0xffffffff
    return value


def rows(items, width=118):
    line = '   '
    for item in items:
        if len(line) + len(item) + 2 > width:
            yield line
            line = '   '
        line += ' ' + item + ','
    yield line


def main():
    print('/* Written by tools/gen_half_life_classes.py. */\n#ifndef S32_HALF_LIFE_CLASSES_H\n#define S32_HALF_LIFE_CLASSES_H\n')
    print('#include <stdint.h>\n')
    print('struct class_layout {\n    uint32_t text_size, text_hash;\n    const struct class_table {\n'
          '        uint32_t address, entries;\n    } *tables;\n    const uint32_t *lower, *higher; /* calls to move by one entry; those to move by two are there twice */\n'
          '    unsigned table_count, lower_count, higher_count;\n    uint32_t toggles[2];\n};')
    for label, path in LIBRARIES:
        library = Library(os.path.join(sys.argv[1], path))
        lower, higher, toggles = [], [], []
        for start, (size, name, source, again) in sorted(library.functions.items()):
            if not again and source.startswith(('pm_', 'vgui', 'voice')):
                continue  # no entities there
            for address, (offset, origins) in sorted(calls_through_tables(library, start, size).items()):
                if origins & NOT_OBJECTS:
                    continue
                i = next(decoder.disasm(library.code(address, 15), address))
                if again and offset == 4 * SLOT:
                    assert i.mnemonic == 'call' and i.size == 3, hex(address)
                    toggles.append(address)
                    continue
                monster = name.startswith('__ZN12CBaseMonster') or offset >= 4 * WEAPON_SLOTS
                change = new_offset(offset, again, monster) - offset
                if change:
                    assert i.disp == offset and i.disp_offset == 2, hex(address)
                    assert i.size == 6 or offset + change < 0x80, hex(address)
                    lower += [address + 2] * (-change // 4)
                    higher += [address + 2] * (change // 4)
        text = library.text
        assert len(toggles) <= 2
        print(f'\nstatic const struct class_table {label}_tables[] = {{')
        print('\n'.join(rows([f'{{{a:#x}, {n}}}' for a, n in sorted(library.tables)])))
        for name, places in (('lower', lower), ('higher', higher)):
            print(f'}};\n\nstatic const uint32_t {label}_{name}[] = {{')
            print('\n'.join(rows([hex(p) for p in places] or ['0'])))
        toggles = ', '.join(hex(t) for t in toggles) or '0'
        print(f'}};\n\nstatic const struct class_layout half_life_{label} = {{\n    {text[2]:#x}, {hash_of(library.code(*text[1:])):#x}, '
              f'{label}_tables, {label}_lower, {label}_higher, {len(library.tables)}, {len(lower)}, {len(higher)}, {{{toggles}}},\n}};')
    print('\n#endif')



main()
