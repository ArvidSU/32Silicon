// sdk: 10.6
// framework: OpenCL
// framework: OpenGL
// Counts, copies, volumes, events and shared OpenGL objects in OpenCL.
#include <OpenCL/opencl.h>
#include <OpenCL/cl_gl.h>
#include <OpenCL/cl_gl_ext.h>
#include <OpenCL/cl_ext.h>
#include "gl_offscreen.h"

static const char *source = "__kernel void one(__global int *out) { out[0] = 41 + 1; }\n"
                            "__kernel void twice(__global float *v) { v[get_global_id(0)] *= 2.0f; }\n";
static cl_context context;
static cl_command_queue queue;

static void native(void *arguments)
{
    int **at = arguments;
    **at = 7;
}

static void counts(cl_mem memory, cl_sampler sampler, cl_program program, cl_kernel kernel, cl_event event)
{
    cl_uint before, after;
#define COUNT(name, retain, release, kind, object, question)                                                                     \
    clGet##kind##Info(object, question, 4, &before, NULL), printf(#name " %d", retain(object));          \
    clGet##kind##Info(object, question, 4, &after, NULL), printf(" %d\n", (int)(after - before)), release(object)
    COUNT(MemObject, clRetainMemObject, clReleaseMemObject, MemObject, memory, CL_MEM_REFERENCE_COUNT);
    COUNT(Sampler, clRetainSampler, clReleaseSampler, Sampler, sampler, CL_SAMPLER_REFERENCE_COUNT);
    COUNT(Program, clRetainProgram, clReleaseProgram, Program, program, CL_PROGRAM_REFERENCE_COUNT);
    COUNT(Kernel, clRetainKernel, clReleaseKernel, Kernel, kernel, CL_KERNEL_REFERENCE_COUNT);
    COUNT(Event, clRetainEvent, clReleaseEvent, Event, event, CL_EVENT_REFERENCE_COUNT);
    COUNT(CommandQueue, clRetainCommandQueue, clReleaseCommandQueue, CommandQueue, queue, CL_QUEUE_REFERENCE_COUNT);
}

int main(void)
{
    if (!offscreen_open(16, 16, 0, 0)) return 1;
    CGLContextObj gl = CGLGetCurrentContext();
    cl_context_properties shared[] = {CL_CONTEXT_PROPERTY_USE_CGL_SHAREGROUP_APPLE, (cl_context_properties)CGLGetShareGroup(gl), 0};
    cl_int error = 0;
    cl_device_id device;
    cl_uint n = 0;
    context = clCreateContext(shared, 0, NULL, clLogMessagesToSystemLogAPPLE, NULL, &error);
    int sharing = context != NULL;
    if (!sharing) {
        cl_platform_id platform;
        clGetPlatformIDs(1, &platform, NULL);
        if (clGetDeviceIDs(platform, CL_DEVICE_TYPE_ALL, 1, &device, &n)) return 1;
        context = clCreateContext(NULL, 1, &device, NULL, NULL, &error);
    } else {
        clGetContextInfo(context, CL_CONTEXT_DEVICES, sizeof(device), &device, NULL);
    }
    printf("a context %d\n", error);
    queue = clCreateCommandQueue(context, device, 0, &error);
    cl_mem buffer = clCreateBuffer(context, CL_MEM_READ_WRITE, 256, NULL, &error);
    cl_program program = clCreateProgramWithSource(context, 1, &source, NULL, &error);
    clBuildProgram(program, 0, NULL, NULL, NULL, NULL);
    cl_kernel one = clCreateKernel(program, "one", &error), twice = clCreateKernel(program, "twice", &error);
    int number = 0;
    cl_event event = NULL, mark = NULL;
    clSetKernelArg(one, 0, sizeof(buffer), &buffer);
    printf("clEnqueueTask %d", clEnqueueTask(queue, one, 0, NULL, &event));
    printf(" clEnqueueWaitForEvents %d", clEnqueueWaitForEvents(queue, 1, &event));
    printf(" clEnqueueMarker %d", clEnqueueMarker(queue, &mark));
    printf(" clFlush %d", clFlush(queue));
    clEnqueueReadBuffer(queue, buffer, CL_TRUE, 0, 4, &number, 0, NULL, NULL), printf(" %d\n", number);

    cl_image_format format = {CL_RGBA, CL_UNORM_INT8};
    cl_uchar bytes[256], back[256] = {0};
    for (int k = 0; k < 256; ++k) bytes[k] = (cl_uchar)k;
    cl_mem in = clCreateImage2D(context, CL_MEM_READ_WRITE, &format, 4, 4, 0, NULL, &error), out = clCreateImage2D(context, CL_MEM_READ_WRITE, &format, 4, 4, 0, NULL, &error);
    size_t zero[3] = {0}, four[3] = {4, 4, 1}, at[3] = {1, 1, 0}, two[3] = {2, 2, 1};
    printf("clEnqueueWriteImage %d", clEnqueueWriteImage(queue, in, CL_TRUE, zero, four, 0, 0, bytes, 0, NULL, NULL));
    clEnqueueWriteImage(queue, out, CL_TRUE, zero, four, 0, 0, bytes + 100, 0, NULL, NULL);
    printf(" clEnqueueCopyImage %d", clEnqueueCopyImage(queue, in, out, zero, at, two, 0, NULL, NULL));
    clEnqueueReadImage(queue, out, CL_TRUE, zero, four, 0, 0, back, 0, NULL, NULL), printf(" %d %d %d\n", back[0], back[20], back[24]);
    clEnqueueWriteBuffer(queue, buffer, CL_TRUE, 0, 64, bytes + 10, 0, NULL, NULL);
    printf("clEnqueueCopyBufferToImage %d", clEnqueueCopyBufferToImage(queue, buffer, out, 0, zero, four, 0, NULL, NULL));
    clEnqueueReadImage(queue, out, CL_TRUE, zero, four, 0, 0, back, 0, NULL, NULL), printf(" %d %d\n", back[0], back[63]);
    cl_mem volume = clCreateImage3D(context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, &format, 4, 4, 4, 0, 0, bytes, &error);
    size_t depth = 0, last[3] = {3, 3, 3}, single[3] = {1, 1, 1};
    clGetImageInfo(volume, CL_IMAGE_DEPTH, sizeof(depth), &depth, NULL);
    clEnqueueReadImage(queue, volume, CL_TRUE, last, single, 0, 0, back, 0, NULL, NULL);
    printf("clCreateImage3D %d %d %d %d\n", error, (int)depth, back[0], back[3]);
    cl_sampler sampler = clCreateSampler(context, CL_TRUE, CL_ADDRESS_REPEAT, CL_FILTER_LINEAR, &error);
    cl_uint mode = 0;
    size_t size = 0;
    printf("clGetSamplerInfo %d", clGetSamplerInfo(sampler, CL_SAMPLER_ADDRESSING_MODE, 4, &mode, &size)), printf(" %x %d\n", mode, (int)size);
    counts(buffer, sampler, program, one, event);
    cl_command_queue_properties old = 99;
    error = clSetCommandQueueProperty(queue, CL_QUEUE_PROFILING_ENABLE, CL_TRUE, &old), printf("clSetCommandQueueProperty %d\n", error == 0 || error < 0);
    cl_device_exec_capabilities can = 0;
    clGetDeviceInfo(device, CL_DEVICE_EXECUTION_CAPABILITIES, sizeof(can), &can, NULL);
    int here = 0, *place = &here;
    error = clEnqueueNativeKernel(queue, native, &place, sizeof(place), 0, NULL, NULL, 0, NULL, NULL), clFinish(queue);
    printf("clEnqueueNativeKernel %d\n", can & CL_EXEC_NATIVE_KERNEL ? error == 0 && here == 7 : error < 0 && here == 0);
    printf("clUnloadCompiler %d\n", clUnloadCompiler());
    clLogMessagesToStdoutAPPLE("to stdout", NULL, 0, NULL), fflush(stdout);
    clLogMessagesToStderrAPPLE("to stderr", NULL, 0, NULL);

    if (sharing) {
        GLuint name, texture, render;
        GLfloat values[4] = {1, 2, 3, 4};
        glGenBuffers(1, &name), glBindBuffer(GL_ARRAY_BUFFER, name), glBufferData(GL_ARRAY_BUFFER, 16, values, GL_STATIC_DRAW);
        glGenTextures(1, &texture), glBindTexture(GL_TEXTURE_2D, texture), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes);
        glGenRenderbuffers(1, &render), glBindRenderbuffer(GL_RENDERBUFFER, render), glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 4, 4);
        glFinish();
        cl_mem b = clCreateFromGLBuffer(context, CL_MEM_READ_WRITE, name, &error);
        printf("clCreateFromGLBuffer %d", error);
        cl_gl_object_type type = 0;
        GLuint found = 0;
        printf(" clGetGLObjectInfo %d", b ? clGetGLObjectInfo(b, &type, &found) : 0), printf(" %x %d\n", type, found == name);
        size_t all = 4;
        clSetKernelArg(twice, 0, sizeof(b), &b);
        printf("clEnqueueAcquireGLObjects %d", clEnqueueAcquireGLObjects(queue, 1, &b, 0, NULL, NULL));
        clEnqueueNDRangeKernel(queue, twice, 1, NULL, &all, NULL, 0, NULL, NULL);
        printf(" clEnqueueReleaseGLObjects %d", clEnqueueReleaseGLObjects(queue, 1, &b, 0, NULL, NULL));
        clFinish(queue);
        glGetBufferSubData(GL_ARRAY_BUFFER, 0, 16, values), printf(" %g %g %g %g\n", values[0], values[1], values[2], values[3]);
        cl_mem t = clCreateFromGLTexture2D(context, CL_MEM_READ_ONLY, GL_TEXTURE_2D, 0, texture, &error);
        GLenum target = 0;
        printf("clCreateFromGLTexture2D %d", error), printf(" clGetGLTextureInfo %d", t ? clGetGLTextureInfo(t, CL_GL_TEXTURE_TARGET, 4, &target, NULL) : 0), printf(" %x\n", target);
        cl_mem r = clCreateFromGLRenderbuffer(context, CL_MEM_READ_WRITE, render, &error);
        printf("clCreateFromGLRenderbuffer %d\n", error);
        clCreateFromGLTexture3D(context, CL_MEM_READ_ONLY, GL_TEXTURE_3D, 0, 9999, &error), printf("clCreateFromGLTexture3D of nothing %d\n", error != 0);
        cl_device_id found_device = NULL;
        printf("clGetGLContextInfoAPPLE %d", clGetGLContextInfoAPPLE(context, gl, CL_CGL_DEVICE_FOR_CURRENT_VIRTUAL_SCREEN_APPLE, sizeof(found_device), &found_device, NULL));
        printf(" %d\n", found_device != NULL);
        if (b) clReleaseMemObject(b);
        if (t) clReleaseMemObject(t);
        if (r) clReleaseMemObject(r);
    } else {
        printf("nothing is shared\n");
    }
    clReleaseContext(context);
    offscreen_close();
    return 0;
}
