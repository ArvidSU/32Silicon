// A block or an object handed to AppKit as a contextInfo pointer comes back in a method that declares it as what it is.
// Boxer closes its documents with a block there when it quits.
#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <Block.h>
#include <stdio.h>

typedef void (^Closed)(BOOL all);

@interface Closer : NSObject
@end
@implementation Closer
- (void)controller:(NSDocumentController *)controller didCloseAll:(BOOL)all block:(Closed)block
{
    printf("controller %d all %d\n", controller == [NSDocumentController sharedDocumentController], all);
    if (block) block(all);
    else printf("no block\n");
}
- (void)controller:(NSDocumentController *)controller didCloseAll:(BOOL)all object:(id)object
{
    printf("object %s same %d\n", [[object description] UTF8String], object == self);
}
- (void)controller:(NSDocumentController *)controller didCloseAll:(BOOL)all kind:(Class)kind
{
    printf("class %s same %d\n", [NSStringFromClass(kind) UTF8String], kind == [Closer class] || kind == [NSString class]);
}
- (void)controller:(NSDocumentController *)controller didCloseAll:(BOOL)all pointer:(void *)pointer
{
    printf("pointer %d\n", *(int *)pointer);
}
- (NSString *)description { return @"closer"; }
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    NSDocumentController *documents = [NSDocumentController sharedDocumentController];
    Closer *closer = [[Closer alloc] init];
    static int number = 42;
    int captured = 7;
    Closed block = Block_copy(^(BOOL all) { printf("block %d all %d\n", captured, all); });
    [documents closeAllDocumentsWithDelegate:closer didCloseAllSelector:@selector(controller:didCloseAll:block:) contextInfo:block];
    [documents closeAllDocumentsWithDelegate:closer didCloseAllSelector:@selector(controller:didCloseAll:block:) contextInfo:NULL];
    [documents closeAllDocumentsWithDelegate:closer didCloseAllSelector:@selector(controller:didCloseAll:object:) contextInfo:closer];
    [documents closeAllDocumentsWithDelegate:closer didCloseAllSelector:@selector(controller:didCloseAll:object:) contextInfo:@"text"];
    [documents closeAllDocumentsWithDelegate:closer didCloseAllSelector:@selector(controller:didCloseAll:object:) contextInfo:[NSString class]];
    [documents closeAllDocumentsWithDelegate:closer didCloseAllSelector:@selector(controller:didCloseAll:kind:) contextInfo:[Closer class]];
    [documents closeAllDocumentsWithDelegate:closer didCloseAllSelector:@selector(controller:didCloseAll:kind:) contextInfo:[NSString class]];
    [documents closeAllDocumentsWithDelegate:closer didCloseAllSelector:@selector(controller:didCloseAll:pointer:) contextInfo:&number];
    Block_release(block);
    [closer release];
    [pool drain];
    return 0;
}
