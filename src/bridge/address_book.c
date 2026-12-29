#include "bridge.h"
#include "cf.h"

#include <CoreFoundation/CoreFoundation.h>

/* Games read the player's name from the user's card. They find an address book without cards here, so macOS never asks the user
   to share their contacts with a game. */

BRIDGE(b_ABGetSharedAddressBook)
{
    static uint32_t book;
    if (!book) book = cf_give(CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks));
    R32(c, book);
}

BRIDGE(b_no_cards) { R32(c, cf_give(CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks))); }
BRIDGE(b_nothing) { R32(c, 0); }
BRIDGE(b_not_found) { R32(c, (uint32_t)kCFNotFound); }

static const struct bridge_def defs[] = {
    BFN("_ABGetSharedAddressBook", b_ABGetSharedAddressBook),
    BFN("_ABGetMe", b_nothing),
    BFN("_ABCopyArrayOfAllPeople", b_no_cards),
    BFN("_ABCopyArrayOfAllGroups", b_no_cards),
    BFN("_ABCopyRecordForUniqueId", b_nothing),
    BFN("_ABRecordCopyValue", b_nothing),
    BFN("_ABRecordCopyUniqueId", b_nothing),
    BFN("_ABMultiValueCount", b_nothing),
    BFN("_ABMultiValueCopyPrimaryIdentifier", b_nothing),
    BFN("_ABMultiValueCopyIdentifierAtIndex", b_nothing),
    BFN("_ABMultiValueCopyLabelAtIndex", b_nothing),
    BFN("_ABMultiValueCopyValueAtIndex", b_nothing),
    BFN("_ABMultiValueIndexForIdentifier", b_not_found),
};

void bridge_address_book_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
