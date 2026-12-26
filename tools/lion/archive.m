// sdk: 10.6
/* writes the archived views tests/guest/cocoa_archive.h holds, when run on Lion */
#import <Cocoa/Cocoa.h>
#include <stdio.h>

static id add(NSView *parent, NSView *view) { [parent addSubview:view]; [view release]; return view; }

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSView *root = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 600, 500)] autorelease];

    NSScrollView *scroll = add(root, [[NSScrollView alloc] initWithFrame:NSMakeRect(10, 300, 250, 180)]);
    [scroll setHasVerticalScroller:YES];
    [scroll setHasHorizontalScroller:YES];
    [scroll setAutohidesScrollers:YES];
    [scroll setBorderType:NSBezelBorder];
    NSTableView *table = [[[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 230, 160)] autorelease];
    static NSString *const names[] = {@"first", @"second"};
    for (int k = 0; k < 2; ++k) {
        NSTableColumn *column = [[[NSTableColumn alloc] initWithIdentifier:names[k]] autorelease];
        [[column headerCell] setStringValue:names[k]];
        [column setWidth:80 + 40 * k];
        [column setMinWidth:20];
        [table addTableColumn:column];
    }
    [table setUsesAlternatingRowBackgroundColors:YES];
    [table setAllowsMultipleSelection:YES];
    [scroll setDocumentView:table];

    scroll = add(root, [[NSScrollView alloc] initWithFrame:NSMakeRect(270, 300, 200, 180)]);
    [scroll setHasVerticalScroller:YES];
    NSOutlineView *outline = [[[NSOutlineView alloc] initWithFrame:NSMakeRect(0, 0, 180, 160)] autorelease];
    NSTableColumn *column = [[[NSTableColumn alloc] initWithIdentifier:@"tree"] autorelease];
    [column setWidth:150];
    [outline addTableColumn:column];
    [outline setOutlineTableColumn:column];
    [scroll setDocumentView:outline];

    scroll = add(root, [[NSScrollView alloc] initWithFrame:NSMakeRect(10, 200, 200, 90)]);
    [scroll setHasVerticalScroller:YES];
    NSTextView *text = [[[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 185, 90)] autorelease];
    [text setString:@"Some text to keep.\nA second line."];
    [text setRichText:NO];
    [text setFont:[NSFont fontWithName:@"Helvetica" size:14]];
    [scroll setDocumentView:text];

    static const int bezels[] = {NSRoundedBezelStyle, NSRegularSquareBezelStyle, NSShadowlessSquareBezelStyle, NSCircularBezelStyle, NSTexturedSquareBezelStyle, NSHelpButtonBezelStyle, NSSmallSquareBezelStyle, NSTexturedRoundedBezelStyle, NSRoundRectBezelStyle, NSRecessedBezelStyle, NSRoundedDisclosureBezelStyle, NSDisclosureBezelStyle};
    for (int k = 0; k < 12; ++k) {
        NSButton *button = add(root, [[NSButton alloc] initWithFrame:NSMakeRect(220 + 90 * (k % 4), 260 - 25 * (k / 4), 80, 24)]);
        [button setBezelStyle:(NSBezelStyle)bezels[k]];
        [button setTitle:[NSString stringWithFormat:@"b%d", k]];
        [button setTag:k];
    }
    NSButton *check = add(root, [[NSButton alloc] initWithFrame:NSMakeRect(10, 170, 100, 18)]);
    [check setButtonType:NSSwitchButton];
    [check setTitle:@"check"];
    [check setAllowsMixedState:YES];
    [check setState:NSMixedState];
    [check setKeyEquivalent:@"k"];
    [check setKeyEquivalentModifierMask:NSCommandKeyMask];
    NSTextField *field = add(root, [[NSTextField alloc] initWithFrame:NSMakeRect(120, 170, 80, 22)]);
    [field setDoubleValue:2.5];
    [field setAlignment:NSRightTextAlignment];
    NSNumberFormatter *formatter = [[[NSNumberFormatter alloc] init] autorelease];
    [formatter setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US"] autorelease]];
    [formatter setFormat:@"0.00"];
    [field setFormatter:formatter];
    NSTextField *label = add(root, [[NSTextField alloc] initWithFrame:NSMakeRect(210, 170, 80, 17)]);
    [label setStringValue:@"Label:"];
    [label setBezeled:NO];
    [label setDrawsBackground:NO];
    [label setEditable:NO];
    [[label cell] setLineBreakMode:NSLineBreakByTruncatingMiddle];
    NSPopUpButton *popup = add(root, [[NSPopUpButton alloc] initWithFrame:NSMakeRect(300, 165, 120, 26) pullsDown:NO]);
    [popup addItemsWithTitles:[NSArray arrayWithObjects:@"one", @"two", @"three", nil]];
    [[popup itemAtIndex:1] setTag:22];
    [[popup itemAtIndex:2] setEnabled:NO];
    [popup selectItemAtIndex:1];
    NSSlider *slider = add(root, [[NSSlider alloc] initWithFrame:NSMakeRect(10, 140, 150, 21)]);
    [slider setMinValue:-5];
    [slider setMaxValue:15];
    [slider setDoubleValue:2.5];
    [slider setNumberOfTickMarks:5];
    [slider setAllowsTickMarkValuesOnly:YES];
    NSProgressIndicator *progress = add(root, [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(170, 140, 100, 20)]);
    [progress setIndeterminate:NO];
    [progress setMaxValue:8];
    [progress setDoubleValue:3];
    NSSegmentedControl *segments = add(root, [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(280, 135, 150, 24)]);
    [segments setSegmentCount:3];
    for (int k = 0; k < 3; ++k) {
        [segments setLabel:[NSString stringWithFormat:@"s%d", k] forSegment:k];
        [segments setWidth:40 + 5 * k forSegment:k];
    }
    [segments setSelectedSegment:2];
    NSBox *box = add(root, [[NSBox alloc] initWithFrame:NSMakeRect(10, 10, 180, 120)]);
    [box setTitle:@"Box"];
    NSMatrix *matrix = [[[NSMatrix alloc] initWithFrame:NSMakeRect(10, 10, 140, 60) mode:NSRadioModeMatrix
                                             prototype:[[[NSButtonCell alloc] initTextCell:@"radio"] autorelease] numberOfRows:2 numberOfColumns:2] autorelease];
    [[matrix prototype] setButtonType:NSRadioButton];
    [matrix setCellSize:NSMakeSize(60, 18)];
    [matrix setIntercellSpacing:NSMakeSize(4, 2)];
    [matrix selectCellAtRow:1 column:0];
    [[box contentView] addSubview:matrix];
    NSTabView *tabs = add(root, [[NSTabView alloc] initWithFrame:NSMakeRect(200, 10, 200, 120)]);
    for (int k = 0; k < 2; ++k) {
        NSTabViewItem *item = [[[NSTabViewItem alloc] initWithIdentifier:[NSNumber numberWithInt:k]] autorelease];
        [item setLabel:[NSString stringWithFormat:@"tab %d", k]];
        [tabs addTabViewItem:item];
    }
    [tabs selectTabViewItemAtIndex:1];
    NSComboBox *combo = add(root, [[NSComboBox alloc] initWithFrame:NSMakeRect(410, 100, 120, 26)]);
    [combo addItemsWithObjectValues:[NSArray arrayWithObjects:@"red", @"green", nil]];
    [combo setNumberOfVisibleItems:4];
    [combo selectItemAtIndex:1];
    NSStepper *stepper = add(root, [[NSStepper alloc] initWithFrame:NSMakeRect(540, 100, 19, 27)]);
    [stepper setMaxValue:9];
    [stepper setIncrement:3];
    [stepper setIntValue:6];
    NSColorWell *well = add(root, [[NSColorWell alloc] initWithFrame:NSMakeRect(410, 60, 40, 24)]);
    [well setColor:[NSColor colorWithCalibratedRed:0.25 green:0.5 blue:0.75 alpha:1]];
    NSImageView *image = add(root, [[NSImageView alloc] initWithFrame:NSMakeRect(460, 50, 40, 40)]);
    [image setImageScaling:NSImageScaleProportionallyUpOrDown];
    [image setImageFrameStyle:NSImageFrameGrayBezel];
    NSSearchField *search = add(root, [[NSSearchField alloc] initWithFrame:NSMakeRect(410, 20, 120, 22)]);
    [[search cell] setPlaceholderString:@"find"];
    NSSecureTextField *secret = add(root, [[NSSecureTextField alloc] initWithFrame:NSMakeRect(480, 135, 80, 22)]);
    [secret setStringValue:@"pw"];
    NSLevelIndicator *level = add(root, [[NSLevelIndicator alloc] initWithFrame:NSMakeRect(480, 165, 80, 18)]);
    [[level cell] setLevelIndicatorStyle:NSRatingLevelIndicatorStyle];
    [level setMaxValue:5];
    [level setDoubleValue:3];
    NSDatePicker *date = add(root, [[NSDatePicker alloc] initWithFrame:NSMakeRect(480, 200, 100, 27)]);
    [date setDateValue:[NSDate dateWithTimeIntervalSinceReferenceDate:86400]];

    NSMutableData *data = [NSMutableData data];
    NSKeyedArchiver *archiver = [[[NSKeyedArchiver alloc] initForWritingWithMutableData:data] autorelease];
    [archiver setOutputFormat:NSPropertyListBinaryFormat_v1_0];
    [archiver encodeObject:root forKey:@"root"];
    [archiver finishEncoding];
    const unsigned char *p = [data bytes];
    for (NSUInteger k = 0; k < [data length]; ++k) printf("%02x%s", p[k], k % 60 == 59 ? "\n" : "");
    printf("\n");
    [pool drain];
    return 0;
}
