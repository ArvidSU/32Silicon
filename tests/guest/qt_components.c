#include <stdio.h>
#include "qt_decls.h"

enum { kTestType = 'S32t', kTestSubType = 'test', kDelegateSubType = 'dele', kFailSubType = 'fail', kMaker = 'S32 ' };
enum { kStorageMagic = 4242 };

static int opens, closes, register_messages;
static ComponentInstance opened_instance, delegate_target;
static ComponentFunctionUPP set_gworld_upp, can_do_upp;

static pascal ComponentResult TestSetGWorld(Handle storage, CGrafPtr port, GDHandle gd)
{
    printf("set gworld: storage %ld, port %lx, device %lx\n", storage ? **(long **)storage : -1L, (unsigned long)port,
           (unsigned long)gd);
    return noErr;
}

static pascal ComponentResult TestCanDo(short selector)
{
    return selector == kGraphicsImportSetGWorldSelect || selector == kComponentVersionSelect;
}

static pascal ComponentResult TestDispatch(ComponentParameters *params, Handle storage)
{
    switch (params->what) {
    case kComponentOpenSelect: {
        ComponentInstance self = (ComponentInstance)params->params[0];
        Handle globals = NewHandleClear(sizeof(long));
        **(long **)globals = kStorageMagic;
        SetComponentInstanceStorage(self, globals);
        opened_instance = self;
        opens++;
        return noErr;
    }
    case kComponentCloseSelect:
        if (storage) DisposeHandle(storage);
        closes++;
        return noErr;
    case kComponentVersionSelect:
        return 0x00020003;
    case kComponentRegisterSelect:
        register_messages++;
        return 0;
    case kComponentCanDoSelect:
        return CallComponentFunction(params, can_do_upp);
    case kGraphicsImportSetGWorldSelect:
        return CallComponentFunctionWithStorage(storage, params, set_gworld_upp);
    default:
        return badComponentSelector;
    }
}

static pascal ComponentResult DelegateDispatch(ComponentParameters *params, Handle storage)
{
    switch (params->what) {
    case kComponentOpenSelect:
    case kComponentCloseSelect:
        return noErr;
    default:
        return DelegateComponentCall(params, delegate_target);
    }
}

static pascal ComponentResult FailDispatch(ComponentParameters *params, Handle storage)
{
    if (params->what == kComponentOpenSelect) return paramErr;
    if (params->what == kComponentCloseSelect) closes++;
    return noErr;
}

static void pstring(const char *label, Handle h)
{
    unsigned char *p = (unsigned char *)*h;
    printf("%s \"%.*s\"\n", label, p[0], (const char *)p + 1);
}

int main(void)
{
    set_gworld_upp = NewComponentFunctionUPP((ProcPtr)TestSetGWorld, 0xFF0);
    can_do_upp = NewComponentFunctionUPP((ProcPtr)TestCanDo, 0xB0);
    ComponentRoutineUPP routine = NewComponentRoutineUPP(TestDispatch);

    Handle name = NewHandle(0), info = NewHandle(0);
    PtrToXHand("\016Test Component", name, 15);
    PtrToXHand("\015For 32Silicon", info, 14);
    ComponentDescription cd = {kTestType, kTestSubType, kMaker, cmpWantsRegisterMessage | 0x4, 0};
    Component component = RegisterComponent(&cd, routine, 0, name, info, NULL);
    printf("registered %d, register messages %d\n", component != NULL, register_messages);

    ComponentDescription looking = {kTestType, 0, 0, 0, 0};
    printf("count by type %ld\n", CountComponents(&looking));
    printf("found by type %d\n", FindNextComponent(NULL, &looking) == component);
    looking.componentSubType = kTestSubType;
    looking.componentManufacturer = kMaker;
    looking.componentFlags = 0x4;
    looking.componentFlagsMask = 0x4;
    printf("flags match %d\n", FindNextComponent(NULL, &looking) == component);
    looking.componentFlags = 0x2;
    looking.componentFlagsMask = 0x2;
    printf("flags mismatch %d\n", FindNextComponent(NULL, &looking) == NULL);
    printf("no next %d\n", FindNextComponent(component, &(ComponentDescription){kTestType, 0, 0, 0, 0}) == NULL);

    ComponentDescription got;
    Handle got_name = NewHandle(0), got_info = NewHandle(0);
    OSErr err = GetComponentInfo(component, &got, got_name, got_info, NULL);
    printf("info err %d, subtype match %d, flags %lx\n", err, got.componentSubType == kTestSubType,
           (unsigned long)got.componentFlags);
    pstring("name", got_name);
    pstring("info", got_info);

    ComponentInstance ci = NULL;
    err = OpenAComponent(component, &ci);
    printf("open err %d, opens %d, instance matches %d\n", err, opens, ci != NULL && ci == opened_instance);
    printf("instances %ld\n", (long)CountComponentInstances(component));
    printf("version %lx\n", (unsigned long)GetComponentVersion(ci));
    printf("can do set gworld %ld, can do 99 %ld\n", (long)ComponentFunctionImplemented(ci, kGraphicsImportSetGWorldSelect),
           (long)ComponentFunctionImplemented(ci, 99));
    printf("set gworld result %ld\n", (long)GraphicsImportSetGWorld(ci, (CGrafPtr)0x1111, (GDHandle)0x2222));

    delegate_target = ci;
    ComponentDescription dd = {kTestType, kDelegateSubType, kMaker, 0, 0};
    Component delegator = RegisterComponent(&dd, NewComponentRoutineUPP(DelegateDispatch), 0, NULL, NULL, NULL);
    ComponentInstance di = OpenComponent(delegator);
    printf("delegate opened %d\n", di != NULL);
    printf("delegated result %ld\n", (long)GraphicsImportSetGWorld(di, (CGrafPtr)0x3333, (GDHandle)0x4444));
    CloseComponent(di);

    printf("unregister while open %d\n", UnregisterComponent(component));
    printf("close %d, closes %d\n", CloseComponent(ci), closes);
    printf("unregister %d\n", UnregisterComponent(component));
    looking = (ComponentDescription){kTestType, kTestSubType, 0, 0, 0};
    printf("gone %d\n", FindNextComponent(NULL, &looking) == NULL);

    ComponentDescription fd = {kTestType, kFailSubType, kMaker, 0, 0};
    Component failing = RegisterComponent(&fd, NewComponentRoutineUPP(FailDispatch), 0, NULL, NULL, NULL);
    ComponentInstance fi = (ComponentInstance)1;
    closes = 0;
    err = OpenAComponent(failing, &fi);
    printf("failing open err %d, instance %d, closes %d\n", err, fi == NULL, closes);
    printf("open returns null %d\n", OpenComponent(failing) == NULL);

    ComponentDescription clock = {clockComponentType, systemMicrosecondClock, 0, 0, 0};
    printf("microsecond clock found %d\n", FindNextComponent(NULL, &clock) != NULL);
    return 0;
}
