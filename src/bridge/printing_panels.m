#import <AppKit/AppKit.h>
#include <ApplicationServices/ApplicationServices.h>

#include "printing.h"
#include "window.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

void carbon_ui_ensure_app(void);

enum {
    PM_COPIES = 1 << 0,
    PM_PAGE_RANGE = 1 << 1,
    PM_PAPER_SIZE = 1 << 2,
    PM_ORIENTATION = 1 << 3,
    PM_RANGE_SELECTION = 1 << 6,
    PM_SCALE = 1 << 7,
    PM_PAGE_ATTRIBUTES = 1 << 8,
    PM_DEFAULT_ITEMS = 1 << 15,
};

static NSPrintInfo *info_for(PMPrintSettings ps, PMPageFormat pf)
{
    NSPrintInfo *info = [[NSPrintInfo alloc] initWithDictionary:@{}];
    if (ps && PMCopyPrintSettings(ps, (PMPrintSettings)[info PMPrintSettings]) == noErr) [info updateFromPMPrintSettings];
    if (pf && PMCopyPageFormat(pf, (PMPageFormat)[info PMPageFormat]) == noErr) [info updateFromPMPageFormat];
    return info;
}

static CFURLRef copy_back(NSPrintInfo *info, PMPrintSettings ps, PMPageFormat pf)
{
    if (ps) PMCopyPrintSettings((PMPrintSettings)[info PMPrintSettings], ps);
    if (pf) PMCopyPageFormat((PMPageFormat)[info PMPageFormat], pf);
    if (![[info jobDisposition] isEqualToString:NSPrintSaveJob]) return NULL;
    NSURL *url = [[info dictionary] objectForKey:NSPrintJobSavingURL];
    return url ? (CFURLRef)[url retain] : NULL;
}

static NSPrintPanelOptions options_for(uint32_t flags)
{
    NSPrintPanelOptions o = 0;
    if (flags & (PM_COPIES | PM_DEFAULT_ITEMS)) o |= NSPrintPanelShowsCopies;
    if (flags & (PM_PAGE_RANGE | PM_RANGE_SELECTION | PM_DEFAULT_ITEMS)) o |= NSPrintPanelShowsPageRange;
    if (flags & PM_RANGE_SELECTION) o |= NSPrintPanelShowsPrintSelection;
    if (flags & PM_PAPER_SIZE) o |= NSPrintPanelShowsPaperSize;
    if (flags & PM_ORIENTATION) o |= NSPrintPanelShowsOrientation;
    if (flags & PM_SCALE) o |= NSPrintPanelShowsScaling;
    if (flags & PM_PAGE_ATTRIBUTES) o |= NSPrintPanelShowsPageSetupAccessory;
    return o;
}

static NSPrintPanel *print_panel(const struct pr_panel *p)
{
    NSPrintPanel *panel = [NSPrintPanel printPanel];
    if (p->has_options) [panel setOptions:options_for(p->options)];
    if (!p->presets) [panel setJobStyleHint:NSPrintNoPresetsJobStyleHint];
    else if (CFEqual(p->presets, CFSTR("Photo"))) [panel setJobStyleHint:NSPrintPhotoJobStyleHint];
    else if (CFEqual(p->presets, CFSTR("None"))) [panel setJobStyleHint:NSPrintNoPresetsJobStyleHint];
    else [panel setJobStyleHint:NSPrintAllPresetsJobStyleHint];
    return panel;
}

int pr_panel_modal(const struct pr_panel *p, CFURLRef *pdf)
{
    *pdf = NULL;
    carbon_ui_ensure_app();
    @autoreleasepool {
        NSPrintInfo *info = info_for(p->settings, p->format);
        NSInteger r = p->setup ? [[NSPageLayout pageLayout] runModalWithPrintInfo:info]
                               : [print_panel(p) runModalWithPrintInfo:info];
        int ok = r == NSModalResponseOK;
        if (ok) *pdf = copy_back(info, p->setup ? NULL : p->settings, p->format);
        [info release];
        return ok;
    }
}

@interface S32PrintSheetEnd : NSObject {
@public
    struct pr_panel panel;
    NSPrintInfo *info;
    void (*done)(void *context, int accepted, CFURLRef pdf);
    void *context;
}
@end

@implementation S32PrintSheetEnd
- (void)finish:(NSInteger)code
{
    int ok = code == NSModalResponseOK;
    CFURLRef pdf = ok ? copy_back(info, panel.setup ? NULL : panel.settings, panel.format) : NULL;
    done(context, ok, pdf);
    if (pdf) CFRelease(pdf);
    if (panel.settings) PMRelease(panel.settings);
    if (panel.format) PMRelease(panel.format);
    if (panel.presets) CFRelease(panel.presets);
    [info release];
    [self release];
}

- (void)printPanelDidEnd:(NSPrintPanel *)printPanel returnCode:(NSInteger)returnCode contextInfo:(void *)contextInfo
{
    [self finish:returnCode];
}

- (void)pageLayoutDidEnd:(NSPageLayout *)pageLayout returnCode:(NSInteger)returnCode contextInfo:(void *)contextInfo
{
    [self finish:returnCode];
}
@end

int pr_panel_sheet(const struct pr_panel *p, uint32_t window_ref, void (*done)(void *context, int accepted, CFURLRef pdf),
                   void *context)
{
    carbon_ui_ensure_app();
    NSWindow *window = s32_window_host(window_ref);
    if (!window) return 0;
    S32PrintSheetEnd *end = [[S32PrintSheetEnd alloc] init];
    end->panel = *p;
    if (p->settings) PMRetain(p->settings);
    if (p->format) PMRetain(p->format);
    if (p->presets) CFRetain(p->presets);
    end->info = info_for(p->settings, p->format);
    end->done = done;
    end->context = context;
    if (p->setup)
        [[NSPageLayout pageLayout] beginSheetWithPrintInfo:end->info modalForWindow:window delegate:end
                                            didEndSelector:@selector(pageLayoutDidEnd:returnCode:contextInfo:)
                                               contextInfo:NULL];
    else
        [print_panel(p) beginSheetWithPrintInfo:end->info modalForWindow:window delegate:end
                                didEndSelector:@selector(printPanelDidEnd:returnCode:contextInfo:)
                                   contextInfo:NULL];
    return 1;
}
