#include "bridge.h"

void ae_more_register(void);
void ae_host_register(void);
void text_utils_register(void);
void fs_more_register(void);
void ls_more_register(void);
void osa_register(void);
void ax_register(void);
void core_leftovers_register(void);
void hi_more_register(void);
void ic_register(void);
void ink_register(void);
void cg_more_register(void);
void cfnet_more_register(void);
void colorsync_cf_register(void);
void misc_more_register(void);
void font_panel_register(void);
void keychain_kc_register(void);
void speech_recognition_register(void);

void bridge_aec_register(void)
{
    ae_more_register();
    ae_host_register();
    text_utils_register();
    fs_more_register();
    ls_more_register();
    osa_register();
    ax_register();
    core_leftovers_register();
    hi_more_register();
    ic_register();
    ink_register();
    cg_more_register();
    cfnet_more_register();
    colorsync_cf_register();
    misc_more_register();
    font_panel_register();
    keychain_kc_register();
    speech_recognition_register();
}
