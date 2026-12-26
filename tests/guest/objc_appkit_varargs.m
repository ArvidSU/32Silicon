// sdk: 10.6
// AppKit methods whose arguments a plain forward cannot carry: NSGradient's variadic
// color and location pairs and NSView's guest comparison function; the NSAccessibility
// description functions; and -[NSControl stringValue] while the guest has its field
// editor's text storage in beginEditing, which on Mac OS X 10.6 returned the editor's
// text without laying it out. Expected output is the same program run natively
// (clang -arch arm64), except for the "value while editing" line: current AppKit raises
// there when the field editor uses an NSLayoutManager.
#import <AppKit/AppKit.h>
#include <stdio.h>

static NSComparisonResult by_tag_descending(NSView *a, NSView *b, void *context)
{
    ++*(int *)context;
    NSInteger x = [a tag], y = [b tag];
    return x > y ? NSOrderedAscending : x < y ? NSOrderedDescending : NSOrderedSame;
}

@interface TaggedView : NSView {
    NSInteger number;
}
- (void)setNumber:(NSInteger)n;
@end

@implementation TaggedView
- (void)setNumber:(NSInteger)n
{
    number = n;
}

- (NSInteger)tag
{
    return number;
}
@end

@interface EditorDelegate : NSObject {
    NSTextView *editor;
}
@end

@implementation EditorDelegate
- (id)windowWillReturnFieldEditor:(NSWindow *)sender toObject:(id)client
{
    if (!editor) {
        editor = [[NSTextView alloc] initWithFrame:NSZeroRect];
        [editor setFieldEditor:YES];
        [editor layoutManager];
    }
    return editor;
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    NSGradient *g = [[NSGradient alloc] initWithColorsAndLocations:[NSColor redColor], (CGFloat)0.0,
                                                                   [NSColor greenColor], (CGFloat)0.25,
                                                                   [NSColor blueColor], (CGFloat)1.0, nil];
    printf("gradient stops %d\n", (int)[g numberOfColorStops]);
    for (NSInteger k = 0; k < [g numberOfColorStops]; ++k) {
        NSColor *color = nil;
        CGFloat location = -1;
        [g getColor:&color location:&location atIndex:k];
        NSColor *rgb = [color colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
        printf("  stop %d at %.2f rgb %.0f %.0f %.0f\n", (int)k, (double)location, (double)[rgb redComponent],
               (double)[rgb greenComponent], (double)[rgb blueComponent]);
    }
    [g release];

    NSView *parent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    for (int k = 1; k <= 4; ++k) {
        TaggedView *v = [[TaggedView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
        [v setNumber:k * 10];
        [parent addSubview:v];
        [v release];
    }
    int calls = 0;
    [parent sortSubviewsUsingFunction:by_tag_descending context:&calls];
    printf("sorted by guest function (%s):", calls > 0 ? "called" : "not called");
    for (NSView *v in [parent subviews]) printf(" %d", (int)[v tag]);
    printf("\n");
    [parent release];

    printf("role %s\n", [NSAccessibilityRoleDescription(NSAccessibilityButtonRole, nil) UTF8String]);
    printf("action %s\n", [NSAccessibilityActionDescription(NSAccessibilityPressAction) UTF8String]);

    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 60)
                                                   styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    NSTextField *field = [[NSTextField alloc] initWithFrame:NSMakeRect(10, 10, 180, 24)];
    [field setStringValue:@"http://example.com/"];
    EditorDelegate *delegate = [[EditorDelegate alloc] init];
    [window setDelegate:(id)delegate];
    [[window contentView] addSubview:field];
    [window makeFirstResponder:field];
    NSTextView *editor = (NSTextView *)[field currentEditor];
    printf("editing %d\n", editor != nil);
    if (editor) {
        NSTextStorage *storage = [editor textStorage];
        [storage setAttributedString:[[[NSAttributedString alloc] initWithString:@"http://example.org/path"] autorelease]];
        [storage beginEditing];
        [storage setAttributes:[NSDictionary dictionary] range:NSMakeRange(0, [storage length])];
        NSString *value = nil;
        @try {
            value = [field stringValue];
        } @catch (NSException *e) {
            value = @"(raised)";
        }
        [storage addAttribute:NSForegroundColorAttributeName value:[NSColor grayColor] range:NSMakeRange(0, 7)];
        [storage endEditing];
        printf("value while editing %s\n", [value UTF8String]);
        printf("value after %s\n", [[field stringValue] UTF8String]);
    }
    [field release];
    [window close];
    [pool release];
    return 0;
}
