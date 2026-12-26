/* Python's Mac glue. 2.3 takes a four-character code as it lies in memory, which is right only on PowerPC. */
#include "Python.h"
#include "pymactoolbox.h"

__attribute__((visibility("hidden"))) int stored_type(PyObject *value, OSType *type);
__attribute__((visibility("hidden"))) PyObject *build_stored_type(OSType type);

#define PyMac_GetOSType stored_type
#define PyMac_BuildOSType build_stored_type
#include "Python/mactoolboxglue.c"
#undef PyMac_GetOSType
#undef PyMac_BuildOSType

int PyMac_GetOSType(PyObject *value, OSType *type)
{
    if (!stored_type(value, type)) return 0;
    *type = CFSwapInt32BigToHost(*type);
    return 1;
}

PyObject *PyMac_BuildOSType(OSType type)
{
    return build_stored_type(CFSwapInt32HostToBig(type));
}
