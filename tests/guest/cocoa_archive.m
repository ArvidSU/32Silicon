// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include "cocoa_archive.h"

static const char *text(id value) { return value ? [[value description] UTF8String] : "(null)"; }

static void walk(id view, int depth)
{
    NSRect f = [view frame];
    printf("%*s%s %g %g %g %g", depth * 2, "", [[view className] UTF8String], f.origin.x, f.origin.y, f.size.width, f.size.height);
    printf(" mask %lu hidden %d flipped %d tag %ld\n", (unsigned long)[view autoresizingMask], [view isHidden], [view isFlipped], (long)[view tag]);
    int in = depth * 2 + 2;
    if ([view isKindOfClass:[NSControl class]]) {
        NSCell *cell = [view cell];
        NSSize size = [cell cellSize];
        printf("%*scell %s value '%s' int %d double %g state %ld enabled %d align %lu size %lu mode %lu font %g fits %d", in, "", cell ? [[cell className] UTF8String] : "none", [view isKindOfClass:[NSDatePicker class]] ? "" : text([view stringValue]),
               [view isKindOfClass:[NSDatePicker class]] ? 0 : [view intValue], [view isKindOfClass:[NSDatePicker class]] ? 0 : [view doubleValue], (long)[cell state], [view isEnabled],
               (unsigned long)[cell alignment], (unsigned long)[cell controlSize], (unsigned long)[cell lineBreakMode], [[cell font] pointSize], size.width > 0 && size.height > 0);
        printf(" bezeled %d bordered %d editable %d selectable %d scrollable %d continuous %d\n", [cell isBezeled], [cell isBordered], [cell isEditable], [cell isSelectable], [cell isScrollable], [view isContinuous]);
    }
    if ([view isKindOfClass:[NSButton class]])
        printf("%*sbutton '%s' bezel %lu key '%s' %lx mixed %d image %d position %lu transparent %d highlights %ld shows %ld\n", in, "", text([view title]), (unsigned long)[view bezelStyle], text([view keyEquivalent]),
               (unsigned long)[view keyEquivalentModifierMask], [view allowsMixedState], [view image] != nil, (unsigned long)[view imagePosition], [view isTransparent], (long)[[view cell] highlightsBy], (long)[[view cell] showsStateBy]);
    if ([view isKindOfClass:[NSPopUpButton class]])
        printf("%*spopup %ld items selected %ld '%s' tag %ld enabled %d%d%d auto %d down %d\n", in, "", (long)[view numberOfItems], (long)[view indexOfSelectedItem], text([view titleOfSelectedItem]), (long)[[view itemAtIndex:1] tag],
               [[view itemAtIndex:0] isEnabled], [[view itemAtIndex:1] isEnabled], [[view itemAtIndex:2] isEnabled], [view autoenablesItems], [view pullsDown]);
    if ([view isKindOfClass:[NSTextField class]])
        printf("%*sfield background %d color %s formatter %s format '%s' placeholder %s\n", in, "", [view drawsBackground], [view drawsBackground] ? "set" : "-", [view formatter] ? object_getClassName([view formatter]) : "none",
               [view formatter] ? text([[view formatter] positiveFormat]) : "", text([[view cell] placeholderString]));
    if ([view isKindOfClass:[NSTableView class]]) {
        NSSize spacing = [view intercellSpacing];
        printf("%*stable rows %ld columns %ld height %g spacing %g %g stripes %d multiple %d highlight %ld header %d corner %d grid %lu autosize %lu source list %d\n", in, "", (long)[view numberOfRows], (long)[view numberOfColumns], [view rowHeight], spacing.width, spacing.height,
               [view usesAlternatingRowBackgroundColors], [view allowsMultipleSelection], (long)[view selectionHighlightStyle], [view headerView] != nil, [view cornerView] != nil, (unsigned long)[view gridStyleMask],
               (unsigned long)[view columnAutoresizingStyle], [view selectionHighlightStyle] == NSTableViewSelectionHighlightStyleSourceList);
        for (NSTableColumn *c in [view tableColumns]) {
            NSRect r = [view rectOfColumn:[[view tableColumns] indexOfObject:c]];
            printf("%*scolumn %s '%s' width %g min %g max %g at %g wide %g data %s\n", in, "", text([c identifier]), text([[c headerCell] stringValue]), [c width], [c minWidth], [c maxWidth], r.origin.x, r.size.width, [[[c dataCell] className] UTF8String]);
        }
    }
    if ([view isKindOfClass:[NSOutlineView class]])
        printf("%*soutline indent %g column %s\n", in, "", [view indentationPerLevel], text([[view outlineTableColumn] identifier]));
    if ([view isKindOfClass:[NSScrollView class]]) {
        NSSize c = [view contentSize];
        printf("%*sscroll content %g %g border %lu bars %d%d hides %d background %d line %g\n", in, "", c.width, c.height, (unsigned long)[view borderType], [view hasVerticalScroller], [view hasHorizontalScroller], [view autohidesScrollers], [view drawsBackground], [view verticalLineScroll]);
    }
    if ([view isKindOfClass:[NSTextView class]]) {
        NSSize inset = [view textContainerInset], box = [[view textContainer] containerSize];
        printf("%*stext '%s' rich %d font %s %g editable %d inset %g %g box %g %g follows %d dash %d quote %d\n", in, "", [[[view string] stringByReplacingOccurrencesOfString:@"\n" withString:@"|"] UTF8String], [view isRichText], text([[view font] fontName]), [[view font] pointSize],
               [view isEditable], inset.width, inset.height, box.width, box.height, [[view textContainer] widthTracksTextView], [view isAutomaticDashSubstitutionEnabled], [view isAutomaticQuoteSubstitutionEnabled]);
    }
    if ([view isKindOfClass:[NSSlider class]])
        printf("%*sslider %g to %g ticks %ld only %d knob %d\n", in, "", [view minValue], [view maxValue], (long)[view numberOfTickMarks], [view allowsTickMarkValuesOnly], [view knobThickness] > 0);
    if ([view isKindOfClass:[NSProgressIndicator class]])
        printf("%*sprogress %g of %g to %g indeterminate %d style %lu\n", in, "", [view doubleValue], [view minValue], [view maxValue], [view isIndeterminate], (unsigned long)[view style]);
    if ([view isKindOfClass:[NSSegmentedControl class]]) {
        printf("%*ssegments %ld selected %ld:", in, "", (long)[view segmentCount], (long)[view selectedSegment]);
        for (int k = 0; k < [view segmentCount]; ++k) printf(" '%s' %g %d", text([view labelForSegment:k]), [view widthForSegment:k], [view isSelectedForSegment:k]);
        printf("\n");
    }
    if ([view isKindOfClass:[NSBox class]]) {
        NSRect b = [[view contentView] frame];
        NSSize m = [view contentViewMargins];
        printf("%*sbox '%s' type %lu border %lu title %lu margins %g %g content %g %g %g %g\n", in, "", text([view title]), (unsigned long)[view boxType], (unsigned long)[view borderType], (unsigned long)[view titlePosition], m.width, m.height, b.origin.x, b.origin.y, b.size.width, b.size.height);
    }
    if ([view isKindOfClass:[NSMatrix class]]) {
        NSSize cell = [view cellSize], space = [view intercellSpacing];
        printf("%*smatrix %ld by %ld mode %lu selected %ld,%ld cells %g %g spacing %g %g\n", in, "", (long)[view numberOfRows], (long)[view numberOfColumns], (unsigned long)[view mode], (long)[view selectedRow], (long)[view selectedColumn], cell.width, cell.height, space.width, space.height);
    }
    if ([view isKindOfClass:[NSTabView class]]) {
        NSRect r = [view contentRect];
        printf("%*stabs %ld selected '%s' type %lu content %g %g %g %g\n", in, "", (long)[view numberOfTabViewItems], text([[view selectedTabViewItem] label]), (unsigned long)[view tabViewType], r.origin.x, r.origin.y, r.size.width, r.size.height);
    }
    if ([view isKindOfClass:[NSComboBox class]])
        printf("%*scombo %ld items show %ld selected %ld height %g spacing %g %g\n", in, "", (long)[view numberOfItems], (long)[view numberOfVisibleItems], (long)[view indexOfSelectedItem], [view itemHeight], [view intercellSpacing].width, [view intercellSpacing].height);
    if ([view isKindOfClass:[NSStepper class]])
        printf("%*sstepper %g to %g by %g wraps %d repeats %d\n", in, "", [view minValue], [view maxValue], [view increment], [view valueWraps], [view autorepeat]);
    if ([view isKindOfClass:[NSColorWell class]]) {
        NSColor *c = [[view color] colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        printf("%*swell %.2f %.2f %.2f bordered %d\n", in, "", [c redComponent], [c greenComponent], [c blueComponent], [view isBordered]);
    }
    if ([view isKindOfClass:[NSImageView class]])
        printf("%*simage scaling %lu frame %lu alignment %lu animates %d\n", in, "", (unsigned long)[view imageScaling], (unsigned long)[view imageFrameStyle], (unsigned long)[view imageAlignment], [view animates]);
    if ([view isKindOfClass:[NSLevelIndicator class]])
        printf("%*slevel style %lu %g to %g warning %g critical %g\n", in, "", (unsigned long)[[view cell] levelIndicatorStyle], [view minValue], [view maxValue], [view warningValue], [view criticalValue]);
    if ([view isKindOfClass:[NSDatePicker class]])
        printf("%*sdate %.0f style %lu mode %lu elements %lx\n", in, "", [[view dateValue] timeIntervalSinceReferenceDate], (unsigned long)[view datePickerStyle], (unsigned long)[view datePickerMode], (unsigned long)[view datePickerElements]);
    if ([view isKindOfClass:[NSControl class]] && ![view isKindOfClass:[NSTableView class]] && ![view isKindOfClass:[NSMatrix class]]) return;
    if ([view isKindOfClass:[NSScroller class]] || [view isKindOfClass:[NSTextView class]] || [view isKindOfClass:[NSTableView class]] || [view isKindOfClass:[NSProgressIndicator class]] || [view isKindOfClass:[NSTableHeaderView class]]) return;
    for (NSView *child in [view subviews])
        if (![[child className] hasPrefix:@"_"] && ![[child className] isEqual:@"NSBannerView"]) walk(child, depth + 1);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSKeyedUnarchiver *reader = [[[NSKeyedUnarchiver alloc] initForReadingWithData:[NSData dataWithBytes:archive length:sizeof(archive)]] autorelease];
    NSView *root = [reader decodeObjectForKey:@"root"];
    [reader finishDecoding];
    walk(root, 0);
    [pool drain];
    return 0;
}
