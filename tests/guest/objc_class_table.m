// sdk: 10.6
#import <Foundation/Foundation.h>
#include <objc/hashtable.h>
#include <objc/runtime.h>

void *objc_getClasses(void) __asm__("_objc_getClasses");

@interface Mine : NSObject
@end
@implementation Mine
@end

int main(void)
{
    Class own = objc_getClass("Mine");
    NXHashTable *table = objc_getClasses();
    NXHashState state = NXInitHashState(table);
    Class each;
    int count = 0, mine = 0;
    while (NXNextHashState(table, &state, (void **)&each)) {
        ++count;
        mine += each == own;
    }
    printf("mine %d counted %d\n", mine, count == (int)NXCountHashTable(table));
    return 0;
}
