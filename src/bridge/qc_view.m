#import <AppKit/AppKit.h>
#import <objc/message.h>
#import <objc/runtime.h>

@interface NSObject (S32QuartzComposer)
- (id)loadedComposition;
- (NSArray *)inputKeys;
- (BOOL)setValue:(id)value forInputKey:(NSString *)key;
- (NSColor *)eraseColor;
- (id)initOffScreenWithSize:(NSSize)size colorSpace:(CGColorSpaceRef)space composition:(id)composition;
- (BOOL)renderAtTime:(NSTimeInterval)time arguments:(NSDictionary *)arguments;
- (id)createSnapshotImageOfType:(NSString *)type;
- (void)stopRendering;
@end

@interface S32CompositionImage : NSView {
@public
    CGImageRef image;
}
@end

@implementation S32CompositionImage
- (void)dealloc
{
    CGImageRelease(image);
    [super dealloc];
}

- (NSView *)hitTest:(NSPoint)point
{
    return nil;
}

- (BOOL)isOpaque
{
    return YES;
}

- (void)drawRect:(NSRect)dirty
{
    NSView *owner = [self superview];
    if (!image) {
        NSColor *erase = [owner respondsToSelector:@selector(eraseColor)] ? [owner eraseColor] : nil;
        [(erase ? erase : [NSColor blackColor]) setFill];
        NSRectFill(dirty);
        return;
    }
    CGContextRef context = [[NSGraphicsContext currentContext] CGContext];
    CGContextSetBlendMode(context, kCGBlendModeCopy);
    CGContextDrawImage(context, NSRectToCGRect([self bounds]), image);
}
@end

@interface S32CompositionState : NSObject {
@public
    id renderer;
    NSSize size;
    NSMutableDictionary *inputs;
    NSMutableSet *changed;
    S32CompositionImage *overlay;
}
@end

@implementation S32CompositionState
- (void)dealloc
{
    [renderer release];
    [inputs release];
    [changed release];
    [overlay release];
    [super dealloc];
}
@end

static char state_key;

static Class composition_view_class(void)
{
    static Class view;
    if (!view) view = objc_getClass("QCView");
    return view;
}

static S32CompositionState *state_for(NSView *view)
{
    S32CompositionState *state = objc_getAssociatedObject(view, &state_key);
    if (!state) {
        state = [[[S32CompositionState alloc] init] autorelease];
        state->inputs = [[NSMutableDictionary alloc] init];
        state->changed = [[NSMutableSet alloc] init];
        objc_setAssociatedObject(view, &state_key, state, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return state;
}

static void clear_frame(S32CompositionState *state)
{
    if (!state || !state->overlay) return;
    CGImageRelease(state->overlay->image);
    state->overlay->image = NULL;
    [state->overlay setNeedsDisplay:YES];
}

static void reset_composition(NSView *view)
{
    S32CompositionState *state = objc_getAssociatedObject(view, &state_key);
    if (!state) return;
    [state->renderer release];
    state->renderer = nil;
    [state->inputs removeAllObjects];
    [state->changed removeAllObjects];
    clear_frame(state);
}

static BOOL host_load(NSView *view, SEL sel, id argument)
{
    return ((BOOL (*)(id, SEL, id))class_getMethodImplementation(composition_view_class(), sel))(view, sel, argument);
}

static BOOL render_composition(NSView *view, NSTimeInterval time, NSDictionary *arguments)
{
    id composition = [view loadedComposition];
    if (!composition) return NO;
    S32CompositionState *state = state_for(view);
    NSSize size = [view convertSizeToBacking:[view bounds].size];
    size.width = fmax(1, round(size.width));
    size.height = fmax(1, round(size.height));
    if (state->renderer && !NSEqualSizes(size, state->size)) {
        [state->renderer release];
        state->renderer = nil;
    }
    if (!state->renderer) {
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        state->renderer = [[objc_getClass("QCRenderer") alloc] initOffScreenWithSize:size colorSpace:space
                                                                          composition:composition];
        CGColorSpaceRelease(space);
        if (!state->renderer) return NO;
        state->size = size;
        [state->changed setSet:[NSSet setWithArray:[state->inputs allKeys]]];
    }
    NSArray *keys = [state->renderer inputKeys];
    for (NSString *key in state->changed) {
        id value = [state->inputs objectForKey:key];
        if ([keys containsObject:key]) [state->renderer setValue:value == [NSNull null] ? nil : value forInputKey:key];
    }
    [state->changed removeAllObjects];
    if (![state->renderer renderAtTime:time > 0 ? time : 0 arguments:arguments]) return NO;
    CGImageRef frame = (CGImageRef)[state->renderer createSnapshotImageOfType:@"CGImage"];
    if (!frame) return NO;
    if (!state->overlay) {
        state->overlay = [[S32CompositionImage alloc] initWithFrame:[view bounds]];
        [state->overlay setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
        [view addSubview:state->overlay];
    }
    if (!NSEqualRects([state->overlay frame], [view bounds])) [state->overlay setFrame:[view bounds]];
    CGImageRelease(state->overlay->image);
    state->overlay->image = frame;
    [state->overlay setNeedsDisplay:YES];
    return YES;
}

@implementation NSView (S32GuestComposition)
- (BOOL)s32_guestRenderAtTime:(NSTimeInterval)time arguments:(NSDictionary *)arguments
{
    Class view = composition_view_class();
    if (view && [self isKindOfClass:view]) {
        @try {
            return render_composition(self, time, arguments);
        } @catch (id exception) {
            return NO;
        }
    }
    return ((BOOL (*)(id, SEL, NSTimeInterval, id))objc_msgSend)(self, sel_registerName("render:arguments:"), time,
                                                                  arguments);
}

- (BOOL)s32_guestSetValue:(id)value forInputKey:(NSString *)key
{
    SEL sel = @selector(setValue:forInputKey:);
    Class view = composition_view_class();
    if (!view || ![self isKindOfClass:view]) return ((BOOL (*)(id, SEL, id, id))objc_msgSend)(self, sel, value, key);
    BOOL ok = ((BOOL (*)(id, SEL, id, id))class_getMethodImplementation(view, sel))(self, sel, value, key);
    if (ok && key) {
        S32CompositionState *state = state_for(self);
        [state->inputs setObject:value ? value : [NSNull null] forKey:key];
        [state->changed addObject:key];
    }
    return ok;
}

- (BOOL)s32_guestLoadCompositionFromFile:(NSString *)path
{
    SEL sel = @selector(loadCompositionFromFile:);
    Class view = composition_view_class();
    if (!view || ![self isKindOfClass:view]) return ((BOOL (*)(id, SEL, id))objc_msgSend)(self, sel, path);
    reset_composition(self);
    return host_load(self, sel, path);
}

- (BOOL)s32_guestLoadComposition:(id)composition
{
    SEL sel = sel_registerName("loadComposition:");
    Class view = composition_view_class();
    if (!view || ![self isKindOfClass:view]) return ((BOOL (*)(id, SEL, id))objc_msgSend)(self, sel, composition);
    reset_composition(self);
    return host_load(self, sel, composition);
}

- (void)s32_guestStopRendering
{
    SEL sel = @selector(stopRendering);
    Class view = composition_view_class();
    if (view && [self isKindOfClass:view]) {
        clear_frame(objc_getAssociatedObject(self, &state_key));
        ((void (*)(id, SEL))class_getMethodImplementation(view, sel))(self, sel);
        return;
    }
    ((void (*)(id, SEL))objc_msgSend)(self, sel);
}

- (void)s32_guestUnloadComposition
{
    SEL sel = sel_registerName("unloadComposition");
    Class view = composition_view_class();
    if (view && [self isKindOfClass:view]) {
        reset_composition(self);
        ((void (*)(id, SEL))class_getMethodImplementation(view, sel))(self, sel);
        return;
    }
    ((void (*)(id, SEL))objc_msgSend)(self, sel);
}
@end
