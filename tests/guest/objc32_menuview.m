// sdk: 10.6
// NSMenuView (AppKit NSMenuView.h, i386 only), Phase 2 of docs/specs/long-tail.md.
// Expected results come from the NSMenuView Class Reference (2008): the class "is no
// longer used to draw menus"; highlightedItemIndex is -1 when nothing is highlighted;
// setMenu: "invokes the setNeedsSizing: method" and observes the menu's add, remove and
// change notifications (itemAdded:, itemRemoved:, itemChanged: mark the view as needing
// sizing); sizeToFit caches the geometry, which "is determined by asking its
// corresponding menu item cell"; innerRect excludes the borders; indexOfItemAtPoint:
// "considers the menu borders as part of the item" and is -1 when no item is under the
// point; setMenuItemCell:forItemAtIndex: replaces only the cell; detachSubmenu "removes any
// menu item highlights"; initAsTearOff and isTornOff: tear-off menus are not supported;
// +menuBarHeight is superseded by -[NSMenu menuBarHeight]. The widths, offsets and heights
// of the items and columns are those of Mac OS X 10.7. Runs headless; no menu is shown.
#import <Cocoa/Cocoa.h>
#include <math.h>
#include <stdio.h>

@interface Target : NSObject {
@public
    int fired;
}
- (void)doIt:(id)sender;
@end
@implementation Target
- (void)doIt:(id)sender { ++fired; }
@end

@interface GuestMenuView : NSMenuView {
@public
    int sized;
}
@end
@implementation GuestMenuView
- (void)sizeToFit
{
    ++sized;
    [super sizeToFit];
}
@end

static int same(CGFloat a, CGFloat b) { return fabs(a - b) < 0.01; }

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    Class cls = NSClassFromString(@"NSMenuView");
    printf("class %d view %d\n", cls != nil, cls && [cls isSubclassOfClass:[NSView class]]);
    if (!cls) {
        printf("no NSMenuView\n");
        [pool release];
        return 0;
    }
    printf("menu bar height %.1f\n", [NSMenuView menuBarHeight]);

    Target *target = [[Target alloc] init];
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"File"];
    [[menu addItemWithTitle:@"New" action:@selector(doIt:) keyEquivalent:@"n"] setTarget:target];
    [[menu addItemWithTitle:@"Open Something" action:@selector(doIt:) keyEquivalent:@"o"] setTarget:target];
    [menu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *recent = [menu addItemWithTitle:@"Open Recent" action:NULL keyEquivalent:@""];
    NSMenu *submenu = [[NSMenu alloc] initWithTitle:@"Open Recent"];
    [submenu addItemWithTitle:@"a.txt" action:NULL keyEquivalent:@""];
    [menu setSubmenu:submenu forItem:recent];

    NSMenuView *view = [[NSMenuView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
    NSFont *menuFont = [NSFont menuFontOfSize:0];
    printf("defaults: menu %d horizontal %d highlighted %d needs sizing %d torn off %d attached %d\n", [view menu] != nil,
           [view isHorizontal], (int)[view highlightedItemIndex], [view needsSizing], [view isTornOff], [view isAttached]);
    printf("default font is the menu font %d, padding %.1f, attached menu %d view %d, flipped %d\n",
           [[[view font] fontName] isEqualToString:[menuFont fontName]] && same([[view font] pointSize], [menuFont pointSize]),
           [view horizontalEdgePadding], [view attachedMenu] != nil, [view attachedMenuView] != nil, [view isFlipped]);

    [view setNeedsSizing:NO];
    [view setMenu:menu];
    printf("set menu: same %d needs sizing %d\n", [view menu] == menu, [view needsSizing]);
    NSMenuItemCell *cell = [view menuItemCellForItemAtIndex:1];
    printf("cell: class %d item %d view %d\n", [cell isKindOfClass:[NSMenuItemCell class]], [cell menuItem] == [menu itemAtIndex:1],
           [cell menuView] == view);

    [view sizeToFit];
    NSRect bounds = [view bounds], inner = [view innerRect];
    printf("sized: needs sizing %d inner x %d width %d top %.1f bottom %.1f\n", [view needsSizing], same(inner.origin.x, 0),
           same(inner.size.width, bounds.size.width), inner.origin.y, NSMaxY(bounds) - NSMaxY(inner));
    NSRect r[4];
    int stacked = 1, wide = 1;
    CGFloat heights = 0;
    for (int k = 0; k < 4; ++k) {
        r[k] = [view rectOfItemAtIndex:k];
        heights += r[k].size.height;
        wide &= same(r[k].origin.x, inner.origin.x) && same(r[k].size.width, inner.size.width) && r[k].size.height > 0;
        if (k) stacked &= same(r[k].origin.y, NSMaxY(r[k - 1]));
    }
    printf("rects: first at top %d stacked %d full width %d fill all but the borders %d separator shorter %d\n", same(r[0].origin.y, 4),
           stacked, wide, same(heights + 8, inner.size.height), r[2].size.height < r[0].size.height);
    CGFloat pad = [view horizontalEdgePadding];
    CGFloat state = [view stateImageOffset], stateWidth = [view stateImageWidth];
    CGFloat title = [view imageAndTitleOffset], titleWidth = [view imageAndTitleWidth];
    CGFloat key = [view keyEquivalentOffset], keyWidth = [view keyEquivalentWidth];
    NSDictionary *attributes = [NSDictionary dictionaryWithObject:menuFont forKey:NSFontAttributeName];
    CGFloat longest = [@"Open Something" sizeWithAttributes:attributes].width;
    printf("columns: state %d title %d key %d width %d, key width %d, title fits %d\n", same(state, pad),
           same(title, state + stateWidth + 6), same(key, title + titleWidth + 20),
           same(bounds.size.width, key + keyWidth + 11), keyWidth > 0, titleWidth >= longest - 0.5);
    printf("hit: middle of item 1 %d, top border %d, bottom border %d, below %d, right of it %d\n",
           (int)[view indexOfItemAtPoint:NSMakePoint(NSMidX(r[1]), NSMidY(r[1]))],
           (int)[view indexOfItemAtPoint:NSMakePoint(NSMidX(r[0]), 1)],
           (int)[view indexOfItemAtPoint:NSMakePoint(NSMidX(r[3]), NSMaxY(bounds) - 1)],
           (int)[view indexOfItemAtPoint:NSMakePoint(NSMidX(r[0]), NSMaxY(bounds) + 5)],
           (int)[view indexOfItemAtPoint:NSMakePoint(NSMaxX(bounds) + 5, NSMidY(r[1]))]);
    [view setHighlightedItemIndex:1];
    int first = (int)[view highlightedItemIndex];
    [view setHighlightedItemIndex:-1];
    printf("highlight %d then %d\n", first, (int)[view highlightedItemIndex]);

    CGFloat height = bounds.size.height;
    [menu addItemWithTitle:@"Close" action:@selector(doIt:) keyEquivalent:@"w"];
    printf("item added: needs sizing %d\n", [view needsSizing]);
    [view update];
    printf("updated: needs sizing %d taller %d fifth item %d\n", [view needsSizing], [view bounds].size.height > height,
           [view rectOfItemAtIndex:4].size.height > 0);
    [view setNeedsSizing:NO];
    [[menu itemAtIndex:0] setTitle:@"New Document Window"];
    [menu itemChanged:[menu itemAtIndex:0]];
    printf("item changed: needs sizing %d\n", [view needsSizing]);
    [view sizeToFit];
    [view setNeedsSizing:NO];
    [menu removeItemAtIndex:4];
    printf("item removed: needs sizing %d\n", [view needsSizing]);
    [view sizeToFit];
    printf("back to four: height %d\n", same([view bounds].size.height, height));

    NSMenuItemCell *replacement = [[NSMenuItemCell alloc] initTextCell:@""];
    [replacement setMenuItem:[menu itemAtIndex:0]];
    [view setNeedsSizing:NO];
    [view setMenuItemCell:replacement forItemAtIndex:0];
    printf("replaced cell: same %d needs sizing %d menu unchanged %d\n", [view menuItemCellForItemAtIndex:0] == replacement,
           [view needsSizing], [menu numberOfItems] == 4);

    [view sizeToFit];
    CGFloat width = [view bounds].size.width;
    [view setHorizontalEdgePadding:pad + 6];
    [view sizeToFit];
    printf("padding: state offset %d wider by %.1f\n", same([view stateImageOffset], pad + 6), [view bounds].size.width - width);

    [view attachSubmenuForItemAtIndex:3];
    NSMenuView *attached = [view attachedMenuView];
    printf("attach: menu %d view %d its menu %d attached %d\n", [view attachedMenu] == submenu, attached != nil,
           [attached menu] == submenu, [attached isAttached]);
    [view setHighlightedItemIndex:3];
    [view detachSubmenu];
    printf("detach: view %d menu %d highlighted %d\n", [view attachedMenuView] != nil, [view attachedMenu] != nil,
           (int)[view highlightedItemIndex]);

    [view performActionWithHighlightingForItemAtIndex:0];
    printf("perform: fired %d highlighted %d\n", target->fired, (int)[view highlightedItemIndex]);
    printf("track nil %d\n", [view trackWithEvent:nil]);

    [view setHorizontal:YES];
    [view sizeToFit];
    inner = [view innerRect];
    int row = 1;
    for (int k = 0; k < 4; ++k) {
        r[k] = [view rectOfItemAtIndex:k];
        row &= same(r[k].origin.y, inner.origin.y) && same(r[k].size.height, inner.size.height) && r[k].size.width > 0;
        if (k) row &= same(r[k].origin.x, NSMaxX(r[k - 1]));
    }
    printf("horizontal: %d row %d starts at %.0f\n", [view isHorizontal], row, r[0].origin.x);

    NSMenuView *tear = [[NSMenuView alloc] initAsTearOff];
    printf("tear off: made %d torn off %d\n", tear != nil, [tear isTornOff]);

    GuestMenuView *guest = [[GuestMenuView alloc] initWithFrame:NSZeroRect];
    [guest setMenu:menu];
    [guest sizeToFit];
    printf("guest subclass: sized %d height %d\n", guest->sized, [guest bounds].size.height > 0);
    [pool release];
    return 0;
}
