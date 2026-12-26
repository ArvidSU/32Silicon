/* Python's gestalt module, with selectors that are right on Intel too. */
#include "Python.h"
#include <Carbon/Carbon.h>

#define Gestalt(selector, response) Gestalt(CFSwapInt32BigToHost(selector), response)
#pragma GCC visibility push(hidden)
#include "Mac/Modules/gestaltmodule.c"
#pragma GCC visibility pop
