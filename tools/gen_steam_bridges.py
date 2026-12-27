#!/usr/bin/env python3
"""Generate src/bridge/steam_interfaces.h from Steamworks SDK headers.

  gen_steam_bridges.py SDK_ROOT [OUTPUT]

SDK_ROOT holds one folder per SDK release (as Proton's lsteamclient does), each with
the isteam*.h headers. Every interface version string gets its vtable: method names in
declaration order with a signature for the 32-bit to 64-bit call bridge.

Signature letters, return first:
  v void, b 8-bit or bool, h 16-bit, i 32-bit, q 64-bit or CSteamID/CGameID by value,
  f float, d double, s const char *, S returned C string, p pointer to plain data,
  I returned interface (named by the method's version argument), n callback pointer
  passed as NULL, x not bridgeable (the call reports failure with a warning),
  t const SteamParamStringArray_t *, o char ** that receives a string.
  A, M and P return controller analog action data (16 bytes), motion data (40 bytes) and
  an IP address (20 bytes) by value: the same layout on both sides, returned through a hidden pointer on i386.
  H and r are a server list request, returned and passed; D returns a server's details;
  k is the address of an array of filters; l, m (without a request), g, y and u are the
  game's objects that receive a server list, a ping, players and rules.
  Digital action data (two bools) comes back in a register, so it is h.
"""
import os
import re
import sys

FALSE_MACROS = {'_PS3', '_SERVER', 'STEAMNETWORKINGSOCKETS_STANDALONELIB', '_WIN32', 'WIN32', '_XBOX', '_XBOX_ONE'}
TRUE_MACROS = {'STEAMNETWORKINGSOCKETS_ENABLE_SDR', 'STEAMNETWORKINGSOCKETS_STEAM', 'POSIX', 'OSX', '__APPLE__'}

BASE_SIZES = {
    'char': 1, 'signed char': 1, 'unsigned char': 1, 'bool': 1, 'uint8': 1, 'int8': 1,
    'short': 2, 'unsigned short': 2, 'uint16': 2, 'int16': 2,
    'int': 4, 'unsigned int': 4, 'unsigned': 4, 'long': 4, 'unsigned long': 4, 'uint32': 4, 'int32': 4,
    'long long': 8, 'unsigned long long': 8, 'uint64': 8, 'int64': 8, 'uint64_t': 8, 'int64_t': 8,
    'uint32_t': 4, 'int32_t': 4, 'uint16_t': 2, 'int16_t': 2, 'uint8_t': 1, 'int8_t': 1,
    'float': 'f', 'double': 'd', 'size_t': 4, 'intp': 4, 'uintp': 4,
    'CSteamID': 8, 'CGameID': 8,
}
STRUCT_RETURNS = {
    'InputDigitalActionData_t': 'h', 'ControllerDigitalActionData_t': 'h',
    'InputAnalogActionData_t': 'A', 'ControllerAnalogActionData_t': 'A',
    'InputMotionData_t': 'M', 'ControllerMotionData_t': 'M', 'SteamIPAddress_t': 'P',
}
# Structs without pointers, packed to 4 bytes on the Mac in both word sizes.
PLAIN_STRUCTS = {'SteamUGCDetails_t', 'FriendGameInfo_t', 'LeaderboardEntry_t', 'P2PSessionState_t', 'SteamItemDetails_t',
                 'SteamNetworkingIPAddr', 'SteamNetworkingIdentity', 'SteamNetworkPingLocation_t', 'SteamRelayNetworkStatus_t',
                 'SteamNetAuthenticationStatus_t', 'SteamNetConnectionInfo_t'}
RESPONSES = {'ISteamMatchmakingServerListResponse': 'l', 'ISteamMatchmakingPingResponse': 'g',
             'ISteamMatchmakingPlayersResponse': 'y', 'ISteamMatchmakingRulesResponse': 'u'}
MAX_INTEGERS = 9
CALLBACK_TYPES = {'SteamAPIWarningMessageHook_t', 'SteamAPI_PostAPIResultInProcess_t',
                  'SteamAPI_CheckCallbackRegistered_t', 'SteamAPI_CheckCallbackRegistered_t'}


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def evaluate(condition):
    condition = condition.strip()
    names = re.findall(r'defined\s*\(\s*(\w+)\s*\)|defined\s+(\w+)', condition)
    if names:
        flat = [a or b for a, b in names]
        value = any(n in TRUE_MACROS for n in flat)
        if condition.startswith('!'):
            return not value
        return value
    return condition in TRUE_MACROS


def preprocess(text):
    out, stack = [], []
    for line in text.split('\n'):
        directive = re.match(r'\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)', line)
        if directive:
            kind, rest = directive.group(1), directive.group(2).strip()
            if kind == 'ifdef':
                stack.append([rest in TRUE_MACROS, rest in TRUE_MACROS])
            elif kind == 'ifndef':
                stack.append([rest not in TRUE_MACROS, rest not in TRUE_MACROS])
            elif kind == 'if':
                value = evaluate(rest)
                stack.append([value, value])
            elif kind == 'elif' and stack:
                value = not stack[-1][1] and evaluate(rest)
                stack[-1] = [value, stack[-1][1] or value]
            elif kind == 'else' and stack:
                stack[-1] = [not stack[-1][1], True]
            elif kind == 'endif' and stack:
                stack.pop()
            continue
        if all(active for active, _ in stack):
            out.append(line)
    return '\n'.join(out)


def unwrap_macros(text):
    text = re.sub(r'STEAM_PRIVATE_API\s*\(\s*(virtual[^;]*;)\s*\)', r'\1', text)
    while True:
        new = re.sub(r'\b(?:STEAM_[A-Z0-9_]+|(?:OUT_)?(?:ARRAY|BUFFER|STRING)_(?:COUNT|CALL)(?:_D)?|OUT_STRUCT|OUT_STRING|'
                     r'METHOD_DESC|DESC|IGNOREATTR|CALL_RESULT|CALL_BACK)\s*\([^()]*\)', ' ', text)
        if new == text:
            return text
        text = new


def typedefs(root):
    sizes = dict(BASE_SIZES)
    enums = set()
    pending = {}
    for sdk in os.listdir(root):
        folder = os.path.join(root, sdk)
        if not os.path.isdir(folder):
            continue
        for name in os.listdir(folder):
            if not name.endswith('.h'):
                continue
            text = strip_comments(open(os.path.join(folder, name), errors='replace').read())
            for m in re.finditer(r'\benum\s+(\w+)', text):
                enums.add(m.group(1))
            for m in re.finditer(r'\btypedef\s+([\w\s]+?)\s+(\w+)\s*;', text):
                pending[m.group(2)] = ' '.join(m.group(1).replace('const', '').split())
    for _ in range(4):
        for name, base in pending.items():
            if name not in sizes and base in sizes:
                sizes[name] = sizes[base]
            elif name not in sizes and base in enums:
                enums.add(name)
    return sizes, enums


def classify(type_text, sizes, enums, is_return):
    t = ' '.join(type_text.replace('virtual', '').split())
    pointer = t.count('*') + t.count('&')
    base = ' '.join(t.replace('*', ' ').replace('&', ' ').replace('const', ' ').split())
    base = re.sub(r'^(struct|class|enum)\s+', '', base)
    if base == 'HServerListRequest' and pointer == 0:
        return 'H' if is_return else 'r'
    if pointer == 0:
        if base in CALLBACK_TYPES:
            return 'n'
        if base == 'void':
            return 'v'
        if is_return and base in STRUCT_RETURNS:
            return STRUCT_RETURNS[base]
        if base in enums or base.startswith('E') and base[1:2].isupper() and base not in sizes:
            return 'i'
        size = sizes.get(base)
        if size == 'f' or size == 'd':
            return size
        if size == 1:
            return 'b'
        if size == 2:
            return 'h'
        if size == 4:
            return 'i'
        if size == 8:
            return 'q'
        return 'x'
    if pointer == 1 and base == 'char' and 'const' in t.split('*')[0]:
        return 'S' if is_return else 's'
    if is_return:
        return 'I' if base.startswith('ISteam') else 'D' if base == 'gameserveritem_t' else 'x'
    if pointer == 1 and base in RESPONSES:
        return RESPONSES[base]
    if pointer == 2 and base == 'MatchMakingKeyValuePair_t':
        return 'k'
    if pointer == 1 and (base in ('void', 'char') or base in sizes or base in enums or base in PLAIN_STRUCTS):
        return 'p'
    if pointer == 1 and base == 'SteamParamStringArray_t':
        return 't'
    if pointer == 2 and base == 'char' and 'const' not in t:
        return 'o'
    return 'x'


def split_params(params):
    params = params.strip()
    if not params or params == 'void':
        return []
    depth, current, out = 0, '', []
    for ch in params:
        if ch in '(<':
            depth += 1
        elif ch in ')>':
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(current)
            current = ''
        else:
            current += ch
    out.append(current)
    result = []
    for p in out:
        p = p.split('=')[0].strip()
        p = re.sub(r'\[[^\]]*\]$', '*', p)
        m = re.match(r'(.*?[\s*&])(\w+)$', p)
        if m and m.group(1).strip() and m.group(2) not in ('int', 'bool', 'float', 'double', 'char'):
            result.append(m.group(1))
        else:
            result.append(p)
    return result


def interfaces_in(path, sizes, enums):
    text = unwrap_macros(preprocess(strip_comments(open(path, errors='replace').read())))
    versions = {}
    for m in re.finditer(r'#\s*define\s+(\w+)_INTERFACE_VERSION\w*\s+"(\w+)"', text):
        versions.setdefault(m.group(1), m.group(2))
    found = {}
    for m in re.finditer(r'\bclass\s+(ISteam\w+)\s*(?::[^{]*)?\{', text):
        name = m.group(1)
        key = name[1:].upper()
        if key not in versions:
            continue
        depth, start = 1, m.end()
        end = start
        while end < len(text) and depth:
            depth += {'{': 1, '}': -1}.get(text[end], 0)
            end += 1
        body = text[start:end - 1]
        methods = []
        for decl in re.finditer(r'\bvirtual\s+([^;{}]*?)\b(\w+)\s*\(([^;{}]*)\)\s*(?:const\s*)?=\s*0\s*;|'
                                r'\bvirtual\s+(~\w+)\s*\(\s*\)', body):
            if decl.group(4):
                methods += [(decl.group(4), 'x')] * 2  # a virtual destructor takes two entries
                continue
            ret, method, params = decl.group(1), decl.group(2), decl.group(3)
            arg_types = split_params(params)
            sig = classify(ret, sizes, enums, True)
            args = [classify(a, sizes, enums, False) for a in arg_types]
            if sig == 'v':
                args = ['m' if a == 'l' else a for a in args]
            if sig == 'x' and ret.strip().endswith('*') and any('pchVersion' in a or 'Version' in a for a in params.split(',')):
                sig = 'I'
            if sig == 'I' and 's' not in args:
                sig = 'x'
            integers = [a for a in args if a not in 'fd']
            if len(integers) > MAX_INTEGERS or len(integers) == 9 and integers[7] in 'bhi' and integers[8] in 'bhi':
                sig = 'x'
            methods.append((method, sig + ''.join(args)))
        found[versions[key]] = methods
    return found


def main(argv):
    if len(argv) < 2:
        sys.exit(__doc__)
    root = argv[1]
    output = argv[2] if len(argv) > 2 else os.path.join(os.path.dirname(__file__), '..', 'src', 'bridge',
                                                         'steam_interfaces.h')
    sizes, enums = typedefs(root)
    merged = {}
    for sdk in sorted(os.listdir(root)):
        folder = os.path.join(root, sdk)
        if not os.path.isdir(folder):
            continue
        for name in sorted(os.listdir(folder)):
            if not (name.startswith('isteam') and name.endswith('.h')):
                continue
            for version, methods in interfaces_in(os.path.join(folder, name), sizes, enums).items():
                old = merged.get(version)
                if old is None or (len(methods) > len(old) and methods[:len(old)] == old):
                    merged[version] = methods
                elif methods[:len(old)] != old[:len(methods)]:
                    for k, (a, b) in enumerate(zip(old, methods)):
                        if a != b and a[0] == b[0]:
                            if 'x' in b[1] or len(b[1]) < len(a[1]):
                                continue
                            sys.stderr.write(f'{version}: {a} vs {b} in {sdk}\n')
    lines = ['/* Generated by tools/gen_steam_bridges.py from the Steamworks SDK headers. */', '']
    names = []
    for version in sorted(merged):
        ident = 'm_' + re.sub(r'\W', '_', version)
        names.append((version, ident))
        lines.append(f'static const struct method {ident}[] = {{')
        for method, sig in merged[version]:
            lines.append(f'    {{"{method}", "{sig}"}},')
        lines.append('};')
    lines.append('')
    lines.append('static const struct descriptor descriptors[] = {')
    for version, ident in names:
        lines.append(f'    {{"{version}", {ident}, sizeof({ident}) / sizeof({ident}[0])}},')
    lines.append('};')
    with open(output, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'{len(merged)} interface versions written to {output}')


if __name__ == '__main__':
    main(sys.argv)
