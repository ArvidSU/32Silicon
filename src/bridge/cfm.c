#include "bridge.h"
#include "cfm.h"

void bridge_cfm_register(void)
{
    cf_more_register();
    cf_net_register();
    cg_extra_register();
    gl_more_register();
    ct_more_register();
    unicode_converter_register();
    mp_services_register();
    thread_manager_register();
    cs_misc_register();
    fs_extra_register();
    directories_register();
    keyboard_layouts_register();
    ls_open_register();
}
