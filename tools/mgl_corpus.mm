// Offline check of shader dumps (S32_GL_SHADER_DUMP): every file goes through mgl_sl_link (and the ARB
// translator for -arbvp-/-arbfp- files) and a Metal compile.
// build: xcrun clang++ -std=c++17 -O1 -fobjc-arc -Isrc/mgl tools/mgl_corpus.mm build/arm64/libmglshader.a \
//        -framework Foundation -framework Metal -o build/arm64/mgl_corpus
// usage: mgl_corpus [-v] [-j N] [-o dir] files...   stage from the name: -vs- -fs- -arbvp- -arbfp-
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "shader.h"
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <atomic>
#include <mutex>



static std::atomic<int> ok{0}, glsl_fail{0}, metal_fail{0}, arb_fail{0}, alpha{0};
static std::mutex lock;

static std::string slurp(const char *p)
{
    std::ifstream f(p);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        int verbose = 0, jobs = 4, a = 1;
        const char *outdir = nullptr;
        for (; a < argc && argv[a][0] == '-'; ++a) {
            if (!strcmp(argv[a], "-v")) verbose = 1;
            else if (!strcmp(argv[a], "-j")) jobs = atoi(argv[++a]);
            else if (!strcmp(argv[a], "-o")) outdir = argv[++a];
        }
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        std::vector<const char *> files(argv + a, argv + argc);
        dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_UTILITY, 0);
        dispatch_semaphore_t sem = dispatch_semaphore_create(jobs);
        dispatch_group_t group = dispatch_group_create();
        for (const char *path : files) {
            dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
            dispatch_group_async(group, q, ^{
                @autoreleasepool {
                    std::string text = slurp(path);
                    bool arb = strstr(path, "-arbvp-") || strstr(path, "-arbfp-");
                    int stage = (strstr(path, "-vs-") || strstr(path, "-arbvp-")) ? MGL_VERTEX : MGL_FRAGMENT;
                    std::string glsl = text;
                    if (arb) {
                        char *error = nullptr;
                        char *g = mgl_arb_translate(stage, text.c_str(), text.size(), nullptr, &error);
                        if (!g) {
                            ++arb_fail;
                            std::lock_guard<std::mutex> l(lock);
                            printf("ARB  %s: %s\n", path, error ? error : "no translator");
                            free(error);
                            dispatch_semaphore_signal(sem);
                            return;
                        }
                        glsl = g;
                        free(g);
                    }
                    const char *sources[MGL_STAGES] = {nullptr, nullptr};
                    sources[stage] = glsl.c_str();
                    mgl_sl_program prog;
                    if (!mgl_sl_link(sources, nullptr, 0, nullptr, 0, &prog)) {
                        ++glsl_fail;
                        std::lock_guard<std::mutex> l(lock);
                        printf("GLSL %s\n", path);
                        if (verbose) printf("%s\n", prog.log);
                        mgl_sl_free(&prog);
                        dispatch_semaphore_signal(sem);
                        return;
                    }
                    if (prog.alpha_test) ++alpha;
                    if (outdir) {
                        std::string base = std::string(outdir) + "/" + strrchr(path, '/') + ".metal";
                        std::ofstream(base) << prog.msl[stage];
                    }
                    MTLCompileOptions *o = [MTLCompileOptions new];
                    o.languageVersion = MTLLanguageVersion2_3;
                    o.preserveInvariance = YES;
                    NSError *err = nil;
                    id<MTLLibrary> lib = [dev newLibraryWithSource:[NSString stringWithUTF8String:prog.msl[stage]] options:o error:&err];
                    id<MTLFunction> f = nil;
                    if (lib) {
                        if (prog.alpha_test) {
                            MTLFunctionConstantValues *v = [MTLFunctionConstantValues new];
                            bool on = true;
                            [v setConstantValue:&on type:MTLDataTypeBool atIndex:0];
                            f = [lib newFunctionWithName:@"main0" constantValues:v error:&err];
                        } else {
                            f = [lib newFunctionWithName:@"main0"];
                        }
                    }
                    if (!f) {
                        ++metal_fail;
                        std::lock_guard<std::mutex> l(lock);
                        printf("MTL  %s\n", path);
                        if (verbose) printf("%s\n", err.localizedDescription.UTF8String);
                    } else {
                        ++ok;
                    }
                    mgl_sl_free(&prog);
                }
                dispatch_semaphore_signal(sem);
            });
        }
        dispatch_group_wait(group, DISPATCH_TIME_FOREVER);
        printf("total %zu ok %d glsl-fail %d metal-fail %d arb-fail %d (alpha-test variants %d)\n", files.size(), ok.load(),
               glsl_fail.load(), metal_fail.load(), arb_fail.load(), alpha.load());
    }
    return 0;
}
