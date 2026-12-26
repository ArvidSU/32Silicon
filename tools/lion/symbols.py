# Runs in the virtual Mac, in 32-bit Python: which library has each symbol named on standard input
import ctypes, glob, json, os, sys


class Info(ctypes.Structure):
    _fields_ = [('file', ctypes.c_char_p), ('base', ctypes.c_void_p), ('name', ctypes.c_char_p), ('addr', ctypes.c_void_p)]


C = ctypes.CDLL(None)
C.dlsym.restype = ctypes.c_void_p
C.dlsym.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
C.dladdr.argtypes = [ctypes.c_void_p, ctypes.POINTER(Info)]
SKIP = ('Kernel', 'JavaVM', 'JavaFrameEmbedding', 'DrawSprocket', 'Ruby', 'Tcl', 'Tk', 'Python', 'RubyCocoa', 'PyObjC', 'XgridFoundation', 'Message')
paths = [f + '/' + os.path.basename(f)[:-10] for f in glob.glob('/System/Library/Frameworks/*.framework') if os.path.basename(f)[:-10] not in SKIP]
loaded = []
for path in sorted(paths):
    try:
        loaded.append(ctypes.CDLL(path))
    except OSError:
        pass
out = {}
for symbol in sys.stdin.read().split():
    address, info = C.dlsym(-2, symbol[1:]), Info()
    if address:
        C.dladdr(address, ctypes.byref(info))
    out[symbol] = info.file or ''
sys.stdout.write('\n' + json.dumps(out))
