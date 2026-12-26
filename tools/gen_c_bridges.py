#!/usr/bin/env python3
"""Generate src/bridge/generated_c.h: call signatures for C functions the host still provides.

  gen_c_bridges.py [--i386-sdk PATH] [--output FILE] [--report]

Each framework's headers are parsed twice by clang, once for i386 (with an SDK that still
supports it, MacOSX13.3.sdk from the Command Line Tools) and once for the host, and every
exported function whose arguments and result can be converted mechanically gets a signature.
The runtime calls the host function through libffi.

Signature letters, result first. A letter may carry numbers in braces, as in F{3} or a{2,1}:
  v void   c/C 8-bit   s/S 16-bit   i/I 32-bit   l/L long   q/Q 64-bit   B bool
  f float  d double    g CGFloat    p pointer to identical data
  o CF object, borrowed            k CF object returned owned (Create/Copy rule)
  K CF object the callee consumes (CF_CONSUMED); the guest keeps its own reference
  O CF object written through a pointer, owned (CFErrorRef *)
  b CF object written through a pointer, borrowed (Get rule)
  P CGPoint  Z CGSize  R CGRect  T CGAffineTransform  N CFRange   U UnsignedWide, wide   (by value)
  J{k} returns its argument k (WideAdd returns its target)
  t const CGAffineTransform *, one transform or NULL
  e{n}/m{n} pointer to n CGFloats (a CGFloat, CGPoint, CGSize or CGRect), read / read and written back
  a{n,k}/M{n,k} array of n-CGFloat elements whose count is argument k, read / read and written back
  n CFRange *, read and written back
  h opaque host object, kept behind a guest handle: a pointer to a structure no header
    defines (AuthorizationRef, TECObjectRef, FSEventStreamRef) or ALCdevice *
  H opaque host object passed through a pointer in both directions (TECObjectRef *)
  F{i} guest function pointer; the host gets a closure that calls it with generated_callbacks[i]
  G guest function pointer passed as void * to an unregister call: the closure it was registered as
  r{i}/u{i}/j{i} pointer to a structure converted field by field with generated_structs[i]:
    copied in / copied in and back out / only copied out (Get...Context)
  Y returned C string, copied into guest memory
  A returns its last argument (CommonCrypto one-shot digests)
  w/W pointer to one unsigned/signed long (size_t *, CFIndex *), widened for the call
  @n/@d/@i{w}/@f{w} New/Dispose/Invoke...UPP: a UPP is the guest function itself, so these run
    on the guest; Invoke calls it with the w argument words that precede it

Callback signatures use the same letters for what the host passes, converted for the guest:
x is the guest's context pointer, z a C string copied to guest memory for the call, and
y{n} a pointer to n bytes copied to guest memory and back. Structure fields use the scalar
letters with x, o, h and F.

A 32-bit long on i386 that is an int on the host (SInt32, UInt32, OSStatus) is passed as i/I,
and a pointer to one is identical data. A pointer to a structure counts as identical data when
clang lays the structure out the same way for both targets and none of its fields is a pointer.
CF types come from every framework's BridgeSupport, subframeworks included, and from typedefs
that rename one. Functions are left to hand-written bridges when they take a type a
hand-written bridge already uses (the runtime may emulate it, as it does FSRef), an integer
that carries an address, or a va_list, and when they belong to families the runtime keeps to
itself: other emulated families, audio output outside the audio tap, device access, privileged
or machine-wide changes, and network lookups. C library functions keep the guest's errno.
"""
import argparse
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

FRAMEWORKS = [
    ('CoreFoundation', '#include <CoreFoundation/CoreFoundation.h>'),
    ('CoreGraphics', '#include <ApplicationServices/ApplicationServices.h>'),
    ('CoreText', '#include <CoreText/CoreText.h>'),
    ('ImageIO', '#include <ImageIO/ImageIO.h>'),
    ('CoreVideo', '#include <CoreVideo/CoreVideo.h>'),
    ('OpenAL', '#include <OpenAL/al.h>\n#include <OpenAL/alc.h>'),
    ('CommonCrypto', '#include <CommonCrypto/CommonCrypto.h>'),
    ('CoreServices', '#include <CoreServices/CoreServices.h>'),
    ('ApplicationServices', '#include <ApplicationServices/ApplicationServices.h>'),
    ('Security', '#include <Security/Security.h>'),
    ('CFNetwork', '#include <CFNetwork/CFNetwork.h>'),
    ('DVDPlayback', '#include <DVDPlayback/DVDPlayback.h>'),
    ('SystemConfiguration', '#include <SystemConfiguration/SystemConfiguration.h>'),
    ('DiskArbitration', '#include <DiskArbitration/DiskArbitration.h>'),
    ('IOSurface', '#include <IOSurface/IOSurface.h>'),
    ('ForceFeedback', '#include <ForceFeedback/ForceFeedback.h>'),
    ('CoreMIDI', '#include <CoreMIDI/CoreMIDI.h>'),
    ('IOKit', '#include <IOKit/IOKitLib.h>\n#include <IOKit/hid/IOHIDLib.h>\n#include <IOKit/pwr_mgt/IOPMLib.h>'),
    ('OpenGL', '#include <OpenGL/OpenGL.h>'),
    ('AGL', '#include <AGL/agl.h>'),
    ('CoreAudio', '#include <CoreAudio/CoreAudio.h>'),
    ('AudioToolbox', '#include <AudioToolbox/AudioToolbox.h>'),
    ('AudioUnit', '#include <AudioUnit/AudioUnit.h>'),
    ('libSystem', ''.join(f'#include <{h}>\n' for h in (
        'stdlib.h', 'stdio.h', 'string.h', 'strings.h', 'wchar.h', 'wctype.h', 'ctype.h', 'locale.h', 'time.h',
        'math.h', 'unistd.h', 'fcntl.h', 'dirent.h', 'sys/stat.h', 'sys/socket.h', 'sys/time.h', 'sys/resource.h',
        'sys/utsname.h', 'sys/uio.h', 'sys/select.h', 'sys/xattr.h', 'sys/file.h', 'sys/mount.h', 'poll.h',
        'netdb.h', 'netinet/in.h', 'arpa/inet.h', 'ifaddrs.h', 'pwd.h', 'grp.h', 'fnmatch.h', 'glob.h', 'libgen.h',
        'err.h', 'syslog.h', 'termios.h', 'uuid/uuid.h', 'notify.h', 'copyfile.h', 'semaphore.h', 'fts.h',
        'mach/mach.h', 'mach/mach_time.h', 'iconv.h', 'langinfo.h', 'regex.h', 'search.h', 'utime.h'))),
]
LIBSYSTEM_BLOCKED = re.compile(r'^(pthread_|sig|dl|task_|thread_|vm_|mach_vm_|exc|setjmp|longjmp|_longjmp|_setjmp|fork|'
                               r'vfork|exec|posix_spawn|exit|_exit|_Exit|abort|atexit|raise|alarm|ualarm|setitimer|'
                               r'mmap|munmap|mprotect|madvise|mlock|munlock|msync|minherit|mincore|brk|sbrk|malloc|'
                               r'free|realloc|valloc|reallocf|OSAtomic|OSSpinLock|OSMemoryBarrier|dispatch_|objc_|'
                               r'ptrace|syscall|_|daemon$|profil$|add_profil$|getprogname$|setprogname$|getchar_unlocked$|'
                               r'getwchar$|putwchar$|herror$|insque$|remque$|os_release$|os_retain$|err_set_file$|getmode$|'
                               r'f?fsctl$|auditon$|nfssvc$|f?mount$|(get|set)attrlist|getattrlistbulk$|searchfs$)')
ADDRESS_TYPES = {'uintptr_t', 'intptr_t', 'vm_address_t', 'vm_offset_t', 'mach_vm_address_t', 'mach_vm_offset_t',
                 'pointer_t', 'vm_map_address_t', 'vm_map_offset_t', 'mach_vm_size_t', 'vm_size_t', 'va_list',
                 '__darwin_va_list', '__builtin_va_list', '__va_list_tag'}
BASIC = set('''UInt8 SInt8 UInt16 SInt16 UInt32 SInt32 UInt64 SInt64 Boolean OSStatus OSErr Byte SignedByte Fixed Fract
UniChar UniCharCount ItemCount ByteCount ByteOffset OptionBits OSType FourCharCode Size Float32 Float64 Duration
UTF8Char UTF16Char UTF32Char UnicodeScalarValue UniCharArrayOffset StringPtr ConstStringPtr ConstStr255Param Str255
Ptr LangCode RegionCode ScriptCode TextEncoding ResType uint8_t uint16_t uint32_t uint64_t int8_t int16_t int32_t
int64_t size_t ssize_t off_t pid_t uid_t gid_t mode_t time_t useconds_t socklen_t wchar_t wint_t u_int u_char u_short
u_long u_int8_t u_int16_t u_int32_t u_int64_t CFIndex CFOptionFlags CFHashCode CFTypeID CFStringEncoding
CFTimeInterval CFAbsoluteTime CGFloat NSInteger NSUInteger GLenum GLint GLuint GLsizei GLfloat GLboolean GLbitfield
GLdouble GLclampf GLclampd GLubyte GLshort GLushort GLbyte GLchar GLvoid mach_port_t kern_return_t natural_t integer_t
boolean_t dev_t ino_t nlink_t IOReturn CGError CGPoint CGSize CGRect CGAffineTransform CFRange UniCharPtr
ConstUniCharPtr ConstStringPtr Str63 Str31 Str27 Str32 Str15 ConstStr63Param ConstStr31Param ConstStr32Param
ConstStr27Param ConstStr15Param ConstCStringPtr CStringPtr UnsignedFixed ShortFixed Float80 Float96 AbsoluteTime
Nanoseconds FILE SRefCon URefCon LogicalAddress ComponentResult CFSocketError CFLocaleIdentifier mach_port_name_t
mach_msg_type_number_t ipc_space_t host_t mach_port_right_t mach_port_type_t mach_port_delta_t'''.split())
REFNUM_PARAMS = re.compile(r'(?i)(refnum|^resfile|^dirid$|^pardirid$|^parid$|^vrefnum)')
MANAGER_BLOCKED = re.compile(r'^LM(Get|Set)')
EMULATED_DISPLAY = re.compile(r'^(CGDisplaySetDisplayMode|CGConfigureDisplay|CGBeginDisplayConfiguration|'
                              r'CGCompleteDisplayConfiguration|CGCancelDisplayConfiguration|'
                              r'CGRestorePermanentDisplayConfiguration|CGDisplaySetStereoOperation|'
                              r'CGSetDisplayTransferByByteTable)')
OTHER_EMULATION = re.compile(r'^(AE|ATS|AX|HIShape|HIMutableShape|Pasteboard|OSA)')
UPP_OTHER = re.compile(r'^(ATS|AX|HIShape|Pasteboard|OSA)')
AUDIO_OUTPUT = re.compile(r'^(AudioQueue|DVD)')
DEVICE_ACCESS = re.compile(r'^(IOHID|FF|IOServiceOpen|IOConnect|IOServiceRequestProbe$|IOServiceAuthorize$|IOPMFindPowerManagement$|'
                           r'MIDIBluetoothDriver)')
NETWORK = re.compile(r'^(CFStreamCreatePairWithSocketTo|CFStreamCreatePairWithPeerSocketSignature$|'
                     r'CFSocket(Register|Unregister|CopyRegistered)|FSMountServerVolume|SCNetworkCheckReachabilityByName$|'
                     r'SCNetworkReachabilityCreateWithName$|SCNetworkConnection(Start|Stop)$|WSMethodInvocationInvoke$)')
PRIVILEGED = re.compile(r'^(IOPMSleepSystem|IOPMSetAggressiveness|IOPMSchedulePowerEvent|IOPMCancelScheduledPowerEvent|'
                        r'IOCatalogue|IORegistryEntrySetCFPropert|SCPreferences(Commit|Apply)Changes|SCPreferencesLock|'
                        r'SCPreferencesUnlock|SCPreferencesSet(ComputerName|LocalHostName)|SCNetworkInterfaceRefreshConfiguration|'
                        r'CSIdentityCommit|SCDynamicStore(SetValue|'
                        r'SetMultiple|AddValue|RemoveValue|NotifyValue)|SCNetworkInterface(SetMTU|SetMediaOptions|'
                        r'ForceConfigurationRefresh)|AuthorizationRight(Set|Remove)|AuthorizationExecuteWithPrivileges|'
                        r'SecKeychainSetDomain|SecTrustSettings(Set|Remove|Import)|SecIdentitySetSystemIdentity|'
                        r'MIDIRestart|MIDISetSerialPortOwner|MIDISetup(Install|Add|Remove))')
ORIGINAL = {'CoreFoundation', 'CoreGraphics', 'CoreText', 'ImageIO', 'CoreVideo', 'OpenAL', 'CommonCrypto', 'CoreServices',
            'ApplicationServices', 'Security', 'CFNetwork', 'DVDPlayback', 'libSystem'}
HOST_UI = re.compile(r'^(CFUserNotification|CFNetDiagnosticDiagnoseProblemInteractively$|ICEditPreferences$)')
NEW_RULES = [(HOST_UI, 'shows host UI'), (OTHER_EMULATION, 'emulated by the runtime'), (AUDIO_OUTPUT, 'audio output outside the audio tap'),
             (DEVICE_ACCESS, 'opens a device'), (PRIVILEGED, 'privileged or machine-wide'),
             (NETWORK, 'reaches the network')]
STATELESS = {'numtostring', 'HIShapeGetTypeID'}
STATELESS_HEADERS = ('/Math64.h',)
PASSTHROUGH_HEADERS = ('/IOKitLib.h', '/IOPMLib.h', '/DriverServices.h', '/Math64.h', '/FixMath.h', '/DriverSynchronization.h', '/TextCommon.h',
                       '/MacLocales.h', '/UnicodeUtilities.h')
STRICT = {'CoreServices', 'ApplicationServices', 'Security', 'CFNetwork', 'DVDPlayback', 'libSystem', 'SystemConfiguration',
          'DiskArbitration', 'IOSurface', 'ForceFeedback', 'CoreMIDI', 'IOKit', 'OpenGL', 'AGL', 'CoreAudio', 'AudioToolbox',
          'AudioUnit'}
TRANSPARENT = {'io_object_t', 'io_service_t', 'io_iterator_t', 'io_registry_entry_t', 'io_connect_t', 'IOOptionBits',
               'IOByteCount', 'IOItemCount', 'IONotificationPortRef', 'mach_timespec_t', 'MIDIEndpointRef',
               'MIDIPacketList', 'AudioStreamBasicDescription', 'AudioTimeStamp', 'AudioStreamPacketDescription',
               'AudioClassDescription', 'AudioComponentDescription'}
ARRAY_NAMES = re.compile(r'(?i)(array|list|buffer|ies|[^s]s)$')
ONE_LONG = re.compile(r'(?i)(len|length|size|count|cnt|used|moved|written|read|index|value|result|state|status|number|'
                      r'offset|position)$')
OUT_NAMES = re.compile(r'^(out|return|result)|Out$|^(str|string|url|item|value|name|data|dict|array)$')
COUNTED = re.compile(r'(?i)^(num|number|count|actual|total)(?!.*(array|list|buffer)$)')
SINGLE_LONG = re.compile(r'(?i)(len|length|lenp|size|count|used|moved|written|read|index|value|result)$|^(out|actual|num)')
C_WORDS = {'const', 'struct', 'union', 'enum', 'unsigned', 'signed', 'char', 'short', 'int', 'long', 'float', 'double',
           'void', 'volatile', '_Bool', 'bool', '_Nullable', '_Nonnull', '_Null_unspecified', 'restrict', '__restrict',
           '__strong', '__unsafe_unretained', '__kindof', 'id', 'SEL', 'Class'}
CONSTANT_NAMES = re.compile(r'(Flags|Options|Mask|Bitmap|Type|Kind|Mode|Format|Attributes|Selector|Style|Level)$')
BROAD = '''#include <Carbon/Carbon.h>
#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreAudio/CoreAudio.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDLib.h>
#include <OpenGL/OpenGL.h>
#include <AGL/agl.h>
#include <CoreVideo/CoreVideo.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <pthread.h>
#include <dlfcn.h>
#include <signal.h>
'''
SOURCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'bridge')
OPAQUE = {'struct ALCdevice_struct', 'struct ALCcontext_struct', 'struct _CCCryptor', 'struct _CCHmacContext'}
PLAIN_STRUCTS = {'struct CC_MD2state_st', 'struct CC_MD4state_st', 'struct CC_MD5state_st', 'struct CC_SHA1state_st',
                 'struct CC_SHA256state_st', 'struct CC_SHA512state_st', 'CCHmacContext'}
DIGESTS = re.compile(r'^CC_(MD2|MD4|MD5|SHA1|SHA224|SHA256|SHA384|SHA512)$')
HEADER_ROOTS = ('CoreFoundation.framework', 'CoreGraphics.framework', 'CoreText.framework', 'ImageIO.framework')

INTEGERS = {
    'char': 'c', 'signed char': 'c', 'unsigned char': 'C', '_Bool': 'B', 'bool': 'B',
    'short': 's', 'unsigned short': 'S', 'int': 'i', 'unsigned int': 'I',
    'long': 'l', 'unsigned long': 'L', 'long long': 'q', 'unsigned long long': 'Q',
}
STRUCTS = {
    'struct CGPoint': 'P', 'struct CGSize': 'Z', 'struct CGRect': 'R', 'struct CGAffineTransform': 'T',
    'CFRange': 'N', 'struct CFRange': 'N',
}
RECORD = re.compile(r"RecordDecl 0x[0-9a-f]+ (?:prev 0x[0-9a-f]+ )?<(?:[^<>]|<[^<>]*>)*> \S+(?: (?:used|referenced|implicit|imported))* (?:struct|union) (\w+)( definition)?$")
COMPLETE = set()
FRAMEWORK_TYPES = set()
OWNED = set()
DECL = re.compile(r"(\w+Decl) 0x[0-9a-f]+ (?:prev 0x[0-9a-f]+ )?<(?:[^<>]|<[^<>]*>)*> (?:col:\d+|line:\d+:\d+|(/[^:<>]+?):\d+:\d+)(?: (?:used|referenced|implicit|imported))*(?: (\w+))? '([^']*)'(?::'([^']*)')?(.*)")


def ast(target, sdk, include):
    source = include + '\n'
    command = ['xcrun', 'clang', '-target', target, '-isysroot', sdk, '-fsyntax-only', '-x', 'c', '-',
               '-Xclang', '-ast-dump']
    result = subprocess.run(command, input=source, capture_output=True, text=True)
    if result.returncode:
        sys.exit(f'clang failed for {target}: {result.stderr[:2000]}')
    return result.stdout


def parse(dump):
    functions, enums, typedefs = {}, {}, {}
    current, depth, header = None, 0, ''
    for line in dump.split('\n'):
        body = line.lstrip('|`- ')
        level = len(line) - len(body)
        if current is not None and level == depth + 2 and body.startswith('AsmLabelAttr '):
            label = re.search(r'"(_[^"]+)"$', body)
            if label:
                current['label'] = label.group(1)
        if current is not None and level == depth + 2 and body.startswith('CFReturns'):
            current['owned'] = body.startswith('CFReturnsRetainedAttr')
        if current is not None and level == depth + 4 and body.startswith('CFConsumedAttr') and current['params']:
            current['consumed'].add(len(current['params']) - 1)
        path = re.search(r'<(/[^:>]+\.h):', line)
        if path:
            header = path.group(1)
        m = DECL.match(body)
        if current is not None and level <= depth:
            current = None
        if not m:
            record = RECORD.match(body)
            if record and record.group(2):
                COMPLETE.add(record.group(1))
            continue
        kind, own, name, sugared, desugared, rest = m.groups()
        if name is None and kind != 'ParmVarDecl':
            continue
        if own:
            header = own
        if kind == 'FunctionDecl' and level <= 2:
            current = None
            if 'inline' in rest or 'static' in rest:
                continue
            framework = re.search(r'([A-Za-z]+)\.framework/', header)
            framework = framework.group(1) if framework else 'CommonCrypto' if '/CommonCrypto/' in header else None
            current = {'name': name, 'type': desugared or sugared, 'sugared': sugared, 'params': [], 'consumed': set(),
                       'framework': framework + '.framework' if framework else None, 'header': header}
            depth = level
            functions[name] = current
        elif kind == 'ParmVarDecl' and current is not None and level == depth + 2:
            current['params'].append((sugared, desugared or sugared, name))
        elif kind == 'EnumDecl':
            enums[name] = desugared or sugared
        elif kind == 'TypedefDecl':
            typedefs[name] = desugared or sugared
            PARENTS.setdefault(name, set()).add(strip(sugared))
            if '.framework/' in header:
                FRAMEWORK_TYPES.add(name)
    return functions, enums, typedefs


def resolve(t, typedefs):
    t = strip(t)
    if t.endswith('*') and '(' not in t:
        return strip(resolve(t[:-1], typedefs) + ' *')
    for _ in range(8):
        qualifiers = ' '.join(w for w in t.split() if w == 'const')
        core = ' '.join(w for w in t.split() if w != 'const')
        if core in typedefs:
            t = strip((qualifiers + ' ' + typedefs[core]).strip())
            continue
        break
    return t


PARENTS = {}


def chain(t):
    seen, todo = set(), list(type_names(t))
    while todo:
        n = todo.pop()
        if n not in seen:
            seen.add(n)
            for parent in PARENTS.get(n, ()):
                todo.extend(type_names(parent))
    return seen


def declared_arity(function_type):
    start = function_type.find('(')
    while start >= 0 and function_type[start + 1:start + 2] in ('*', '^'):
        start = function_type.find('(', function_type.find(')', start) + 1)
    if start < 0:
        return None
    depth, parts, current = 0, [], ''
    for ch in function_type[start + 1:]:
        if ch == '(':
            depth += 1
        elif ch == ')':
            if depth == 0:
                break
            depth -= 1
        if ch == ',' and depth == 0:
            parts.append(current)
            current = ''
        else:
            current += ch
    parts.append(current)
    parts = [p.strip() for p in parts]
    return 0 if parts in ([''], ['void']) else len(parts)


def owner(function):
    if function.get('framework'):
        return function['framework'].replace('.framework', '')
    header = function.get('header', '')
    return 'libSystem' if '/usr/include/' in header and '/CommonCrypto/' not in header else None


def type_names(text):
    text = re.sub(r'__attribute__\s*\(\((?:[^()]|\([^()]*\))*\)\)', '', text)
    return {w for w in re.findall(r'[A-Za-z_]\w*', text)
            if w not in C_WORDS and w != 'noescape' and not re.fullmatch(r'[A-Z][A-Z0-9_]+', w)}


def handwritten_names():
    names = set()
    for file in os.listdir(SOURCE):
        if file.endswith(('.c', '.m')) and file != 'generated.c':
            text = open(os.path.join(SOURCE, file), errors='replace').read()
            names.update(re.findall(r'\bB[A-Z]*\("_([A-Za-z0-9_$]+)"', text))
            for macro in re.findall(r'#define (\w+)\(\w+\)\s+B[A-Z]*\("_" #', text):
                names.update(re.findall(rf'\b{macro}\((\w+)\)', text))
    overlay = os.path.join(SOURCE, '..', '..', 'build', 'runtime', 'i386', 'libs32.dylib')
    if os.path.exists(overlay):
        listing = subprocess.run(['nm', '-gU', '-arch', 'i386', overlay], capture_output=True, text=True).stdout
        names.update(line.split()[2][1:] for line in listing.splitlines() if len(line.split()) == 3)
    return names


def owned_types(functions, enums, typedefs, handwritten, cftypes, transparent=()):
    owned = set()
    for name in {n.split('$', 1)[0] for n in handwritten}:
        f = functions.get(name)
        if f:
            owned |= type_names(f['sugared'])
    def constant(t):
        return bool(CONSTANT_NAMES.search(t)) or resolve(t, typedefs).replace('const ', '').startswith('enum ')
    return {t for t in owned if t not in BASIC and t not in cftypes and t not in transparent and not constant(t)}


def layouts(target, sdk, include, names):
    probe = include + '\n' + ''.join(f'char s32_probe_{k}[sizeof({n})];\n' for k, n in enumerate(names))
    command = ['xcrun', 'clang', '-target', target, '-isysroot', sdk, '-fsyntax-only', '-x', 'c', '-',
               '-Xclang', '-fdump-record-layouts', '-Wno-everything']
    out = subprocess.run(command, input=probe, capture_output=True, text=True).stdout
    result = {}
    for block in out.split('*** Dumping AST Record Layout')[1:]:
        lines = [l for l in block.strip('\n').split('\n') if '|' in l]
        if not lines:
            continue
        head = lines[0].split('|', 1)[1].strip()
        fields = [(l.split('|', 1)[0].strip(), l.split('|', 1)[1].strip()) for l in lines[1:]]
        result.setdefault(head, fields)
    return result


def record_layouts(target, sdk, include, names):
    probe = include + '\n' + ''.join(f'char s32_probe_{k}[sizeof({n})];\n' for k, n in enumerate(names))
    command = ['xcrun', 'clang', '-target', target, '-isysroot', sdk, '-fsyntax-only', '-x', 'c', '-',
               '-Xclang', '-fdump-record-layouts', '-Wno-everything']
    out = subprocess.run(command, input=probe, capture_output=True, text=True).stdout
    result = {}
    for block in out.split('*** Dumping AST Record Layout')[1:]:
        lines = [l for l in block.strip('\n').split('\n') if '|' in l]
        if len(lines) < 2:
            continue
        head = lines[0].split('|', 1)[1].strip()
        size = re.search(r'sizeof=(\d+)', block)
        rows = []
        for l in lines[1:]:
            offset, text = l.split('|', 1)
            if text.strip().startswith('['):
                continue
            rows.append((offset.strip(), len(text) - len(text.lstrip()), text.strip()))
        fields, ok = [], True
        for k, (offset, depth, text) in enumerate(rows):
            deeper = k + 1 < len(rows) and rows[k + 1][1] > depth
            if text.startswith('union') or ':' in offset or not offset.isdigit():
                ok = False
            if not deeper:
                fields.append((offset, text))
        if ok and size and head not in result:
            result[head] = {'size': int(size.group(1)), 'fields': fields}
    return result


def identical_structs(names, sdk386, sdkhost, include, relaxed=False):
    names = sorted(names)
    if not names:
        return set()
    a = layouts('i386-apple-macos10.13', sdk386, include, names)
    b = layouts('arm64-apple-macos11', sdkhost, include, names)
    plain = set()
    for n in names:
        la, lb = a.get(n), b.get(n)
        if not la or not lb or len(la) != len(lb):
            continue
        if any(x[0] != y[0] for x, y in zip(la, lb)):
            continue
        sizes = [re.search(r'sizeof=(\d+)', t) for _, t in la + lb if t.startswith('[sizeof')]
        if relaxed and len({m.group(1) for m in sizes if m}) > 1:
            continue
        texts = [re.sub(r'::\((unnamed|anonymous) at [^)]*\)', '', t) if relaxed else t for _, t in la + lb]
        if any('*' in t or '(' in t or re.search(r'\blong\b', t) and 'long long' not in t for t in texts):
            continue
        plain.add(n)
    return plain


def strip(t):
    t = re.sub(r'\b(_Nullable|_Nonnull|_Null_unspecified|__strong|__unsafe_unretained|restrict|__restrict)\b', '', t)
    return ' '.join(t.split())


def scalar(desugared, enums):
    t = strip(desugared).replace('const ', '').replace('volatile ', '').strip()
    if t in INTEGERS:
        return INTEGERS[t]
    if t.startswith('enum '):
        base = enums.get(t[5:])
        return INTEGERS.get(strip(base), 'I') if base else 'I'
    if t == 'float':
        return 'f'
    if t == 'double':
        return 'd'
    return None


RAW_NAMES = re.compile(r'(?i)(bytes|buffer|buf$|data$|^data|dest|destination|src|source|info$|context|refcon|userdata|'
                       r'pixels|baseaddress|memory|storage|chars|characters|string$)')


def opaque_handle(sugared):
    name = strip(sugared).replace('const ', '').strip()
    return re.fullmatch(r'\w+', name) and name in FRAMEWORK_TYPES and name not in OWNED


def opaque_pointer(t):
    t = strip(t).replace('const ', '').strip()
    if not t.endswith('*') or '(' in t:
        return False
    inner = t[:-1].strip()
    return inner.startswith('struct ') and '*' not in inner and inner[7:] not in COMPLETE


def cf_name(s, cftypes):
    base = strip(s).replace('const ', '').strip()
    for word in ('CF_RETURNS_RETAINED', 'CF_RETURNS_NOT_RETAINED', 'CF_CONSUMED'):
        base = base.replace(word, '').strip()
    for _ in range(8):
        if base in cftypes:
            return base
        parents = [p for p in PARENTS.get(base, ()) if re.fullmatch(r'\w+', p)]
        if len(parents) != 1:
            return None
        base = parents[0]
    return None


ENV = {}
CALLBACKS = []
STRUCT_DESCS = []
CONTEXT_NAMES = re.compile(r'(?i)(context|refcon|info|userdata|clientdata|userinfo|cookie|parameter|param)$')
COUNT_NAMES = re.compile(r'(?i)^(count|num\w*|\w*count|n\w+s|length)$')
CG_FLOATS = {'CGFloat': 1, 'struct CGPoint': 2, 'struct CGSize': 2, 'struct CGRect': 4, 'CGPDFReal': 1}
CF_COLLECTIONS = {'CFArrayRef', 'CFMutableArrayRef', 'CFDictionaryRef', 'CFMutableDictionaryRef', 'CFSetRef',
                  'CFMutableSetRef', 'CFPropertyListRef', 'CFDataRef', 'CFMutableDataRef'}


def split_params(text):
    depth, parts, current = 0, [], ''
    for ch in text:
        if ch in '([':
            depth += 1
        elif ch in ')]':
            depth -= 1
        if ch == ',' and depth == 0:
            parts.append(current.strip())
            current = ''
        else:
            current += ch
    if current.strip():
        parts.append(current.strip())
    return [] if parts in ([], ['void']) else parts


def function_pointer(t):
    m = re.match(r'^(.*?)\(\*\s*(?:_Nullable|_Nonnull|_Null_unspecified)?\s*\)\s*\((.*)\)$', strip(t))
    return (m.group(1).strip(), split_params(m.group(2))) if m else None


def register(table, item):
    if item not in table:
        table.append(item)
    return table.index(item)


def carries_address(t):
    todo, seen = re.findall(r'[A-Za-z_]\w*', strip(t)), set()
    while todo:
        n = todo.pop()
        if n in ADDRESS_TYPES:
            return True
        if n not in seen:
            seen.add(n)
            for parent in PARENTS.get(n, ()):
                todo.extend(re.findall(r'[A-Za-z_]\w*', parent))
    return False


def widen(a, b):
    if a == b:
        return a
    if (a, b) == ('f', 'd'):
        return 'g'
    if (a, b) in (('l', 'i'), ('L', 'I')):
        return b
    if (a, b) in (('i', 'l'), ('i', 'q')):
        return 'l'
    if (a, b) in (('I', 'L'), ('I', 'Q')):
        return 'L'
    return None


def callback_letter(sugared, is_result, voids):
    s = strip(sugared)
    if s.startswith('CF_RETURNS_') or carries_address(s):
        return None
    d386, dhost = strip(resolve(s, ENV['t386'])), strip(resolve(s, ENV['thost']))
    if type_names(d386) & ADDRESS_TYPES:
        return None
    if cf_name(s, ENV['cftypes']):
        return 'o'
    a, b = scalar(d386, ENV['e386']), scalar(dhost, ENV['ehost'])
    if a and b:
        return widen(a, b)
    if d386 == 'void' and dhost == 'void':
        return 'v' if is_result else None
    if opaque_pointer(d386) and d386 == dhost and opaque_handle(s):
        return 'h'
    if d386 in ('void *', 'const void *') and dhost == d386:
        return 'x' if voids == 1 else None
    if is_result:
        return None
    if d386 == 'const char *' and dhost == d386:
        return 'z'
    if d386.endswith('*') and dhost.endswith('*') and 'const' not in d386:
        sa, sb = scalar(d386[:-1], ENV['e386']), scalar(dhost[:-1], ENV['ehost'])
        sizes = {'c': 1, 'C': 1, 'B': 1, 's': 2, 'S': 2, 'i': 4, 'I': 4, 'f': 4, 'q': 8, 'Q': 8, 'd': 8}
        if sa and (sa == sb or (sa, sb) in (('l', 'i'), ('L', 'I'))) and sizes.get(sb):
            return f'y{{{sizes[sb]}}}'
    return None


def emulated(t):
    names = type_names(t) & OWNED
    return bool(names) and (not scalar(strip(resolve(strip(t), ENV['t386'])), ENV['e386'])
                            or any(re.search(r'(?i)refnum|ID$', n) for n in names))


def callback_sig(fp):
    voids = sum(1 for p in fp[1] if strip(resolve(strip(p), ENV['thost'])) in ('void *', 'const void *')
                and not cf_name(p, ENV['cftypes']))
    letters = [callback_letter(fp[0], True, voids)] + [callback_letter(p, False, voids) for p in fp[1]]
    if any(x is None for x in letters) or any(emulated(p) for p in [fp[0]] + fp[1]):
        return None
    return f'F{{{register(CALLBACKS, "".join(letters))}}}'


def callback(sugared):
    fp = function_pointer(resolve(strip(sugared), ENV['thost']))
    fp386 = function_pointer(resolve(strip(sugared), ENV['t386']))
    if not fp or not fp386 or len(fp[1]) != len(fp386[1]) or '(^' in sugared:
        return None
    return callback_sig(fp)


def field_letter(text, declared):
    s = strip(text)
    if '[' in s or 'union ' in s or '(unnamed' in s or carries_address(s) or type_names(s) & OWNED:
        return None
    if function_pointer(resolve(s, ENV['thost'])):
        return callback_sig(function_pointer(resolve(s, ENV['thost'])))
    d386, dhost = strip(resolve(s, ENV['t386'])), strip(resolve(s, ENV['thost']))
    if cf_name(s, ENV['cftypes']):
        return 'o'
    a, b = scalar(d386, ENV['e386']), scalar(dhost, ENV['ehost'])
    if a and b:
        return widen(a, b)
    if d386 in ('void *', 'const void *') and dhost == d386 and CONTEXT_NAMES.search(declared):
        return 'x'
    return None


def record(name):
    if not ENV.get('layout386') or name not in ENV['layout386'] or name not in ENV['layouthost']:
        return None
    a, b = ENV['layout386'][name], ENV['layouthost'][name]
    fields = []
    for (o386, t386), (ohost, thost) in zip(a['fields'], b['fields']):
        if t386 != thost:
            return None
        parts = t386.rsplit(' ', 1)
        if len(parts) != 2:
            return None
        letter = field_letter(parts[0], parts[1])
        if not letter:
            return None
        fields.append((letter, int(o386), int(ohost)))
    if len(a['fields']) != len(b['fields']) or not fields:
        return None
    return register(STRUCT_DESCS, (a['size'], b['size'], tuple(fields)))


def cg_floats(p386, phost):
    base, other = p386.replace('const ', '').strip(), phost.replace('const ', '').strip()
    if (base, other) == ('float', 'double'):
        return 1
    return CG_FLOATS.get(base) if base == other else None


def pointer_letter(s, p386, phost, param):
    floats = cg_floats(p386, phost)
    count = ENV.get('count_for', {}).get(param)
    mutable = 'const' not in p386
    if floats:
        if count is not None:
            return f'{"M" if mutable else "a"}{{{floats},{count}}}'
        if ARRAY_NAMES.search(param or '') or re.search(r'(?i)(points|rects|lengths|positions|advances|bboxes)$', param or ''):
            return None
        return f'{"m" if mutable else "e"}{{{floats}}}'
    base = p386.replace('const ', '').strip()
    if base in ('CFRange', 'struct CFRange') and base == phost.replace('const ', '').strip():
        return 'n' if count is None and not ARRAY_NAMES.search(param or '') else None
    return None


def record_letter(p386, phost, param):
    base = p386.replace('const ', '').strip()
    if (base in ENV.get('layout386', {}) and base == phost.replace('const ', '').strip()
            and ENV.get('count_for', {}).get(param) is None and not ARRAY_NAMES.search(param or '')):
        index = record(base)
        if index is not None:
            if 'const' in p386:
                return f'r{{{index}}}'
            out = re.search(r'Get\w*Context$', ENV.get('name', ''))
            return f'{"j" if out else "u"}{{{index}}}'
    return None


def counts(params, typedefs):
    found = {}
    names = [pn or '' for _, _, pn in params]
    for k, (hs, hd, pn) in enumerate(params):
        if not strip(resolve(hd, typedefs)).endswith('*'):
            continue
        for j in (k + 1, k - 1, k + 2):
            if 0 <= j < len(params) and COUNT_NAMES.match(names[j]) and scalar(resolve(params[j][1], typedefs), {}):
                found[pn] = j
                break
    return found


def upp_signature(name, result, params, typedefs):
    m = re.fullmatch(r'(New|Dispose|Invoke)\w+UPP', name)
    if not m or not params or not function_pointer(resolve(strip(params[-1][1]), typedefs)):
        return None
    kind = m.group(1)
    ret = strip(resolve(result, typedefs))
    if kind == 'New':
        return '@n' if len(params) == 1 and function_pointer(ret) else None
    if kind == 'Dispose':
        return '@d' if len(params) == 1 and ret == 'void' else None
    words = 0
    for _, gd, _ in params[:-1]:
        t = strip(resolve(gd, typedefs))
        code = scalar(t, {}) if not t.startswith('enum ') else 'I'
        if t.endswith('*') or function_pointer(t):
            words += 1
        elif code:
            words += 2 if code in 'qQd' else 1
        else:
            return None
    code = scalar(ret, {}) if not ret.startswith('enum ') else 'I'
    if code in ('f', 'd'):
        return f'@f{{{words}}}'
    if ret == 'void' or ret.endswith('*') or code:
        return f'@i{{{words}}}'
    return None


def classify(sugared, d386, dhost, enums386, enumshost, cftypes, is_return, name, param='', plain=(), raw_void=False,
             extended=False):
    s = strip(sugared)
    if chain(s) & ADDRESS_TYPES or type_names(d386) & ADDRESS_TYPES or extended and carries_address(s):
        return None
    base = s.replace('const ', '').strip()
    if base in cftypes or base.rstrip('*').strip() in cftypes and '*' not in base or extended and cf_name(s, cftypes):
        if is_return:
            return 'k' if ('Create' in name or 'Copy' in name) else 'o'
        return 'o'
    a, b = scalar(d386, enums386), scalar(dhost, enumshost)
    if a and b:
        if a == b:
            return a
        if (a, b) == ('f', 'd'):
            return 'g'
        if (a, b) in (('i', 'l'), ('i', 'q')):
            return 'l'
        if (a, b) in (('I', 'L'), ('I', 'Q')):
            return 'L'
        if extended and (a, b) in (('l', 'i'), ('L', 'I')):
            return b
        return None
    t386, thost = strip(d386), strip(dhost)
    if t386 == 'void' and thost == 'void':
        return 'v'
    st = t386.replace('const ', '')
    if st in STRUCTS and STRUCTS[st] == STRUCTS.get(thost.replace('const ', '')):
        return STRUCTS[st]
    if extended and st in ('struct UnsignedWide', 'struct wide') and st == thost.replace('const ', ''):
        return 'U'
    if t386.endswith('*') and thost.endswith('*') and t386[:-1].strip().replace('const ', '') in OPAQUE:
        return 'h'
    if extended and opaque_pointer(t386) and opaque_pointer(thost) and t386 == thost and opaque_handle(s):
        return 'h'
    if is_return:
        if t386 in ('const char *', 'const unsigned char *') and thost == t386 and not (extended and 'unsigned' in t386):
            return 'Y'
        if extended and function_pointer(t386) and function_pointer(thost):
            return callback(s)
        return None
    if extended and function_pointer(t386) and function_pointer(thost):
        return callback(s)
    if t386.endswith('*') and thost.endswith('*'):
        inner = strip(s[:-1])
        if extended and cf_name(inner, cftypes):
            if inner.startswith('const '):
                return None
            if 'CF_RETURNS_NOT_RETAINED' in inner:
                return 'b'
            if 'CF_RETURNS_RETAINED' in inner:
                return 'O'
            inner = cf_name(inner, cftypes)
            if (inner not in CF_COLLECTIONS and not re.search(r'(?i)err', param or '')
                    and (ARRAY_NAMES.search(param or '') or re.search(r'(?i)children', param or '')
                         or ENV.get('count_for', {}).get(param) is not None)):
                return None
            if not re.search(r'(?i)err', param or '') and not ('Copy' in name or 'Create' in name):
                return 'b' if OUT_NAMES.search(param or '') and not re.search(r'Release|Dispose|Free', name) else None
        if inner in cftypes:
            if re.search(r'(?i)err', param or ''):
                return 'O'
            if ('Copy' in name or 'Create' in name) and not re.search(r'(?i)text$', param or ''):
                return 'O'
            return None
        if inner.endswith('*'):
            ref = inner[:-1].strip().replace('const ', '').strip()
            if ref in cftypes:
                return 'O'
            return None
        p386, phost = t386[:-1].strip(), thost[:-1].strip()
        if '(' in p386:
            return None
        if p386 == 'const struct CGAffineTransform' and phost == p386:
            return 't'
        if extended:
            special = pointer_letter(s, p386, phost, param)
            if special:
                return special
        if p386.endswith('*') and p386 == phost and p386[:-1].strip() in OPAQUE:
            return 'H'
        if (extended and p386 == phost and not p386.replace(' ', '').endswith('*const') and opaque_pointer(p386)
                and opaque_handle(inner)):
            return 'H'
        if p386.replace('const ', '') in ('char', 'unsigned char', 'signed char'):
            return 'p'
        if p386.replace('const ', '') == 'void':
            if raw_void and s.replace('const ', '').replace(' ', '') == 'void*':
                return 'p'
            if extended and ENV.get('callback') and CONTEXT_NAMES.search(param or '') and 'const' not in p386:
                return 'p'
            if extended and re.search(r'Unregister|Remove', name) and re.search(r'(?i)callback$', param or ''):
                return 'G'
            return 'p' if RAW_NAMES.search(param or '') and 'ref' not in (param or '').lower() else None
        sa, sb = scalar(p386, enums386), scalar(phost, enumshost)
        if sa and sb and sa == sb and sa not in 'lL':
            return 'p'
        if extended and (sa, sb) in (('l', 'i'), ('L', 'I')):
            return 'p'
        if (sa and sa == sb and 'const' not in p386 and SINGLE_LONG.search(param or '')
                and not (extended and not COUNTED.match(param or '')
                         and (ARRAY_NAMES.search(param or '') or not ONE_LONG.search(param or '')))):
            return 'W' if sa == 'l' else 'w'
        if p386.replace('const ', '') in PLAIN_STRUCTS and p386 == phost:
            return 'p'
        if p386 == phost and p386.replace('const ', '') in plain:
            return 'p'
        return record_letter(p386, phost, param) if extended else None
    return None


BASE_CFTYPES = {'CVBufferRef', 'CVImageBufferRef', 'CVPixelBufferRef', 'CVOpenGLTextureRef', 'CVOpenGLBufferRef',
                'CVPixelBufferPoolRef', 'CVOpenGLBufferPoolRef', 'CVOpenGLTextureCacheRef', 'CVDisplayLinkRef', 'CFTypeRef',
                'CFStringRef', 'CFMutableStringRef', 'CFArrayRef', 'CFMutableArrayRef', 'CFDictionaryRef',
                'CFMutableDictionaryRef', 'CFDataRef', 'CFMutableDataRef', 'CFURLRef', 'CFNumberRef', 'CFBooleanRef',
                'CFDateRef', 'CFErrorRef', 'CFAllocatorRef', 'CFSetRef', 'CFMutableSetRef', 'CFCharacterSetRef',
                'CFAttributedStringRef', 'CFMutableAttributedStringRef', 'CFLocaleRef', 'CFTimeZoneRef', 'CFUUIDRef',
                'CFBundleRef', 'CFRunLoopRef', 'CFPropertyListRef'}


def bridgesupport_files(root):
    found = []
    for fw in sorted(os.listdir(root)):
        if not fw.endswith('.framework'):
            continue
        path = os.path.join(root, fw, 'Resources', 'BridgeSupport', fw.replace('.framework', '') + '.bridgesupport')
        if os.path.exists(path):
            found.append(path)
        inner = os.path.join(root, fw, 'Versions', 'A', 'Frameworks')
        if os.path.isdir(inner) and not os.path.islink(os.path.join(root, fw, 'Versions', 'A')):
            found.extend(bridgesupport_files(inner))
    return found


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument('--i386-sdk', default='/Library/Developer/CommandLineTools/SDKs/MacOSX13.3.sdk')
    parser.add_argument('--output', default=os.path.join(os.path.dirname(__file__), '..', 'src', 'bridge',
                                                         'generated_c.h'))
    parser.add_argument('--report', action='store_true')
    options = parser.parse_args(argv[1:])
    host_sdk = subprocess.run(['xcrun', '--show-sdk-path'], capture_output=True, text=True).stdout.strip()

    cftypes = set()
    retained = set()
    top = set()
    for path in bridgesupport_files('/System/Library/Frameworks'):
        try:
            tree = ET.parse(path)
        except ET.ParseError:
            continue
        for node in tree.getroot():
            if node.tag == 'cftype':
                cftypes.add(node.get('name'))
                if '/Versions/' not in path:
                    top.add(node.get('name'))
            elif node.tag == 'function':
                rv = node.find('retval')
                if rv is not None and rv.get('already_retained') == 'true':
                    retained.add(node.get('name'))
    cftypes.update(BASE_CFTYPES)

    handwritten = handwritten_names()
    broad = ''.join(include + '\n' for _, include in FRAMEWORKS) + BROAD
    command = ['xcrun', 'clang', '-target', 'i386-apple-macos10.13', '-isysroot', options.i386_sdk, '-fsyntax-only',
               '-x', 'c', '-', '-Xclang', '-ast-dump', '-Wno-everything']
    fall, eall, tall = parse(subprocess.run(command, input=broad, capture_output=True, text=True).stdout)
    top |= cftypes & set(BASE_CFTYPES)
    owned_c = owned_types(fall, eall, tall, handwritten, top)
    owned = owned_types(fall, eall, tall, handwritten, top, TRANSPARENT)
    OWNED.update(owned)
    emulated_headers = {fall[n.split('$', 1)[0]].get('header') for n in handwritten if n.split('$', 1)[0] in fall}

    entries = {}
    review = set()
    blocked = {}
    stats = {}
    unsupported = {}
    skipped = {}
    for framework, include in FRAMEWORKS:
        f386, e386, t386 = parse(ast('i386-apple-macos10.13', options.i386_sdk, include))
        fhost, ehost, thost = parse(ast('arm64-apple-macos11', options.i386_sdk, include))
        candidates = []
        for name, h in fhost.items():
            if owner(h) != framework or name in entries:
                continue
            g = f386.get(name)
            if not g or '...' in h['type'] or len(g['params']) != len(h['params']):
                continue
            reason = None
            if declared_arity(g['type']) != len(g['params']) or declared_arity(h['type']) != len(h['params']):
                reason = 'unparsed'
            elif name in handwritten:
                reason = 'hand-written'
            elif EMULATED_DISPLAY.match(name):
                reason = 'runtime-managed'
            elif framework == 'libSystem' and LIBSYSTEM_BLOCKED.match(name):
                reason = 'runtime-managed'
            elif framework in STRICT and MANAGER_BLOCKED.match(name):
                reason = 'in an emulated header'
            elif framework in STRICT and any(REFNUM_PARAMS.search(pn or '') for _, _, pn in g['params']):
                reason = 'uses an emulated type'
            elif type_names(g['sugared']) & (owned_c if framework == 'libSystem' else owned):
                reason = 'uses an emulated type' if framework in STRICT else None
                if not reason:
                    skipped.setdefault(framework, {}).setdefault('to review', []).append(name)
                    review.add(name)
            if reason:
                skipped.setdefault(framework, {}).setdefault(reason, []).append(name)
                continue
            candidates.append((name, h, g))
            if framework != 'libSystem':
                family = re.sub(r'^(New|Dispose|Invoke)(\w+)UPP$', r'\2', name)
                blocked[name] = next((why for rule, why in NEW_RULES if rule.match(name)), None) or (
                    'emulated by the runtime' if family != name and UPP_OTHER.match(family) else None)
        pointees = set()
        for name, h, g in candidates:
            for (_, gd, _) in g['params']:
                r = strip(resolve(gd, t386))
                if r.endswith('*'):
                    p = r[:-1].strip().replace('const ', '')
                    if p.startswith('struct ') and '(' not in p:
                        pointees.add(p)
        plain = identical_structs(pointees, options.i386_sdk, options.i386_sdk, include, framework != 'libSystem')
        records = set()
        for name, h, g in candidates:
            for (_, gd, _) in g['params']:
                r = strip(resolve(gd, t386)).replace('const ', '')
                if r.endswith('*') and '(' not in r and re.fullmatch(r'(struct )?\w+', r[:-1].strip()):
                    records.add(r[:-1].strip())
        records = sorted(n for n in records if scalar(n, e386) is None and n not in ('void', 'char', 'struct FILE'))
        ENV.update(t386=t386, thost=thost, e386=e386, ehost=ehost, cftypes=cftypes,
                   layout386=record_layouts('i386-apple-macos10.13', options.i386_sdk, include, records)
                   if framework != 'libSystem' else {},
                   layouthost=record_layouts('arm64-apple-macos11', options.i386_sdk, include, records)
                   if framework != 'libSystem' else {})
        for name, h, g in candidates:
            rmatch386 = re.match(r'(.*?)\s*\(', g['type'])
            rmatchhost = re.match(r'(.*?)\s*\(', h['type'])
            rsugar = re.match(r'(.*?)\s*\(', h['sugared'])
            if not (rmatch386 and rmatchhost and rsugar):
                continue
            ENV.update(name=name, callback=any(function_pointer(resolve(strip(hs), thost)) for hs, _, _ in h['params']),
                       count_for=counts(h['params'], thost))
            def signature(extended):
                if extended and framework != 'libSystem':
                    upp = upp_signature(name, rmatch386.group(1), g['params'], t386)
                    if upp:
                        return upp, None
                known = cftypes if extended else top
                ret = classify(rsugar.group(1), resolve(rmatch386.group(1), t386),
                               resolve(rmatchhost.group(1), thost), e386, ehost, known, True, name, '', plain,
                               extended=extended)
                if ret == 'o' and (name in retained or h.get('owned')):
                    ret = 'k'
                if ret is None and DIGESTS.match(name):
                    ret = 'A'
                result = strip(resolve(rmatch386.group(1), t386))
                if ret is None and extended and result == 'struct wide *':
                    same = [k for k, (_, gd, _) in enumerate(g['params']) if strip(resolve(gd, t386)) == result]
                    ret = f'J{{{same[0]}}}' if len(same) == 1 else None
                args = [classify(hs, resolve(gd, t386), resolve(hd, thost), e386, ehost, known, False, name, pn,
                                 plain, framework in ('libSystem', 'CommonCrypto'), extended)
                        for (hs, hd, pn), (gs, gd, _) in zip(h['params'], g['params'])]
                if extended:
                    args = ['K' if a == 'o' and k in h['consumed'] else a for k, a in enumerate(args)]
                bad = ['result ' + strip(rsugar.group(1))] if ret is None else []
                bad += [strip(f'{pn or "argument"} {hs}') for (hs, _, pn), a in zip(h['params'], args)
                        if a is None or a == 'v']
                return (None, '; '.join(bad)) if bad else (ret + ''.join(args), None)

            stats.setdefault(framework, [0, 0])
            stats[framework][1] += 1
            sig, why = signature(False) if framework in ORIGINAL else (None, None)
            legacy = sig is not None
            if not sig and framework != 'libSystem':
                sig, why = signature(True)
                reason = blocked.get(name) or ('uses an emulated type' if sig and name in review else None)
                if sig and reason:
                    skipped.setdefault(framework, {}).setdefault(reason, []).append(name)
                    continue
            if not sig:
                unsupported.setdefault(framework, []).append((name, why))
                continue
            if (framework in STRICT and framework != 'libSystem' and g.get('header') in emulated_headers
                    and not (g.get('header', '').endswith(PASSTHROUGH_HEADERS) and not legacy)
                    and not g.get('header', '').endswith(STATELESS_HEADERS) and name not in STATELESS
                    and not set(sig) & set('okOb@')):
                skipped.setdefault(framework, {}).setdefault('in an emulated header', []).append(name)
                continue
            stats[framework][0] += 1
            label = g.get('label', '')
            symbol = label[1:] if '$INODE64' in label else name
            entries[symbol] = (framework, sig, 1 if framework == 'libSystem' else 0)

    callbacks, structs = {}, {}

    def number(sig):
        def callback_ref(m):
            if m.group(1) == 'F':
                key = CALLBACKS[int(m.group(2))]
                callbacks.setdefault(key, len(callbacks))
                return f'F{{{callbacks[key]}}}'
            key = STRUCT_DESCS[int(m.group(2))]
            for letter, _, _ in key[2]:
                number(letter)
            structs.setdefault(key, len(structs))
            return f'{m.group(1)}{{{structs[key]}}}'
        return re.sub(r'([Fruj])\{(\d+)\}', callback_ref, sig)

    numbered = {name: number(entries[name][1]) for name in sorted(entries)}
    lines = ['/* Generated by tools/gen_c_bridges.py from the SDK headers. */', '',
             'static const char *const generated_callbacks[] = {']
    lines += [f'    "{key}",' for key in callbacks]
    lines += ['    NULL,', '};', '', 'static const struct generated_field generated_fields[] = {']
    first = []
    for key in structs:
        first.append(sum(len(k[2]) for k in list(structs)[:len(first)]))
        for letter, offset386, offsethost in key[2]:
            code, value = re.fullmatch(r'(.)(?:\{(\d+)\})?', number(letter)).groups()
            lines.append(f"    {{'{code}', {offset386}, {offsethost}, {value or 0}}},")
    lines += ["    {0, 0, 0, 0},", '};', '', 'static const struct generated_struct generated_structs[] = {']
    lines += [f'    {{{key[0]}, {key[1]}, {start}, {len(key[2])}}},' for key, start in zip(structs, first)]
    lines += ['    {0, 0, 0, 0},', '};', '', 'static const struct generated_function generated_functions[] = {']
    for name in sorted(entries):
        framework, sig, flags = entries[name]
        lines.append(f'    {{"_{name}", "{numbered[name]}", {flags}}},')
    lines.append('};')
    with open(options.output, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    for framework, (ok, total) in stats.items():
        left = skipped.get(framework, {})
        print(f'{framework}: {ok} of {total} functions generated'
              + ''.join(f', {len(v)} {k}' for k, v in sorted(left.items())))
    if options.report:
        print(f'emulated types: {" ".join(sorted(owned))}')
        for framework, names in unsupported.items():
            print(f'{framework} needs hand-written bridges: {" ".join(sorted(n for n, _ in names))}')
        for framework, names in unsupported.items():
            for name, why in sorted(names):
                print(f'unsupported {framework} {name}: {why}')
        for framework, reasons in skipped.items():
            for reason, names in reasons.items():
                if reason != 'hand-written':
                    print(f'{framework} {reason}: {" ".join(sorted(names))}')


if __name__ == '__main__':
    main(sys.argv)
