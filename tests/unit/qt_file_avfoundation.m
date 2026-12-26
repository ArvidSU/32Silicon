#import <AVFoundation/AVFoundation.h>

#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int run_fixture(const char *runtime, const char *fixture, const char *home, const char *movie, char *output,
                       size_t size)
{
    int pipe_fds[2];
    if (pipe(pipe_fds)) return -1;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], 1);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[0]);
    char home_var[1100], tmp_var[1100];
    snprintf(home_var, sizeof(home_var), "HOME=%s", home);
    snprintf(tmp_var, sizeof(tmp_var), "TMPDIR=%s/", home);
    char *env[] = {home_var, tmp_var, "S32_HEADLESS=1", "S32_MUTE=1", "S32_NO_NETWORK=1", NULL};
    char *args[] = {(char *)runtime, (char *)fixture, (char *)movie, NULL};
    pid_t pid;
    int status = posix_spawn(&pid, runtime, &actions, NULL, args, env);
    posix_spawn_file_actions_destroy(&actions);
    close(pipe_fds[1]);
    if (status) {
        close(pipe_fds[0]);
        return -1;
    }
    size_t used = 0;
    ssize_t n;
    while (used + 1 < size && (n = read(pipe_fds[0], output + used, size - used - 1)) > 0) used += (size_t)n;
    output[used] = '\0';
    close(pipe_fds[0]);
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int check(const char *path, long tracks, double seconds, long width, long height)
{
    NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];
    AVURLAsset *asset = [AVURLAsset URLAssetWithURL:url options:nil];
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [asset loadValuesAsynchronouslyForKeys:@[ @"duration", @"tracks" ]
                         completionHandler:^{
                           dispatch_semaphore_signal(done);
                         }];
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
    NSError *error = nil;
    if ([asset statusOfValueForKey:@"tracks" error:&error] != AVKeyValueStatusLoaded) {
        printf("qt_file_avfoundation: %s: AVFoundation could not load it (%s)\n", path,
               error ? error.localizedDescription.UTF8String : "no error");
        return 0;
    }
    double duration = CMTimeGetSeconds(asset.duration);
    NSArray<AVAssetTrack *> *all = asset.tracks;
    NSArray<AVAssetTrack *> *video = [asset tracksWithMediaType:AVMediaTypeVideo];
    CGSize natural = video.count ? video[0].naturalSize : CGSizeMake(0, 0);
    int ok = (long)all.count == tracks && duration > seconds - 0.002 && duration < seconds + 0.002 &&
             (long)natural.width == width && (long)natural.height == height;
    printf("qt_file_avfoundation: %s: %lu tracks, %.3f s, %ldx%ld%s\n", strrchr(path, '/') + 1,
           (unsigned long)all.count, duration, (long)natural.width, (long)natural.height, ok ? "" : " (mismatch)");
    return ok;
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        if (argc < 3) {
            fprintf(stderr, "usage: qt_file_avfoundation 32silicon qt_movie_fixture\n");
            return 2;
        }
        if (access(argv[1], X_OK) || access(argv[2], R_OK)) {
            printf("qt_file_avfoundation: skipped, build %s and the guest programs first\n", argv[1]);
            return 0;
        }
        const char *base = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
        char home[1024];
        snprintf(home, sizeof(home), "%s/s32-qt-unit-XXXXXX", base);
        if (!mkdtemp(home)) return 1;
        char movie[1100], flat[1200], output[4096];
        snprintf(movie, sizeof(movie), "%s/fixture.mov", home);
        snprintf(flat, sizeof(flat), "%s.flat.mov", movie);
        int status = run_fixture(argv[1], argv[2], home, movie, output, sizeof(output));
        int saved = -1, flattened = 0;
        long tracks = 0, duration = 0, scale = 0, width = 0, height = 0;
        if (status != 0 || sscanf(output, "save %d flatten %d tracks %ld duration %ld scale %ld size %ld %ld", &saved,
                                  &flattened, &tracks, &duration, &scale, &width, &height) != 7 ||
            saved != 0 || !flattened || scale <= 0) {
            printf("qt_file_avfoundation: the guest fixture failed (status %d): %s\n", status, output);
            return 1;
        }
        int ok = check(movie, tracks, (double)duration / scale, width, height);
        ok &= check(flat, tracks, (double)duration / scale, width, height);
        unlink(movie);
        unlink(flat);
        rmdir(home);
        return ok ? 0 : 1;
    }
}
