/* An application saved by Script Editor: its program only opens the 'aplt' component, which runs the script inside. */
#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#import <OSAKit/OSAScript.h>

#include "bridge.h"
#include "carbon_ui.h"
#include "qt_internal.h"
#include "window.h"
#include "../loader/loader.h"
#include "../log.h"

#include <dlfcn.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

@interface S32Applet : NSObject <NSApplicationDelegate>
{
    OSAScript *script;
    NSArray *files;
    int running;
    BOOL stays, started;
}
@end

@implementation S32Applet

static NSBundle *applet_bundle(void)
{
    NSString *path = @(loader_process.executable_path ? loader_process.executable_path : "");
    for (int k = 0; k < 3; ++k) path = [path stringByDeletingLastPathComponent];
    return [path hasSuffix:@".app"] ? [NSBundle bundleWithPath:path] : [NSBundle mainBundle];
}

- (BOOL)load
{
    NSBundle *bundle = applet_bundle();
    stays = [[bundle objectForInfoDictionaryKey:@"OSAAppletStayOpen"] boolValue];
    NSData *data = [NSData dataWithContentsOfFile:[bundle pathForResource:@"main" ofType:@"scpt" inDirectory:@"Scripts"] ?: @""];
    dlopen("/System/Library/Frameworks/OSAKit.framework/OSAKit", RTLD_LAZY);
    /* "path to me" is the application, not the script's file */
    if (data) script = [[NSClassFromString(@"OSAScript") alloc] initWithCompiledData:data fromURL:[bundle bundleURL] usingStorageOptions:0 error:NULL];
    return script != nil;
}

- (void)tell:(NSDictionary *)error
{
    int number = [error[@"OSAScriptErrorNumberKey"] intValue];
    if (number == errAEEventNotHandled || number == userCanceledErr) return;
    NSString *text = error[@"OSAScriptErrorMessageKey"] ?: [NSString stringWithFormat:@"The script stopped with error %d.", number];
    s32_warn("applet: %s (%d)", [text UTF8String], number);
    if (s32_headless()) return;
    NSAlert *alert = [[[NSAlert alloc] init] autorelease];
    [alert setMessageText:text];
    [alert runModal];
}

- (NSAppleEventDescriptor *)send:(AEEventClass)class :(AEEventID)event direct:(NSAppleEventDescriptor *)direct handled:(BOOL *)handled
{
    NSAppleEventDescriptor *e = [NSAppleEventDescriptor appleEventWithEventClass:class eventID:event targetDescriptor:nil
                                                                        returnID:kAutoGenerateReturnID transactionID:kAnyTransactionID];
    if (direct) [e setParamDescriptor:direct forKeyword:keyDirectObject];
    NSDictionary *error = nil;
    ++running;
    NSAppleEventDescriptor *result = [script executeAppleEvent:e error:&error];
    --running;
    if (handled) *handled = !error;
    if (error) [self tell:error];
    return result;
}

- (void)idle
{
    BOOL handled = NO;
    int seconds = [[self send:kAEMiscStandards :'idle' direct:nil handled:&handled] int32Value];
    if (handled) [self performSelector:@selector(idle) withObject:nil afterDelay:seconds > 0 ? seconds : 30];
}

- (void)start
{
    started = YES;
    if (files) [self open:files];
    else [self send:kCoreEventClass :kAEOpenApplication direct:nil handled:NULL];
    if (stays) [self idle];
    else [self finish];
}

- (void)open:(NSArray *)paths
{
    NSAppleEventDescriptor *list = [NSAppleEventDescriptor listDescriptor];
    for (NSString *path in paths) [list insertDescriptor:[NSAppleEventDescriptor descriptorWithFileURL:[NSURL fileURLWithPath:path]] atIndex:0];
    [self send:kCoreEventClass :kAEOpenDocuments direct:list handled:NULL];
}

- (void)finish
{
    [NSApp stop:nil];
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0
                                    windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
}

- (void)application:(NSApplication *)app openFiles:(NSArray *)paths
{
    if (started) [self open:paths];
    else files = [paths copy];
    [app replyToOpenOrPrint:NSApplicationDelegateReplySuccess];
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification
{
    [self performSelector:@selector(start) withObject:nil afterDelay:0];
}

- (BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)visible
{
    if (started) [self send:kCoreEventClass :kAEReopenApplication direct:nil handled:NULL];
    return NO;
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app
{
    if (running) return NSTerminateNow; /* the script said "quit", and what handles that in it has run already */
    BOOL handled = NO;
    [self send:kCoreEventClass :kAEQuitApplication direct:nil handled:&handled];
    return handled ? NSTerminateCancel : NSTerminateNow;
}

- (void)dealloc
{
    [script release];
    [files release];
    [super dealloc];
}

@end

static int32_t run_applet(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    carbon_ui_ensure_app();
    S32Applet *applet = [[S32Applet alloc] init];
    int32_t error = [applet load] ? noErr : fnfErr;
    if (!error) {
        [NSApp setDelegate:applet];
        [NSApp run];
        [NSApp setDelegate:nil];
    } else {
        s32_warn("applet: no script in %s", loader_process.executable_path);
    }
    [applet release];
    [pool release];
    return error;
}

static int32_t applet_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    (void)self;
    s32_debug("applet: selector %d, %u words: %08x %08x %08x", selector, words, words > 0 ? args[0] : 0, words > 1 ? args[1] : 0,
              words > 2 ? args[2] : 0);
    return selector >= 0 ? run_applet() : selector >= kComponentVersionSelect ? noErr : badComponentSelector;
}

void applet_register(void)
{
    qt_register_builtin('aplt', 'scpt', 'appl', 0, "Applet", "Runs the script of an application", applet_component);
}
