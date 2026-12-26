#import <Foundation/Foundation.h>
#include <stdio.h>

@interface QTMovie : NSObject
+ (id)movie;
+ (id)movieWithFile:(NSString *)path error:(NSError **)error;
+ (id)movieWithURL:(NSURL *)url error:(NSError **)error;
+ (id)movieWithData:(NSData *)data error:(NSError **)error;
- (id)attributeForKey:(NSString *)key;
- (NSString *)fileName;
@end
extern NSString *const QTMovieFileNameAttribute;

static void show(const char *what, QTMovie *movie)
{
    NSString *name = nil;
    if (!movie) {
        printf("%s: no movie\n", what);
        return;
    }
    if (![movie respondsToSelector:@selector(fileName)]) {
        printf("%s: has no fileName\n", what);
        return;
    }
    name = [movie fileName];
    printf("%s: fileName %s (%s), attribute %s\n", what, name ? [[name lastPathComponent] UTF8String] : "nil",
           [name isAbsolutePath] ? "whole path" : "not a path", [[[movie attributeForKey:QTMovieFileNameAttribute] description] lastPathComponent] ? [[[[movie attributeForKey:QTMovieFileNameAttribute] description] lastPathComponent] UTF8String] : "nil");
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSMutableData *wave = [NSMutableData data];
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"a sound.wav"];
    const unsigned char head[44] = {'R','I','F','F', 0x64,0x1f,0,0, 'W','A','V','E','f','m','t',' ', 16,0,0,0, 1,0,1,0,
                                    0x40,0x1f,0,0, 0x40,0x1f,0,0, 1,0,8,0, 'd','a','t','a', 0x40,0x1f,0,0};
    [wave appendBytes:head length:44];
    [wave setLength:44 + 8000];
    [wave writeToFile:path atomically:YES];
    printf("the class has fileName: %d\n", [QTMovie instancesRespondToSelector:@selector(fileName)]);
    show("empty movie", [QTMovie movie]);
    show("movie of a file", [QTMovie movieWithFile:path error:NULL]);
    show("movie of a url", [QTMovie movieWithURL:[NSURL fileURLWithPath:path] error:NULL]);
    show("movie of data", [QTMovie movieWithData:wave error:NULL]);
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
    [pool release];
    return 0;
}
