// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>

static const char *text(id value) { return value ? [[value description] UTF8String] : "(null)"; }

@interface Letters : NSString
@end
@implementation Letters
- (NSUInteger)length { return 5; }
- (unichar)characterAtIndex:(NSUInteger)index { return (unichar)('a' + index); }
- (void)getCharacters:(unichar *)buffer range:(NSRange)range
{
    printf("[chars %lu,%lu]", (unsigned long)range.location, (unsigned long)range.length);
    for (NSUInteger k = 0; k < range.length; ++k) buffer[k] = (unichar)('A' + range.location + k);
}
@end

@interface Bytes : NSData
@end
@implementation Bytes
- (NSUInteger)length { return 6; }
- (const void *)bytes { return "sixsix"; }
@end

@interface Three : NSArray
@end
@implementation Three
- (NSUInteger)count { return 3; }
- (id)objectAtIndex:(NSUInteger)index { return [NSNumber numberWithInt:(int)index * 10]; }
- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state objects:(id *)objects count:(NSUInteger)count
{
    static unsigned long change;
    if (state->state) return 0;
    state->state = 1;
    state->mutationsPtr = &change;
    state->itemsPtr = objects;
    NSUInteger n = count < 3 ? count : 3;
    for (NSUInteger k = 0; k < n; ++k) objects[k] = [self objectAtIndex:k];
    return n;
}
@end

@interface Table : NSDictionary
@end
@implementation Table
- (NSUInteger)count { return 2; }
- (id)objectForKey:(id)key { return [key isEqual:@"x"] ? @"ex" : [key isEqual:@"y"] ? @"why" : nil; }
- (NSEnumerator *)keyEnumerator { return [[NSArray arrayWithObjects:@"x", @"y", nil] objectEnumerator]; }
@end

@interface Storage : NSTextStorage {
    NSMutableAttributedString *held;
    int asked;
}
- (int)asked;
@end
@implementation Storage
- (id)init { if ((self = [super init])) held = [[NSMutableAttributedString alloc] init]; return self; }
- (int)asked { return asked; }
- (NSString *)string { return [held string]; }
- (NSDictionary *)attributesAtIndex:(NSUInteger)index effectiveRange:(NSRangePointer)range { ++asked; return [held attributesAtIndex:index effectiveRange:range]; }
- (void)replaceCharactersInRange:(NSRange)range withString:(NSString *)string
{
    [held replaceCharactersInRange:range withString:string];
    [self edited:NSTextStorageEditedCharacters range:range changeInLength:(NSInteger)[string length] - (NSInteger)range.length];
}
- (void)setAttributes:(NSDictionary *)attributes range:(NSRange)range
{
    [held setAttributes:attributes range:range];
    [self edited:NSTextStorageEditedAttributes range:range changeInLength:0];
}
@end

@interface Stars : NSFormatter
@end
@implementation Stars
- (NSString *)stringForObjectValue:(id)object { return [NSString stringWithFormat:@"*%@*", object]; }
- (BOOL)getObjectValue:(id *)object forString:(NSString *)string errorDescription:(NSString **)error
{
    printf("[parse %s object %d error %d]", text(string), object != NULL, error != NULL);
    if ([string hasPrefix:@"bad"]) {
        if (error) *error = @"bad text";
        return NO;
    }
    if (object) *object = [string uppercaseString];
    return YES;
}
- (NSAttributedString *)attributedStringForObjectValue:(id)object withDefaultAttributes:(NSDictionary *)attributes { (void)object; (void)attributes; return nil; }
@end

@interface Source : NSInputStream {
    int at;
}
@end
@implementation Source
- (id)init { return self; }
- (void)open {}
- (void)close {}
- (NSStreamStatus)streamStatus { return NSStreamStatusOpen; }
- (NSError *)streamError { return nil; }
- (NSInteger)read:(uint8_t *)buffer maxLength:(NSUInteger)length
{
    static const char list[] = "{a = 1; b = (x, y);}";
    NSUInteger n = strlen(list) - at;
    if (n > length) n = length;
    memcpy(buffer, list + at, n);
    at += n;
    return (NSInteger)n;
}
- (BOOL)getBuffer:(uint8_t **)buffer length:(NSUInteger *)length { (void)buffer; (void)length; return NO; }
- (BOOL)hasBytesAvailable { return at < 20; }
@end

@interface Boxed : NSObject <NSCoding, NSCopying> {
    NSRect rect;
    float ratio;
    long long big;
}
@end
@implementation Boxed
- (id)init { if ((self = [super init])) { rect = NSMakeRect(1, 2, 3.5, 4); ratio = 0.25f; big = 1LL << 40; } return self; }
- (id)initWithCoder:(NSCoder *)coder
{
    if ((self = [super init])) {
        rect = [coder decodeRectForKey:@"rect"];
        ratio = [coder decodeFloatForKey:@"ratio"];
        big = [coder decodeInt64ForKey:@"big"];
        NSUInteger length = 77;
        const uint8_t *bytes = [coder decodeBytesForKey:@"bytes" returnedLength:&length];
        printf("[decoded %lu %.*s]", (unsigned long)length, (int)length, bytes);
    }
    return self;
}
- (void)encodeWithCoder:(NSCoder *)coder
{
    [coder encodeRect:rect forKey:@"rect"];
    [coder encodeFloat:ratio forKey:@"ratio"];
    [coder encodeInt64:big forKey:@"big"];
    [coder encodeBytes:(const uint8_t *)"abc" length:3 forKey:@"bytes"];
}
- (id)copyWithZone:(NSZone *)zone { printf("[copy zone %d]", zone == NULL || zone == NSDefaultMallocZone()); return [self retain]; }
- (NSString *)description { return [NSString stringWithFormat:@"%@ %g %lld", NSStringFromRect(rect), ratio, big]; }
- (NSComparisonResult)compare:(id)other { return self < (Boxed *)other ? NSOrderedAscending : NSOrderedDescending; }
- (NSUInteger)hash { return 0xfffffff0u; }
- (BOOL)isEqual:(id)other { return other == self; }
@end

@interface Watcher : NSObject <NSLayoutManagerDelegate, NSXMLParserDelegate, NSTableViewDataSource> {
@public
    int laid, ended;
}
@end
@implementation Watcher
- (void)layoutManager:(NSLayoutManager *)manager didCompleteLayoutForTextContainer:(NSTextContainer *)container atEnd:(BOOL)end { (void)manager; (void)container; laid++; ended = end; }
- (NSDictionary *)layoutManager:(NSLayoutManager *)manager shouldUseTemporaryAttributes:(NSDictionary *)attributes forDrawingToScreen:(BOOL)screen
               atCharacterIndex:(NSUInteger)index effectiveRange:(NSRangePointer)range
{
    (void)manager;
    printf("[temporary %d at %lu range %d]", screen, (unsigned long)index, range != NULL);
    return attributes;
}
- (void)parser:(NSXMLParser *)parser didStartElement:(NSString *)name namespaceURI:(NSString *)uri qualifiedName:(NSString *)qualified attributes:(NSDictionary *)attributes
{
    printf("[start %s %s %s %lu line %ld]", text(name), text(uri), text(qualified), (unsigned long)[attributes count], (long)[parser lineNumber]);
}
- (void)parser:(NSXMLParser *)parser foundCharacters:(NSString *)string { (void)parser; printf("[text %s]", text(string)); }
- (void)parser:(NSXMLParser *)parser parseErrorOccurred:(NSError *)error { (void)parser; printf("[error %ld]", (long)[error code]); }
- (NSInteger)numberOfRowsInTableView:(NSTableView *)view { (void)view; return 4; }
- (id)tableView:(NSTableView *)view objectValueForTableColumn:(NSTableColumn *)column row:(NSInteger)row { (void)view; return [NSString stringWithFormat:@"%@%ld", [column identifier], (long)row]; }
- (CGFloat)tableView:(NSTableView *)view heightOfRow:(NSInteger)row { (void)view; return 20 + row * 1.5f; }
- (BOOL)tableView:(NSTableView *)view writeRowsWithIndexes:(NSIndexSet *)rows toPasteboard:(NSPasteboard *)board { (void)view; (void)board; return [rows count] == 2; }
@end

static NSInteger by_length(id a, id b, void *context) { ++*(int *)context; return (NSInteger)[a length] - (NSInteger)[b length]; }

@interface Path : NSURLProtocol
@end
@implementation Path
+ (BOOL)canInitWithRequest:(NSURLRequest *)request { return [[[request URL] scheme] isEqual:@"own"]; }
+ (NSURLRequest *)canonicalRequestForRequest:(NSURLRequest *)request { return request; }
- (void)startLoading
{
    NSURLResponse *response = [[[NSURLResponse alloc] initWithURL:[[self request] URL] MIMEType:@"text/plain" expectedContentLength:5 textEncodingName:@"utf-8"] autorelease];
    [[self client] URLProtocol:self didReceiveResponse:response cacheStoragePolicy:NSURLCacheStorageNotAllowed];
    [[self client] URLProtocol:self didLoadData:[NSData dataWithBytes:"hello" length:5]];
    [[self client] URLProtocolDidFinishLoading:self];
}
- (void)stopLoading {}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    setvbuf(stdout, NULL, _IONBF, 0);
    Letters *letters = [[[Letters alloc] init] autorelease];
    printf("string: %s", text([letters substringWithRange:NSMakeRange(1, 3)]));
    printf(" | %s", text([letters uppercaseString]));
    printf(" | %d", [@"xxabcdexx" rangeOfString:letters options:NSCaseInsensitiveSearch].location == 2);
    printf(" | %s\n", text([@"<" stringByAppendingString:letters]));
    Bytes *bytes = [[[Bytes alloc] init] autorelease];
    char part[7] = "------";
    [bytes getBytes:part range:NSMakeRange(3, 3)];
    printf("data: %s sub %.2s equal %d base %lu\n", part, (const char *)[[bytes subdataWithRange:NSMakeRange(1, 2)] bytes], [bytes isEqualToData:[NSData dataWithBytes:"sixsix" length:6]],
           (unsigned long)[[NSMutableData dataWithData:bytes] length]);
    Three *three = [[[Three alloc] init] autorelease];
    printf("array: %s", text([three componentsJoinedByString:@","]));
    printf(" plus %s", text([[three arrayByAddingObject:@"z"] lastObject]));
    printf(" set %lu", (unsigned long)[[NSSet setWithArray:three] count]);
    printf(" index %lu", (unsigned long)[three indexOfObject:[NSNumber numberWithInt:20]]);
    printf(" sum %s", text([three valueForKeyPath:@"@sum.intValue"]));
    int calls = 0;
    printf(" sorted %s %d\n", text([[[NSArray arrayWithObjects:@"ccc", @"a", @"bb", nil] sortedArrayUsingFunction:by_length context:&calls] componentsJoinedByString:@"<"]), calls > 1);
    Table *table = [[[Table alloc] init] autorelease];
    printf("dictionary: %s", text([[table allValues] componentsJoinedByString:@","]));
    printf(" copy %s", text([[NSDictionary dictionaryWithDictionary:table] objectForKey:@"y"]));
    printf(" format %s\n", text([[table allKeysForObject:@"ex"] lastObject]));

    Watcher *watcher = [[[Watcher alloc] init] autorelease];
    Storage *storage = [[[Storage alloc] init] autorelease];
    NSLayoutManager *manager = [[[NSLayoutManager alloc] init] autorelease];
    [manager setDelegate:watcher];
    NSTextContainer *container = [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200, 1000)] autorelease];
    [manager addTextContainer:container];
    [storage addLayoutManager:manager];
    [storage replaceCharactersInRange:NSMakeRange(0, 0) withString:@"plain bold plain"];
    [storage setAttributes:[NSDictionary dictionaryWithObject:@"v" forKey:@"mark"] range:NSMakeRange(6, 4)];
    NSRange glyphs = [manager glyphRangeForTextContainer:container];
    printf("storage: glyphs %lu,%lu laid %d end %d asked %d", (unsigned long)glyphs.location, (unsigned long)glyphs.length, watcher->laid > 0, watcher->ended, [storage asked] > 0);
    NSRange effective = {99, 99};
    printf(" longest %s", text([storage attribute:@"mark" atIndex:7 longestEffectiveRange:&effective inRange:NSMakeRange(0, 16)]));
    printf(" %lu,%lu\n", (unsigned long)effective.location, (unsigned long)effective.length);

    NSTextFieldCell *cell = [[[NSTextFieldCell alloc] initTextCell:@""] autorelease];
    [cell setFormatter:[[[Stars alloc] init] autorelease]];
    [cell setObjectValue:@"one"];
    printf("formatter: %s", text([cell stringValue]));
    [cell setStringValue:@"two"];
    printf(" value %s", text([cell objectValue]));
    [cell setStringValue:@"bad one"];
    printf(" bad %s valid %d\n", text([cell objectValue]), [cell hasValidObjectValue]);

    NSError *error = nil;
    NSPropertyListFormat format = 0;
    id list = [NSPropertyListSerialization propertyListWithStream:[[[Source alloc] init] autorelease] options:0 format:&format error:&error];
    printf("stream: %s format %lu error %d\n", text([list objectForKey:@"b"]) ? "list" : "", (unsigned long)format, error != nil);

    Boxed *boxed = [[[Boxed alloc] init] autorelease];
    Boxed *back = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:boxed]];
    printf("archive: %s\n", text(back));
    NSMutableDictionary *keyed = [NSMutableDictionary dictionary];
    [keyed setObject:@"value" forKey:boxed];
    printf(" keyed %s in set %d", text([keyed objectForKey:boxed]), [[NSSet setWithObject:boxed] containsObject:boxed]);
    printf(" sorted %lu copies %d\n", (unsigned long)[[[NSArray arrayWithObjects:boxed, back, nil] sortedArrayUsingSelector:@selector(compare:)] count],
           [[[[NSArray alloc] initWithArray:[NSArray arrayWithObject:boxed] copyItems:YES] autorelease] lastObject] == boxed);

    NSXMLParser *parser = [[[NSXMLParser alloc] initWithData:[@"<a xmlns='urn:x'>\n<b k='1' l='2'>t</b><c></a>" dataUsingEncoding:NSUTF8StringEncoding]] autorelease];
    [parser setShouldProcessNamespaces:YES];
    [parser setDelegate:watcher];
    printf("xml: %d", [parser parse]);
    printf(" line %ld\n", (long)[parser lineNumber]);

    [NSApplication sharedApplication];
    NSTableView *view = [[[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 200, 200)] autorelease];
    NSTableColumn *column = [[[NSTableColumn alloc] initWithIdentifier:@"c"] autorelease];
    [view addTableColumn:column];
    [view setDelegate:(id<NSTableViewDelegate>)watcher];
    [view setDataSource:watcher];
    [view reloadData];
    NSRect row = [view rectOfRow:2];
    printf("table: rows %ld row 2 %g high cell %s row at %ld\n", (long)[view numberOfRows], row.size.height, text([[view preparedCellAtColumn:0 row:3] stringValue]),
           (long)[view rowAtPoint:NSMakePoint(5, row.origin.y + 3)]);

    [NSURLProtocol registerClass:[Path class]];
    NSURLResponse *response = nil;
    NSData *got = [NSURLConnection sendSynchronousRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"own:thing"]] returningResponse:&response error:&error];
    printf("protocol: %.*s length %lld type %s\n", (int)[got length], (const char *)[got bytes], [response expectedContentLength], text([response MIMEType]));
    [pool drain];
    return 0;
}
