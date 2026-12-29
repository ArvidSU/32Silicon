// sdk: 10.6
// framework: OpenCL
#include <OpenCL/opencl.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *source =
    "typedef struct { int by; float times; } how;\n"
    "__kernel void change(__global const float *in, __global float *out, int add, how h, __local float *scratch) {\n"
    "    size_t k = get_global_id(0);\n"
    "    scratch[get_local_id(0)] = in[k] * h.times;\n"
    "    out[k] = scratch[get_local_id(0)] + add + h.by;\n"
    "}\n"
    "__kernel void fill(__global int *out, int value) { out[get_global_id(0) + 10 * get_global_id(1)] = value + get_global_id(1); }\n";
static const char *image_source =
    "__kernel void turn(__read_only image2d_t in, __write_only image2d_t out, sampler_t s) {\n"
    "    int2 at = (int2)(get_global_id(0), get_global_id(1));\n"
    "    write_imagef(out, at, read_imagef(in, s, (int2)(at.y, at.x)));\n"
    "}\n";

static cl_context context;
static cl_device_id device;
static cl_command_queue queue;
static int messages, built, gone;

static void message(const char *text, const void *data, size_t size, void *user) { (void)text, (void)data, (void)size, (void)user; ++messages; }
static void done(cl_program program, void *user) { built += program != NULL && user == &built; }
static void destroyed(cl_mem memory, void *user) { gone += memory != NULL && user == &gone; }

static void questions(cl_platform_id platform)
{
    char text[4096];
    size_t size = 0, sizes[3] = {0}, number = 0;
    cl_uint n = 0;
    cl_platform_id p = NULL;
    printf("platform profile %d", clGetPlatformInfo(platform, CL_PLATFORM_PROFILE, sizeof(text), text, &size));
    printf(" %s %d\n", text, size == strlen(text) + 1);
    printf("too small %d\n", clGetPlatformInfo(platform, CL_PLATFORM_PROFILE, 2, text, NULL));
    clGetPlatformInfo(platform, CL_PLATFORM_NAME, sizeof(text), text, NULL);
    printf("platform %s\n", text);
    printf("device sizes %d", clGetDeviceInfo(device, CL_DEVICE_MAX_WORK_GROUP_SIZE, sizeof(number), &number, &size));
    printf(" %d %d", number > 0, (int)size);
    printf(" items %d", clGetDeviceInfo(device, CL_DEVICE_MAX_WORK_ITEM_SIZES, sizeof(sizes), sizes, &size));
    printf(" %d %d", sizes[0] > 0 && sizes[1] > 0 && sizes[2] > 0, (int)size);
    printf(" dimensions %d", clGetDeviceInfo(device, CL_DEVICE_MAX_WORK_ITEM_DIMENSIONS, sizeof(n), &n, &size));
    printf(" %d %d\n", (int)n, (int)size);
    printf("device platform %d", clGetDeviceInfo(device, CL_DEVICE_PLATFORM, sizeof(p), &p, &size));
    printf(" same %d %d\n", p == platform, (int)size);
    cl_ulong memory = 0;
    clGetDeviceInfo(device, CL_DEVICE_GLOBAL_MEM_SIZE, sizeof(memory), &memory, &size);
    printf("memory %d %d\n", memory > 1 << 20, (int)size);
    printf("unknown question %d\n", clGetDeviceInfo(device, 0x7777, sizeof(text), text, &size));
    printf("no device %d\n", clGetDeviceInfo(NULL, CL_DEVICE_NAME, sizeof(text), text, &size));
}

static void event_facts(const char *name, cl_event event)
{
    cl_int status = -1;
    cl_command_type type = 0;
    cl_command_queue q = NULL;
    cl_ulong start = 0, end = 0;
    size_t size = 0;
    clGetEventInfo(event, CL_EVENT_COMMAND_EXECUTION_STATUS, sizeof(status), &status, NULL);
    clGetEventInfo(event, CL_EVENT_COMMAND_TYPE, sizeof(type), &type, NULL);
    clGetEventInfo(event, CL_EVENT_COMMAND_QUEUE, sizeof(q), &q, &size);
    cl_int a = clGetEventProfilingInfo(event, CL_PROFILING_COMMAND_START, sizeof(start), &start, NULL),
           b = clGetEventProfilingInfo(event, CL_PROFILING_COMMAND_END, sizeof(end), &end, NULL);
    printf("%s: status %d type %x queue %d %d times %d %d %d release %d\n", name, status, type, q == queue, (int)size, a, b, end >= start,
           clReleaseEvent(event));
}

static cl_program build(const char *text)
{
    cl_int error = -1;
    cl_build_status status = 5;
    size_t length = strlen(text), size = 0;
    cl_program program = clCreateProgramWithSource(context, 1, &text, &length, &error);
    printf("program %d %d", program != NULL, error);
    printf(" build %d", clBuildProgram(program, 1, &device, NULL, NULL, NULL));
    printf(" status %d", clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_STATUS, sizeof(status), &status, NULL));
    printf(" %d", status);
    clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, 0, NULL, &size);
    printf(" log %d\n", size > 1);
    return program;
}

static volatile int events_done, event_status = 99;
static void event_done(cl_event event, cl_int status, void *user)
{
    event_status = status;
    events_done += event && *(cl_event *)user == event;
}

int main(void)
{
    cl_platform_id platform = NULL;
    cl_uint n = 0, count = 0;
    cl_int error = -1;
    size_t size = 0;
    printf("platforms %d", clGetPlatformIDs(1, &platform, &n));
    printf(" %d %d\n", (int)n, platform != NULL);
    printf("nothing asked %d %d\n", clGetPlatformIDs(0, NULL, NULL), clGetDeviceIDs(platform, CL_DEVICE_TYPE_ALL, 0, NULL, NULL));
    printf("devices %d", clGetDeviceIDs(platform, CL_DEVICE_TYPE_ALL, 1, &device, &n));
    printf(" %d %d\n", n > 0, device != NULL);
    printf("accelerators %d\n", clGetDeviceIDs(platform, CL_DEVICE_TYPE_ACCELERATOR, 1, &(cl_device_id){NULL}, NULL));
    if (!device) return 0;
    questions(platform);

    cl_context_properties properties[] = {CL_CONTEXT_PLATFORM, (cl_context_properties)platform, 0}, back[8] = {0};
    context = clCreateContext(properties, 1, &device, message, NULL, &error);
    printf("context %d %d\n", context != NULL, error);
    cl_device_id same = NULL;
    clGetContextInfo(context, CL_CONTEXT_REFERENCE_COUNT, sizeof(count), &count, NULL);
    printf("references %d", (int)count);
    clRetainContext(context);
    clGetContextInfo(context, CL_CONTEXT_REFERENCE_COUNT, sizeof(count), &count, NULL);
    printf(" %d release %d\n", (int)count, clReleaseContext(context));
    clGetContextInfo(context, CL_CONTEXT_DEVICES, sizeof(same), &same, &size);
    printf("its device %d %d\n", same == device, (int)size);
    clGetContextInfo(context, CL_CONTEXT_PROPERTIES, sizeof(back), back, &size);
    printf("its properties %d %d %d\n", (int)size, back[0] == CL_CONTEXT_PLATFORM, back[1] == (cl_context_properties)platform);
    queue = clCreateCommandQueue(context, device, CL_QUEUE_PROFILING_ENABLE, &error);
    cl_context its = NULL;
    cl_command_queue_properties how = 0;
    clGetCommandQueueInfo(queue, CL_QUEUE_CONTEXT, sizeof(its), &its, NULL);
    clGetCommandQueueInfo(queue, CL_QUEUE_PROPERTIES, sizeof(how), &how, NULL);
    printf("queue %d %d context %d properties %d\n", queue != NULL, error, its == context, (int)how);

    cl_program program = build(source), broken = build("__kernel void bad( { no }\n");
    clReleaseProgram(broken);
    size_t lengths[1] = {0};
    clGetProgramInfo(program, CL_PROGRAM_SOURCE, 0, NULL, &size);
    printf("source %d", size == strlen(source) + 1);
    clGetProgramInfo(program, CL_PROGRAM_BINARY_SIZES, sizeof(lengths), lengths, &size);
    printf(" binary %d %d", lengths[0] > 0, (int)size);
    unsigned char *binary = calloc(1, lengths[0] + 1), *list[1] = {binary};
    printf(" got %d", clGetProgramInfo(program, CL_PROGRAM_BINARIES, sizeof(list), list, &size));
    size_t filled = 0;
    for (size_t k = 0; k < lengths[0]; ++k) filled += binary[k] != 0;
    printf(" %d %d\n", filled > 0, (int)size);
    cl_int binary_status = -1;
    cl_program again = clCreateProgramWithBinary(context, 1, &device, lengths, (const unsigned char **)list, &binary_status, &error);
    printf("from its binary %d %d %d build %d\n", again != NULL, error, binary_status, clBuildProgram(again, 0, NULL, "", NULL, NULL));
    clReleaseProgram(again);

    cl_kernel kernels[4] = {NULL}, kernel = clCreateKernel(program, "change", &error);
    char name[40] = "";
    printf("kernel %d %d", kernel != NULL, error);
    clGetKernelInfo(kernel, CL_KERNEL_NUM_ARGS, sizeof(n), &n, NULL);
    clGetKernelInfo(kernel, CL_KERNEL_FUNCTION_NAME, sizeof(name), name, &size);
    printf(" %s %d arguments %d\n", name, (int)size, (int)n);
    cl_kernel none = clCreateKernel(program, "nowhere", &error);
    printf("no kernel %d %d\n", none != NULL, error);
    printf("all kernels %d", clCreateKernelsInProgram(program, 4, kernels, &n));
    printf(" %d %d %d\n", (int)n, kernels[0] != NULL, kernels[1] != NULL && kernels[1] != kernels[0]);
    clReleaseKernel(kernels[0]);
    clReleaseKernel(kernels[1]);
    printf("work group %d", clGetKernelWorkGroupInfo(kernel, device, CL_KERNEL_WORK_GROUP_SIZE, sizeof(size), &size, NULL));
    printf(" %d\n", size > 0);

    float in[64], out[64];
    for (int k = 0; k < 64; ++k) in[k] = (float)k;
    cl_mem a = clCreateBuffer(context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, sizeof(in), in, &error);
    printf("buffer %d %d", a != NULL, error);
    cl_mem b = clCreateBuffer(context, CL_MEM_READ_WRITE, sizeof(out), NULL, &error);
    printf(" %d %d", b != NULL, error);
    cl_mem_flags flags = 0;
    clGetMemObjectInfo(a, CL_MEM_SIZE, sizeof(size), &size, NULL);
    clGetMemObjectInfo(a, CL_MEM_FLAGS, sizeof(flags), &flags, NULL);
    printf(" size %d flags %d\n", (int)size, (int)flags);
    cl_mem empty = clCreateBuffer(context, CL_MEM_READ_WRITE, 0, NULL, &error);
    printf("empty buffer %d %d\n", empty != NULL, error);
    int add = 3;
    struct { int by; float times; } h = {4, 2};
    printf("arguments %d", clSetKernelArg(kernel, 0, sizeof(a), &a));
    printf(" %d", clSetKernelArg(kernel, 1, sizeof(b), &b));
    printf(" %d", clSetKernelArg(kernel, 2, sizeof(add), &add));
    printf(" %d", clSetKernelArg(kernel, 3, sizeof(h), &h));
    printf(" %d", clSetKernelArg(kernel, 4, 4 * sizeof(float), NULL));
    printf(" out of range %d\n", clSetKernelArg(kernel, 5, sizeof(add), &add));
    size_t global = 64, local = 4;
    cl_event event = NULL, second = NULL;
    printf("run %d", clEnqueueNDRangeKernel(queue, kernel, 1, NULL, &global, &local, 0, NULL, &event));
    printf(" read %d", clEnqueueReadBuffer(queue, b, CL_FALSE, 0, sizeof(out), out, 1, &event, &second));
    printf(" wait %d", clWaitForEvents(1, &second));
    printf(" result %g %g %g\n", out[0], out[1], out[63]);
    cl_int (*when)(cl_event, cl_int, void (*)(cl_event, cl_int, void *), void *) = dlsym(RTLD_DEFAULT, "clSetEventCallback"); /* 10.7 */
    printf("event callback %d", when(second, CL_COMPLETE, event_done, &second));
    for (int k = 0; k < 200 && !events_done; ++k) usleep(10000);
    printf(" called %d status %d\n", events_done, event_status);
    event_facts("kernel", event);
    event_facts("read", second);

    float *seen = clEnqueueMapBuffer(queue, b, CL_TRUE, CL_MAP_READ | CL_MAP_WRITE, 16, 32, 0, NULL, &event, &error);
    printf("map %d %d values %g %g\n", seen != NULL, error, seen[0], seen[7]);
    clFinish(queue);
    event_facts("map", event);
    seen[0] = 100;
    seen[7] = 107;
    printf("unmap %d", clEnqueueUnmapMemObject(queue, b, seen, 0, NULL, NULL));
    printf(" copy %d", clEnqueueCopyBuffer(queue, b, b, 16, 128, 32, 0, NULL, NULL));
    printf(" barrier %d finish %d", clEnqueueBarrier(queue), clFinish(queue));
    clEnqueueReadBuffer(queue, b, CL_TRUE, 0, sizeof(out), out, 0, NULL, NULL);
    printf(" values %g %g %g %g %g\n", out[3], out[4], out[11], out[32], out[39]);
    float own[4] = {1, 2, 3, 4};
    cl_mem borrowed = clCreateBuffer(context, CL_MEM_READ_WRITE | CL_MEM_USE_HOST_PTR, sizeof(own), own, &error);
    void *pointer = NULL;
    clGetMemObjectInfo(borrowed, CL_MEM_HOST_PTR, sizeof(pointer), &pointer, &size);
    printf("borrowed %d pointer %d %d\n", error, pointer == own, (int)size);
    float five = 5;
    clEnqueueWriteBuffer(queue, borrowed, CL_TRUE, 4, 4, &five, 0, NULL, NULL);
    seen = clEnqueueMapBuffer(queue, borrowed, CL_TRUE, CL_MAP_READ, 0, sizeof(own), 0, NULL, NULL, &error);
    printf("mapped in place %d %g %g\n", seen == own, seen[1], seen[3]);
    clEnqueueUnmapMemObject(queue, borrowed, seen, 0, NULL, NULL);
    clFinish(queue);
    printf("destructor %d", clSetMemObjectDestructorAPPLE(borrowed, destroyed, &gone));
    printf(" release %d", clReleaseMemObject(borrowed));
    printf(" called %d\n", gone);

    cl_kernel fill = clCreateKernel(program, "fill", &error);
    int value = 7, numbers[64];
    size_t square[2] = {5, 3}, from[2] = {1, 1};
    clSetKernelArg(fill, 0, sizeof(b), &b);
    clSetKernelArg(fill, 1, sizeof(value), &value);
    printf("two dimensions %d", clEnqueueNDRangeKernel(queue, fill, 2, NULL, square, NULL, 0, NULL, NULL));
    clEnqueueReadBuffer(queue, b, CL_TRUE, 0, sizeof(numbers), numbers, 0, NULL, NULL);
    printf(" %d %d %d", numbers[0], numbers[14], numbers[24]);
    value = 50;
    clSetKernelArg(fill, 1, sizeof(value), &value);
    printf(" with an offset %d", clEnqueueNDRangeKernel(queue, fill, 2, from, square, NULL, 0, NULL, NULL));
    clEnqueueReadBuffer(queue, b, CL_TRUE, 0, sizeof(numbers), numbers, 0, NULL, NULL);
    printf(" %d %d %d\n", numbers[0], numbers[11], numbers[35]);
    clReleaseKernel(fill);

    cl_bool images = CL_FALSE;
    clGetDeviceInfo(device, CL_DEVICE_IMAGE_SUPPORT, sizeof(images), &images, NULL);
    cl_image_format format = {CL_RGBA, CL_UNORM_INT8}, formats[128];
    if (images) {
        unsigned char pixels[4][4][4], result[4][4][4];
        for (int k = 0; k < 64; ++k) ((unsigned char *)pixels)[k] = (unsigned char)(k * 3);
        printf("formats %d", clGetSupportedImageFormats(context, CL_MEM_READ_ONLY, CL_MEM_OBJECT_IMAGE2D, 128, formats, &n));
        int found = 0;
        for (cl_uint k = 0; k < n && k < 128; ++k)
            found |= formats[k].image_channel_order == CL_RGBA && formats[k].image_channel_data_type == CL_UNORM_INT8;
        printf(" %d\n", found);
        cl_mem x = clCreateImage2D(context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, &format, 4, 4, 0, pixels, &error);
        printf("image %d %d", x != NULL, error);
        cl_mem y = clCreateImage2D(context, CL_MEM_WRITE_ONLY, &format, 4, 4, 0, NULL, &error);
        clGetImageInfo(x, CL_IMAGE_WIDTH, sizeof(size), &size, NULL);
        printf(" width %d", (int)size);
        clGetImageInfo(x, CL_IMAGE_ELEMENT_SIZE, sizeof(size), &size, NULL);
        printf(" element %d\n", (int)size);
        cl_sampler sampler = clCreateSampler(context, CL_FALSE, CL_ADDRESS_CLAMP_TO_EDGE, CL_FILTER_NEAREST, &error);
        printf("sampler %d %d\n", sampler != NULL, error);
        cl_program turning = build(image_source);
        cl_kernel turn = clCreateKernel(turning, "turn", &error);
        printf("arguments %d", clSetKernelArg(turn, 0, sizeof(x), &x));
        printf(" %d", clSetKernelArg(turn, 1, sizeof(y), &y));
        printf(" %d", clSetKernelArg(turn, 2, sizeof(sampler), &sampler));
        size_t whole[3] = {4, 4, 1}, origin[3] = {0, 0, 0};
        printf(" run %d", clEnqueueNDRangeKernel(queue, turn, 2, NULL, whole, NULL, 0, NULL, NULL));
        printf(" read %d", clEnqueueReadImage(queue, y, CL_TRUE, origin, whole, 0, 0, result, 0, NULL, NULL));
        int right = 0;
        for (int k = 0; k < 16; ++k) right += !memcmp(result[k / 4][k % 4], pixels[k % 4][k / 4], 4);
        printf(" right %d\n", right);
        size_t row = 0, slice = 0, part[3] = {2, 2, 1}, corner[3] = {1, 1, 0};
        unsigned char *m = clEnqueueMapImage(queue, x, CL_TRUE, CL_MAP_READ, corner, part, &row, &slice, 0, NULL, NULL, &error);
        printf("map %d %d row %d values %d %d\n", m != NULL, error, row >= 8, !memcmp(m, pixels[1][1], 8), !memcmp(m + row, pixels[2][1], 8));
        clEnqueueUnmapMemObject(queue, x, m, 0, NULL, NULL);
        printf("to a buffer %d", clEnqueueCopyImageToBuffer(queue, x, b, origin, whole, 0, 0, NULL, NULL));
        clEnqueueReadBuffer(queue, b, CL_TRUE, 0, 64, result, 0, NULL, NULL);
        printf(" %d\n", !memcmp(result, pixels, 64));
        clReleaseKernel(turn);
        clReleaseProgram(turning);
        clReleaseSampler(sampler);
        clReleaseMemObject(x);
        clReleaseMemObject(y);
    }
    printf("extension %d %d\n", clGetExtensionFunctionAddress("clSetMemObjectDestructorAPPLE") != NULL, clGetExtensionFunctionAddress("clNothing") != NULL);
    const char *line = "__kernel void one(__global int *a) { *a = 1; }";
    cl_program later = clCreateProgramWithSource(context, 1, &line, NULL, &error);
    printf("build with a callback %d", clBuildProgram(later, 0, NULL, NULL, done, &built));
    for (int k = 0; k < 500 && !built; ++k) clFinish(queue), usleep(10000);
    printf(" called %d\n", built);
    clReleaseProgram(later);
    clReleaseMemObject(a);
    clReleaseMemObject(b);
    clReleaseKernel(kernel);
    clReleaseProgram(program);
    printf("release %d", clReleaseCommandQueue(queue));
    printf(" %d\n", clReleaseContext(context));
    printf("bad objects %d %d %d\n", clReleaseContext(NULL), clReleaseMemObject(NULL), clFinish(NULL));
    return 0;
}
