// sdk: 10.6
/* prints the value of every public constant: standard input holds "name kind size" lines, the arguments are frameworks to load */
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <setjmp.h>
#include <signal.h>

static sigjmp_buf again;
static void bad_address(int number) { siglongjmp(again, number); }

int main(int argc, char **argv)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    for (int k = 1; k < argc; ++k) dlopen(argv[k], RTLD_LAZY | RTLD_GLOBAL);
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGBUS, bad_address);
    signal(SIGSEGV, bad_address);
    char line[512], name[400], kind;
    int size;
    while (fgets(line, sizeof(line), stdin)) {
        if (sscanf(line, "%399s %c %d", name, &kind, &size) != 3) continue;
        const void *at = dlsym(RTLD_DEFAULT, name);
        printf("%s ", name);
        if (!at) {
            printf("absent\n");
            continue;
        }
        if (sigsetjmp(again, 1)) {
            printf("not an object\n");
            continue;
        }
        if (kind == 'o') {
            CFTypeRef value = *(CFTypeRef *)at;
            if (!value) printf("nil");
            else if (((unsigned)value & 3) || (unsigned)value < 4096) printf("marker %u", (unsigned)value);
            else if (CFGetTypeID(value) == CFStringGetTypeID()) printf("\"%s\"", [(NSString *)value UTF8String]);
            else if (CFGetTypeID(value) == CFNumberGetTypeID() || CFGetTypeID(value) == CFBooleanGetTypeID()) printf("%s", [[(id)value description] UTF8String]);
            else printf("%s", [[[(id)value class] description] UTF8String]);
        } else if (kind == 'i') {
            printf("%d", *(const int *)at);
        } else if (kind == 'f') {
            printf("%.9g", *(const float *)at);
        } else if (kind == 'd') {
            printf("%.17g", *(const double *)at);
        } else if (kind == 'p') {
            for (int k = 0; k < size; k += 4) printf("%s", *(const int *)((const char *)at + k) ? "p" : "-");
        } else {
            for (int k = 0; k < size; ++k) printf("%02x", ((const unsigned char *)at)[k]);
        }
        printf("\n");
    }
    [pool drain];
    return 0;
}
