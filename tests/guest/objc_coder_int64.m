#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

@interface ClipInfo : NSObject <NSCoding> {
@public
    long long frames;
    long long offset;
    int track;
    NSString *name;
}
@end

@implementation ClipInfo
- (void)encodeWithCoder:(NSCoder *)coder
{
    [coder encodeInt64:frames forKey:@"frames"];
    [coder encodeInt32:track forKey:@"track"];
    [coder encodeInt64:offset forKey:@"offset"];
    [coder encodeObject:name forKey:@"name"];
}

- (id)initWithCoder:(NSCoder *)coder
{
    if ((self = [super init])) {
        frames = [coder decodeInt64ForKey:@"frames"];
        track = [coder decodeInt32ForKey:@"track"];
        offset = [coder decodeInt64ForKey:@"offset"];
        name = [[coder decodeObjectForKey:@"name"] retain];
    }
    return self;
}

- (void)dealloc
{
    [name release];
    [super dealloc];
}
@end

static void print_clip(const char *label, ClipInfo *c)
{
    printf("%s: frames %lld, offset %lld, track %d, name %s\n", label, c ? c->frames : 0, c ? c->offset : 0,
           c ? c->track : 0, c && c->name ? [c->name UTF8String] : "(none)");
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    ClipInfo *clip = [[ClipInfo alloc] init];
    clip->frames = 5000000000LL;
    clip->offset = -3;
    clip->track = 7;
    clip->name = [@"Clip 01" retain];

    NSData *data = [NSKeyedArchiver archivedDataWithRootObject:clip];
    print_clip("data", [NSKeyedUnarchiver unarchiveObjectWithData:data]);

    NSMutableData *buffer = [NSMutableData data];
    NSKeyedArchiver *archiver = [[NSKeyedArchiver alloc] initForWritingWithMutableData:buffer];
    [archiver encodeInt64:0x123456789LL forKey:@"big"];
    [archiver encodeInt64:-1 forKey:@"minus"];
    [archiver encodeInt32:-5 forKey:@"small"];
    [archiver finishEncoding];
    [archiver release];
    NSKeyedUnarchiver *unarchiver = [[NSKeyedUnarchiver alloc] initForReadingWithData:buffer];
    long long big = [unarchiver decodeInt64ForKey:@"big"], minus = [unarchiver decodeInt64ForKey:@"minus"];
    int small = [unarchiver decodeInt32ForKey:@"small"];
    printf("direct: big %lld, minus %lld, small %d, missing %lld\n", big, minus, small,
           [unarchiver decodeInt64ForKey:@"absent"]);
    [unarchiver finishDecoding];
    [unarchiver release];

    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
    NSString *path = [[NSString stringWithUTF8String:dir] stringByAppendingPathComponent:@"objc-coder-int64.archive"];
    BOOL written = [NSKeyedArchiver archiveRootObject:clip toFile:path];
    printf("file written %d\n", written);
    print_clip("file", [NSKeyedUnarchiver unarchiveObjectWithFile:path]);
    unlink([path fileSystemRepresentation]);
    [clip release];
    [pool release];
    return 0;
}
