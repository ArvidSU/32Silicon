// sdk: 10.6
// What a component is asked, calls to the debugger, and the exception handler in place.
#include <Carbon/Carbon.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

static volatile int caught;

static void on_signal(int sig)
{
    caught = sig;
}

static OSStatus handler(ExceptionInformation *info)
{
    return -1;
}

static OSStatus other(ExceptionInformation *info)
{
    return -2;
}

static long asked;

static pascal ComponentResult component(ComponentParameters *params, Handle storage)
{
    switch (params->what) {
    case kComponentOpenSelect:
    case kComponentCloseSelect:
        return noErr;
    case kComponentVersionSelect:
        return 0x00050003;
    case kComponentCanDoSelect:
        asked = params->params[0];
        return asked == 7;
    case kComponentRegisterSelect:
    case kComponentUnregisterSelect:
    case kComponentTargetSelect:
        return noErr;
    default:
        return badComponentSelector;
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    ComponentDescription d = {'s32t', 'none', 'test', 0, 0};
    Component c = RegisterComponent(&d, (ComponentRoutineUPP)component, 0, NULL, NULL, NULL);
    ComponentInstance ci = OpenComponent(c);
    printf("component %d instance %d", c != NULL, ci != NULL);
    printf(" version %x", (int)CallComponentVersion(ci));
    printf(" can do 7 %d 8 %d", (int)CallComponentCanDo(ci, 7), (int)CallComponentCanDo(ci, 8));
    printf(" asked %ld", asked);
    CallComponentCanDo(ci, kComponentVersionSelect);
    printf(" %x", (UInt16)asked);
    ComponentFunctionImplemented(ci, -5);
    printf(" %x", (UInt16)asked);
    printf(" get version %x close %d\n", (int)GetComponentVersion(ci), CloseComponent(ci));

    signal(SIGTRAP, on_signal);
    signal(SIGINT, on_signal);
    Debugger();
    printf("debugger signal %d\n", caught);
    caught = 0;
    DebugStr("\005hello");
    printf("debug string signal %d\n", caught);
    caught = 0;
    SysBreak();
    printf("break signal %d\n", caught);
    caught = 0;

    ExceptionHandlerUPP one = NewExceptionHandlerUPP(handler), two = NewExceptionHandlerUPP(other);
    printf("first handler %d", InstallExceptionHandler(one) != NULL);
    printf(" replaced %d", InstallExceptionHandler(two) == one);
    printf(" removed %d", InstallExceptionHandler(NULL) == two);
    printf(" none %d\n", InstallExceptionHandler(NULL) == NULL);
    return 0;
}
