// sdk: 10.6
/* An address book without a card for "me", which is what games find; a Mac with one gives the user's name instead. */
#include <AddressBook/ABAddressBookC.h>
#include <AddressBook/ABGlobalsC.h>
#include <stdio.h>

int main(void)
{
    ABAddressBookRef book = ABGetSharedAddressBook();
    printf("book %d, same %d\n", book != NULL, book == ABGetSharedAddressBook());
    ABPersonRef me = ABGetMe(book);
    CFTypeRef name = me ? ABRecordCopyValue(me, kABFirstNameProperty) : NULL;
    printf("me %d, name %d\n", me != NULL, name != NULL);
    CFArrayRef people = ABCopyArrayOfAllPeople(book);
    printf("people %d\n", people ? (int)CFArrayGetCount(people) : -1);
    if (people) CFRelease(people);
    char text[64] = "";
    CFStringGetCString(kABFirstNameProperty, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s", text);
    CFStringGetCString(kABEmailHomeLabel, text, sizeof(text), kCFStringEncodingUTF8);
    printf(" %s\n", text);
    CFRetain(book);
    CFRelease(book);
    return 0;
}
