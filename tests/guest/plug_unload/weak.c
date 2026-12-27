/* the same weak function as in base, as C++ libraries have; both use the first one loaded */
__attribute__((weak)) int base_next(void) { return 1000; }
int (*volatile next)(void) = base_next;
int weak_call(void) { return next(); }
