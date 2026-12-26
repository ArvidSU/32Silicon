// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>

static const char *text(id value) { return value ? [[value description] UTF8String] : "(null)"; }
static void rect(const char *what, NSRect r) { printf("%s %g,%g %gx%g", what, r.origin.x, r.origin.y, r.size.width, r.size.height); }

@interface Board : NSView <NSTextInputClient> {
    NSRange marked;
}
@end

@implementation Board
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)event { printf("[first mouse]"); return YES; }
- (void)say:(const char *)name with:(NSEvent *)e
{
    NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];
    printf("[%s type %d button %d clicks %d at %g,%g in %g,%g flags %lx]", name, (int)[e type], (int)[e buttonNumber], (int)[e clickCount], [e locationInWindow].x,
           [e locationInWindow].y, p.x, p.y, (unsigned long)[e modifierFlags]);
}
- (void)mouseDown:(NSEvent *)e { [self say:"down" with:e]; }
- (void)mouseUp:(NSEvent *)e { [self say:"up" with:e]; }
- (void)mouseDragged:(NSEvent *)e { [self say:"dragged" with:e]; printf("[delta %g %g]", [e deltaX], [e deltaY]); }
- (void)mouseMoved:(NSEvent *)e { [self say:"moved" with:e]; }
- (void)rightMouseDown:(NSEvent *)e { [self say:"right down" with:e]; }
- (void)rightMouseUp:(NSEvent *)e { [self say:"right up" with:e]; }
- (void)rightMouseDragged:(NSEvent *)e { [self say:"right dragged" with:e]; }
- (void)otherMouseDown:(NSEvent *)e { [self say:"other down" with:e]; }
- (void)otherMouseUp:(NSEvent *)e { [self say:"other up" with:e]; }
- (void)otherMouseDragged:(NSEvent *)e { [self say:"other dragged" with:e]; }
- (void)scrollWheel:(NSEvent *)e { printf("[wheel %g %g %g]", [e deltaX], [e deltaY], [e deltaZ]); }
- (void)flagsChanged:(NSEvent *)e { printf("[flags %lx key %d]", (unsigned long)[e modifierFlags], [e keyCode]); }
- (void)keyDown:(NSEvent *)e
{
    printf("[key down '%s' plain '%s' code %d repeat %d]", [[e characters] UTF8String], [[e charactersIgnoringModifiers] UTF8String], [e keyCode], [e isARepeat]);
    [self interpretKeyEvents:[NSArray arrayWithObject:e]];
}
- (void)keyUp:(NSEvent *)e { printf("[key up '%s']", [[e characters] UTF8String]); }
- (BOOL)performKeyEquivalent:(NSEvent *)e { printf("[equivalent '%s']", [[e charactersIgnoringModifiers] UTF8String]); return NO; }
- (void)insertText:(id)s replacementRange:(NSRange)r { printf("[insert '%s' %d]", text(s), r.location == NSNotFound); }
- (void)insertText:(id)s { printf("[old insert '%s']", text(s)); }
- (void)doCommandBySelector:(SEL)s { printf("[command %s]", sel_getName(s)); }
- (void)setMarkedText:(id)s selectedRange:(NSRange)r replacementRange:(NSRange)q { marked = NSMakeRange(0, [s length]); printf("[marked]"); }
- (void)unmarkText { marked = NSMakeRange(NSNotFound, 0); }
- (NSRange)selectedRange { return NSMakeRange(NSNotFound, 0); }
- (NSRange)markedRange { return marked.length ? marked : NSMakeRange(NSNotFound, 0); }
- (BOOL)hasMarkedText { return marked.length != 0; }
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)r actualRange:(NSRangePointer)a { return nil; }
- (NSArray *)validAttributesForMarkedText { return [NSArray array]; }
- (NSRect)firstRectForCharacterRange:(NSRange)r actualRange:(NSRangePointer)a { return NSZeroRect; }
- (NSUInteger)characterIndexForPoint:(NSPoint)p { return 0; }
- (void)resizeSubviewsWithOldSize:(NSSize)s { printf("[resize from %gx%g to %gx%g]", s.width, s.height, [self bounds].size.width, [self bounds].size.height); [super resizeSubviewsWithOldSize:s]; }
- (void)resetCursorRects { printf("[cursor rects]"); [self addCursorRect:[self visibleRect] cursor:[NSCursor arrowCursor]]; }
- (void)viewFrameChanged:(NSNotification *)n { printf("[frame changed]"); }
@end

@interface Helper : NSObject <NSWindowDelegate>
@end
@implementation Helper
- (void)windowDidResize:(NSNotification *)n { printf("[did resize]"); }
- (void)windowDidMove:(NSNotification *)n { printf("[did move]"); }
- (NSSize)windowWillResize:(NSWindow *)w toSize:(NSSize)s { printf("[will resize]"); return s; }
- (BOOL)windowShouldClose:(id)w { printf("[should close]"); return NO; }
- (void)windowWillClose:(NSNotification *)n { printf("[will close]"); }
- (void)pick:(id)sender { printf("[picked %s tag %ld]", text([sender title]), (long)[sender tag]); }
- (void)finish
{
    [NSApp stopModal];
    [NSApp postEvent:[NSEvent otherEventWithType:NSApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:9 data1:0 data2:0] atStart:NO];
}
- (void)ended:(NSWindow *)sheet code:(NSInteger)code info:(void *)info { printf("[ended %ld info %d]", (long)code, *(int *)info); }
@end

static NSEvent *mouse(NSEventType type, float x, float y, NSWindow *w, int clicks, NSUInteger flags)
{
    return [NSEvent mouseEventWithType:type location:NSMakePoint(x, y) modifierFlags:flags timestamp:1 windowNumber:[w windowNumber] context:nil eventNumber:7 clickCount:clicks pressure:1];
}

static NSEvent *key(NSEventType type, NSString *c, NSString *plain, int code, NSWindow *w, NSUInteger flags, BOOL again)
{
    return [NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:flags timestamp:1 windowNumber:[w windowNumber] context:nil characters:c charactersIgnoringModifiers:plain isARepeat:again keyCode:code];
}

static void events(NSWindow *w, Board *b)
{
    [w makeFirstResponder:b];
    printf("first responder %d next %d\n", [w firstResponder] == b, [b nextResponder] != nil);
    static const NSEventType types[] = {NSLeftMouseDown, NSLeftMouseDragged, NSLeftMouseUp, NSRightMouseDown, NSRightMouseDragged, NSRightMouseUp, NSOtherMouseDown, NSOtherMouseDragged, NSOtherMouseUp};
    for (int k = 0; k < 9; ++k) {
        [w sendEvent:mouse(types[k], 30 + k, 40, w, 1 + k % 2, k == 4 ? NSShiftKeyMask : 0)];
        printf("\n");
    }
    [w setAcceptsMouseMovedEvents:NO];
    [w sendEvent:mouse(NSMouseMoved, 50, 50, w, 0, 0)];
    printf("moved off %d\n", [w acceptsMouseMovedEvents]);
    [w setAcceptsMouseMovedEvents:YES];
    [w sendEvent:mouse(NSMouseMoved, 51, 50, w, 0, 0)];
    printf("moved on %d\n", [w acceptsMouseMovedEvents]);
    [w sendEvent:key(NSKeyDown, @"a", @"a", 0, w, 0, NO)];
    [w sendEvent:key(NSKeyUp, @"a", @"a", 0, w, 0, NO)];
    printf("\n");
    [w sendEvent:key(NSKeyDown, @"A", @"A", 0, w, NSShiftKeyMask, YES)];
    printf("\n");
    static const struct { unichar c; int code; NSUInteger flags; } special[] = {
        {13, 36, 0}, {27, 53, 0}, {9, 48, 0}, {25, 48, NSShiftKeyMask}, {127, 51, 0}, {32, 49, 0}, {3, 76, NSNumericPadKeyMask},
        {NSLeftArrowFunctionKey, 123, NSNumericPadKeyMask | NSFunctionKeyMask}, {NSUpArrowFunctionKey, 126, NSNumericPadKeyMask | NSFunctionKeyMask},
        {NSF1FunctionKey, 122, NSFunctionKeyMask}, {NSDeleteFunctionKey, 117, NSFunctionKeyMask}, {NSHomeFunctionKey, 115, NSFunctionKeyMask}, {NSPageDownFunctionKey, 121, NSFunctionKeyMask},
        {'5', 87, NSNumericPadKeyMask}, {1, 0, NSControlKeyMask},
    };
    for (unsigned k = 0; k < sizeof(special) / sizeof(special[0]); ++k) {
        NSString *s = [NSString stringWithCharacters:&special[k].c length:1];
        printf("special %x:", special[k].c);
        [w sendEvent:key(NSKeyDown, s, special[k].c == 1 ? @"a" : s, special[k].code, w, special[k].flags, NO)];
        printf("\n");
    }
    [w sendEvent:key(NSFlagsChanged, @"", @"", 56, w, NSShiftKeyMask | 2, NO)];
    printf("\n");
    NSEvent *e = [NSEvent otherEventWithType:NSApplicationDefined location:NSMakePoint(3, 4) modifierFlags:0 timestamp:2 windowNumber:0 context:nil subtype:5 data1:-6 data2:7];
    printf("own event %d subtype %d data %ld %ld window %d\n", (int)[e type], [e subtype], (long)[e data1], (long)[e data2], [e window] != nil);
    CGEventRef wheel = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 2, 3, -2);
    e = [NSEvent eventWithCGEvent:wheel];
    printf("wheel type %d delta %g %g\n", (int)[e type], [e deltaX], [e deltaY]);
    CFRelease(wheel);
    [NSApp postEvent:[NSEvent otherEventWithType:NSApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:1 data1:11 data2:0] atStart:NO];
    [NSApp postEvent:[NSEvent otherEventWithType:NSApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:1 data1:12 data2:0] atStart:YES];
    for (int k = 0; k < 3; ++k) {
        e = [NSApp nextEventMatchingMask:NSApplicationDefinedMask untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:k != 0];
        printf("queued %ld current %d\n", (long)[e data1], [NSApp currentEvent] == e);
    }
    e = [NSApp nextEventMatchingMask:NSApplicationDefinedMask untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES];
    printf("queue empty %d\n", e == nil);
}

static void windows(NSWindow *w, Board *b, Helper *h)
{
    NSUInteger styles[] = {NSBorderlessWindowMask, NSTitledWindowMask, NSTitledWindowMask | NSClosableWindowMask | NSResizableWindowMask, NSTitledWindowMask | NSUtilityWindowMask, NSTitledWindowMask | NSTexturedBackgroundWindowMask};
    for (int k = 0; k < 5; ++k) {
        NSRect frame = [NSWindow frameRectForContentRect:NSMakeRect(100, 100, 320, 240) styleMask:styles[k]], content = [NSWindow contentRectForFrameRect:NSMakeRect(100, 100, 320, 240) styleMask:styles[k]];
        rect("frame", frame);
        rect(" content", content);
        printf(" least %g\n", [NSWindow minFrameWidthWithTitle:@"" styleMask:styles[k]]);
    }
    rect("window frame", [w frame]);
    rect(" content", [w contentRectForFrameRect:[w frame]]);
    rect(" back", [w frameRectForContentRect:NSMakeRect(0, 0, 50, 50)]);
    printf("\n");
    [w setContentAspectRatio:NSMakeSize(4, 3)];
    [w setContentMinSize:NSMakeSize(64, 48)];
    [w setContentMaxSize:NSMakeSize(800, 600)];
    printf("aspect %g:%g least %g,%g most %g,%g frame least %g,%g\n", [w contentAspectRatio].width, [w contentAspectRatio].height, [w contentMinSize].width, [w contentMinSize].height,
           [w contentMaxSize].width, [w contentMaxSize].height, [w minSize].width, [w minSize].height);
    [w setFrame:NSMakeRect(120, 130, 400, 300) display:YES animate:NO];
    rect("\nset frame", [w frame]);
    [w setContentSize:NSMakeSize(200, 150)];
    rect("\nset content", [[w contentView] frame]);
    [w setFrameOrigin:NSMakePoint(140, 150)];
    [w setFrameTopLeftPoint:NSMakePoint(140, 500)];
    rect("\nmoved", [w frame]);
    printf("\n");
    static const NSInteger levels[] = {0, 3, 25, 1000, -20};
    for (int k = 0; k < 5; ++k) {
        [w setLevel:levels[k]];
        printf("level %ld ", (long)[w level]);
    }
    [w setLevel:NSNormalWindowLevel];
    [w setHasShadow:NO];
    [w setShowsResizeIndicator:NO];
    [w setMiniwindowTitle:@"mini"];
    [w setTitle:@"title"];
    [w setAlphaValue:0.5];
    [w setOpaque:NO];
    printf("shadow %d indicator %d mini %s title %s alpha %g opaque %d", [w hasShadow], [w showsResizeIndicator], text([w miniwindowTitle]), text([w title]), [w alphaValue], [w isOpaque]);
    [w setTitle:@"new"];
    printf(" mini %s\n", text([w miniwindowTitle]));
    [w setAlphaValue:1];
    [w setOpaque:YES];
    [w setInitialFirstResponder:b];
    printf("initial %d base %g,%g screen %g,%g number %d screens %d\n", [w initialFirstResponder] == b, [w convertScreenToBase:NSMakePoint(150, 330)].x, [w convertScreenToBase:NSMakePoint(150, 330)].y,
           [w convertBaseToScreen:NSMakePoint(1, 2)].x, [w convertBaseToScreen:NSMakePoint(1, 2)].y, [w windowNumber] > 0, [w screen] != nil);
    [w performClose:nil];
    printf("still there %d\n", [w isVisible]);
    NSWindow *child = [[NSWindow alloc] initWithContentRect:NSMakeRect(200, 200, 50, 50) styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:NO screen:[NSScreen mainScreen]];
    [child setReleasedWhenClosed:NO];
    [w addChildWindow:child ordered:NSWindowAbove];
    printf("child %d parent %d", [[w childWindows] count] == 1, [child parentWindow] == w);
    NSPoint was = [child frame].origin;
    [w setFrameOrigin:NSMakePoint([w frame].origin.x + 10, [w frame].origin.y - 5)];
    printf(" moved along %g,%g", [child frame].origin.x - was.x, [child frame].origin.y - was.y);
    [w removeChildWindow:child];
    [child setParentWindow:w];
    printf(" set %d", [child parentWindow] == w);
    [child setParentWindow:nil];
    printf(" key %d main %d borderless key %d\n", [w canBecomeKeyWindow], [w canBecomeMainWindow], [child canBecomeKeyWindow]);
    int info = 42;
    [NSApp beginSheet:child modalForWindow:w modalDelegate:h didEndSelector:@selector(ended:code:info:) contextInfo:&info];
    printf("sheet %d attached %d", [child isSheet], [w attachedSheet] == child);
    [NSApp endSheet:child returnCode:9];
    [child orderOut:nil];
    printf(" after %d\n", [w attachedSheet] != nil);
    NSModalSession session = [NSApp beginModalSessionForWindow:child];
    printf("session %d modal %d run %ld", session != NULL, [NSApp modalWindow] == child, (long)[NSApp runModalSession:session]);
    [NSApp stopModalWithCode:77];
    printf(" stopped %ld", (long)[NSApp runModalSession:session]);
    [NSApp endModalSession:session];
    printf(" modal %d\n", [NSApp modalWindow] != nil);
    [h performSelector:@selector(finish) withObject:nil afterDelay:0.05 inModes:[NSArray arrayWithObject:NSModalPanelRunLoopMode]];
    printf("run modal %ld\n", (long)[NSApp runModalForWindow:child]);
    [child close];
    [child release];
}

static void views(NSWindow *w, Board *b)
{
    [[NSNotificationCenter defaultCenter] addObserver:b selector:@selector(viewFrameChanged:) name:NSViewFrameDidChangeNotification object:b];
    NSView *inner = [[[NSView alloc] initWithFrame:NSMakeRect(10, 10, 20, 20)] autorelease];
    [b addSubview:inner];
    static const NSUInteger masks[] = {0, NSViewWidthSizable, NSViewMinXMargin, NSViewWidthSizable | NSViewHeightSizable, NSViewMinXMargin | NSViewMaxXMargin | NSViewMinYMargin | NSViewMaxYMargin, NSViewMinYMargin, 63};
    [b setAutoresizesSubviews:YES];
    for (int k = 0; k < 7; ++k) {
        [b setFrame:NSMakeRect(0, 0, 100, 80)];
        [inner setFrame:NSMakeRect(10, 10, 20, 20)];
        [inner setAutoresizingMask:masks[k]];
        [b setFrameSize:NSMakeSize(200, 120)];
        rect(" inner", [inner frame]);
        printf("\n");
    }
    [b setAutoresizesSubviews:NO];
    [b setFrameSize:NSMakeSize(100, 80)];
    rect(" kept", [inner frame]);
    rect("\nvisible", [b visibleRect]);
    [b setPostsFrameChangedNotifications:NO];
    [b setFrameSize:NSMakeSize(120, 90)];
    printf(" quiet");
    [b setPostsBoundsChangedNotifications:YES];
    [b setBoundsOrigin:NSMakePoint(5, 6)];
    NSPoint p = [b convertPoint:NSMakePoint(20, 20) fromView:nil];
    printf(" point %g,%g back %g,%g", p.x, p.y, [b convertPoint:p toView:nil].x, [b convertPoint:p toView:nil].y);
    p = [inner convertPoint:NSMakePoint(1, 2) toView:b];
    printf(" sibling %g,%g hit %d\n", p.x, p.y, [b hitTest:NSMakePoint(10, 10)] == inner);
    [b setBoundsOrigin:NSZeroPoint];
    NSTrackingArea *area = [[[NSTrackingArea alloc] initWithRect:NSMakeRect(1, 2, 3, 4) options:NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways owner:b userInfo:nil] autorelease];
    [b addTrackingArea:area];
    printf("areas %lu options %lx own %d", (unsigned long)[[b trackingAreas] count], (unsigned long)[area options], [area owner] == b);
    rect(" ", [area rect]);
    [b removeTrackingArea:area];
    [w invalidateCursorRectsForView:b];
    [w setViewsNeedDisplay:NO];
    printf(" display %d", [w viewsNeedDisplay]);
    [b setNeedsDisplay:YES];
    printf(" %d %d\n", [w viewsNeedDisplay], [b needsDisplay]);
}

static void menus(Helper *h)
{
    NSMenu *bar = [[[NSMenu alloc] initWithTitle:@"Main"] autorelease], *sub = [[[NSMenu alloc] initWithTitle:@"File"] autorelease];
    NSMenuItem *top = [[[NSMenuItem alloc] initWithTitle:@"File" action:NULL keyEquivalent:@""] autorelease];
    [bar addItem:top];
    [bar setSubmenu:sub forItem:top];
    NSMenuItem *item = [sub addItemWithTitle:@"Open" action:@selector(pick:) keyEquivalent:@"o"], *shift = [[[NSMenuItem alloc] initWithTitle:@"Shut" action:@selector(pick:) keyEquivalent:@"w"] autorelease];
    [item setTarget:h];
    [item setTag:5];
    [shift setTarget:h];
    [shift setKeyEquivalentModifierMask:NSCommandKeyMask | NSShiftKeyMask];
    [sub addItem:[NSMenuItem separatorItem]];
    [sub insertItem:shift atIndex:1];
    [NSApp setMainMenu:bar];
    [NSApp setWindowsMenu:sub];
    [NSApp setServicesMenu:[[[NSMenu alloc] initWithTitle:@"Services"] autorelease]];
    printf("bar %d items %ld mask %lx %lx tag %ld at %ld by title %ld separator %d menu %d parent %d", [NSApp mainMenu] == bar, (long)[sub numberOfItems], (unsigned long)[item keyEquivalentModifierMask],
           (unsigned long)[shift keyEquivalentModifierMask], (long)[item tag], (long)[sub indexOfItemWithTag:5], (long)[sub indexOfItemWithTitle:@"Shut"], [[sub itemAtIndex:2] isSeparatorItem], [item menu] == sub, [sub supermenu] == bar);
    [sub update];
    printf(" enabled %d\n", [item isEnabled]);
    printf("equivalent %d", [bar performKeyEquivalent:key(NSKeyDown, @"o", @"o", 31, nil, NSCommandKeyMask, NO)]);
    printf(" shifted %d", [bar performKeyEquivalent:key(NSKeyDown, @"W", @"W", 13, nil, NSCommandKeyMask | NSShiftKeyMask, NO)]);
    printf(" none %d", [bar performKeyEquivalent:key(NSKeyDown, @"q", @"q", 12, nil, NSCommandKeyMask, NO)]);
    [item setEnabled:NO];
    [item setState:NSOnState];
    [sub performActionForItemAtIndex:0];
    [item setTitleWithMnemonic:@"&Open"];
    printf(" state %ld title %s\n", (long)[item state], text([item title]));
    NSPopUpButton *pop = [[[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 100, 26) pullsDown:NO] autorelease];
    [pop addItemsWithTitles:[NSArray arrayWithObjects:@"one", @"two", @"three", @"two", nil]];
    [pop selectItemAtIndex:1];
    printf("pop up %ld %s count %ld", (long)[pop indexOfSelectedItem], text([pop titleOfSelectedItem]), (long)[pop numberOfItems]);
    [pop selectItemWithTitle:@"three"];
    printf(" %ld", (long)[pop indexOfSelectedItem]);
    [pop selectItemWithTitle:@"none"];
    printf(" %ld", (long)[pop indexOfSelectedItem]);
    [pop removeAllItems];
    printf(" left %ld\n", (long)[pop numberOfItems]);
    NSButtonCell *cell = [[[NSButtonCell alloc] initTextCell:@"cell"] autorelease];
    [cell setButtonType:NSRadioButton];
    NSMatrix *m = [[[NSMatrix alloc] initWithFrame:NSMakeRect(0, 0, 100, 100) mode:NSRadioModeMatrix prototype:cell numberOfRows:3 numberOfColumns:2] autorelease];
    for (int k = 0; k < 6; ++k) [[m cellAtRow:k / 2 column:k % 2] setTag:k * 10];
    printf("matrix %ld,%ld", (long)[m selectedRow], (long)[m selectedColumn]);
    printf(" tag %d", [m selectCellWithTag:30]);
    printf(" %ld,%ld cell %ld", (long)[m selectedRow], (long)[m selectedColumn], (long)[[m selectedCell] tag]);
    [m insertRow:1];
    printf(" rows %ld at %ld", (long)[m numberOfRows], (long)[m selectedRow]);
    [m removeRow:0];
    [m setAutosizesCells:YES];
    [m sizeToCells];
    printf(" rows %ld at %ld size %d\n", (long)[m numberOfRows], (long)[m selectedRow], [m frame].size.width > 0);
}

static void panels(void)
{
    NSAlert *a = [[[NSAlert alloc] init] autorelease];
    [a setMessageText:@"message"];
    [a setInformativeText:@"more"];
    [a setAlertStyle:NSCriticalAlertStyle];
    NSButton *ok = [a addButtonWithTitle:@"OK"], *cancel = [a addButtonWithTitle:@"Cancel"], *dont = [a addButtonWithTitle:@"Don't Save"];
    printf("alert %s %s style %ld buttons %lu tags %ld %ld %ld keys %d %d '%s'\n", text([a messageText]), text([a informativeText]), (long)[a alertStyle], (unsigned long)[[a buttons] count], (long)[ok tag], (long)[cancel tag],
           (long)[dont tag], [[ok keyEquivalent] isEqualToString:@"\r"], [[cancel keyEquivalent] isEqualToString:@"\e"], [[dont keyEquivalent] UTF8String]);
    NSCursor *kinds[] = {[NSCursor arrowCursor], [NSCursor IBeamCursor], [NSCursor pointingHandCursor], [NSCursor closedHandCursor], [NSCursor openHandCursor], [NSCursor crosshairCursor]};
    [[NSCursor arrowCursor] set];
    for (int k = 0; k < 6; ++k) {
        [kinds[k] push];
        printf("cursor %d image %d ", [NSCursor currentCursor] == kinds[k], [kinds[k] image] != nil);
        [kinds[k] pop];
    }
    NSImage *image = [[[NSImage alloc] initWithSize:NSMakeSize(16, 16)] autorelease];
    [image addRepresentation:[[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:16 pixelsHigh:16 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
                                                                   colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0] autorelease]];
    NSCursor *own = [[[NSCursor alloc] initWithImage:image hotSpot:NSMakePoint(3, 5)] autorelease];
    printf("own %g,%g same image %d\n", [own hotSpot].x, [own hotSpot].y, [own image] == image);
    NSPasteboard *board = [NSPasteboard pasteboardWithUniqueName];
    [board declareTypes:[NSArray arrayWithObjects:NSStringPboardType, @"mine", nil] owner:nil];
    printf("board %d %d", [board setString:@"copied" forType:NSStringPboardType], [board setData:[NSData dataWithBytes:"\1\2" length:2] forType:@"mine"]);
    printf(" %s %s %s", text([board stringForType:NSStringPboardType]), text([board dataForType:@"mine"]), text([board stringForType:@"other"]));
    printf(" best %s none %s utf8 %s\n", text([board availableTypeFromArray:[NSArray arrayWithObjects:@"zz", @"mine", NSStringPboardType, nil]]), text([board availableTypeFromArray:[NSArray arrayWithObject:@"zz"]]),
           text([board stringForType:@"public.utf8-plain-text"]));
    [board releaseGlobally];
    NSSavePanel *save = [NSSavePanel savePanel];
    [save setMessage:@"where"];
    [save setExtensionHidden:YES];
    [save setCanSelectHiddenExtension:YES];
    [save setAllowedFileTypes:[NSArray arrayWithObject:@"sav"]];
    [save setAllowsOtherFileTypes:YES];
    [save setDirectoryURL:[NSURL fileURLWithPath:@"/tmp"]];
    printf("save %s hidden %d types %s others %d\n", text([save message]), [save isExtensionHidden], text([[save allowedFileTypes] componentsJoinedByString:@","]), [save allowsOtherFileTypes]);
    NSRunningApplication *me = [NSRunningApplication currentApplication];
    printf("me %d named %d listed %d launched %d screens %d depth %s\n", [me processIdentifier] == getpid(), [me localizedName] != nil, [[[NSWorkspace sharedWorkspace] runningApplications] count] > 0,
           [[[NSWorkspace sharedWorkspace] launchedApplications] count] > 0, [[NSScreen screens] count] > 0, text([[[NSScreen mainScreen] deviceDescription] objectForKey:NSDeviceBitsPerSample]));
    NSRect f = [[NSScreen mainScreen] frame], v = [[NSScreen mainScreen] visibleFrame];
    printf("visible inside %d menu bar %g\n", NSContainsRect(f, v), NSMaxY(f) - NSMaxY(v));
    NSPoint at = [NSEvent mouseLocation];
    printf("mouse on a screen %d\n", at.x >= -100 && at.y >= -100);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    Helper *h = [[[Helper alloc] init] autorelease];
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 200, 200, 160) styleMask:NSTitledWindowMask | NSClosableWindowMask | NSResizableWindowMask | NSMiniaturizableWindowMask backing:NSBackingStoreBuffered defer:NO];
    [w setReleasedWhenClosed:NO];
    Board *b = [[[Board alloc] initWithFrame:NSMakeRect(0, 0, 200, 160)] autorelease];
    [w setContentView:b];
    [w orderFront:nil];
    printf("\n");
    events(w, b);
    [w setDelegate:h];
    windows(w, b, h);
    [w setContentView:[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 160)] autorelease]];
    [w setFrame:NSMakeRect(100, 100, 400, 300) display:NO];
    [[w contentView] addSubview:b];
    printf("\n");
    views(w, b);
    menus(h);
    panels();
    [w close];
    printf("\n");
    [pool drain];
    return 0;
}
