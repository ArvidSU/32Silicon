// sdk: 10.6
// framework: OpenCL
/* what OpenCL 1.1 added in Mac OS X 10.7 */
#include <OpenCL/opencl.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef struct { size_t origin, size; } part;
static int gone;
static void destroyed(cl_mem memory, void *user) { gone += memory != NULL && user == &gone; }

int main(void)
{
    cl_mem (*sub_buffer)(cl_mem, cl_mem_flags, cl_uint, const void *, cl_int *) = dlsym(RTLD_DEFAULT, "clCreateSubBuffer");
    cl_event (*user_event)(cl_context, cl_int *) = dlsym(RTLD_DEFAULT, "clCreateUserEvent");
    cl_int (*set_status)(cl_event, cl_int) = dlsym(RTLD_DEFAULT, "clSetUserEventStatus");
    cl_int (*when_gone)(cl_mem, void (*)(cl_mem, void *), void *) = dlsym(RTLD_DEFAULT, "clSetMemObjectDestructorCallback");
    cl_int (*read_rect)(cl_command_queue, cl_mem, cl_bool, const size_t *, const size_t *, const size_t *, size_t, size_t, size_t, size_t, void *,
                        cl_uint, const cl_event *, cl_event *) = dlsym(RTLD_DEFAULT, "clEnqueueReadBufferRect");
    cl_int (*write_rect)(cl_command_queue, cl_mem, cl_bool, const size_t *, const size_t *, const size_t *, size_t, size_t, size_t, size_t, const void *,
                         cl_uint, const cl_event *, cl_event *) = dlsym(RTLD_DEFAULT, "clEnqueueWriteBufferRect");
    cl_int (*copy_rect)(cl_command_queue, cl_mem, cl_mem, const size_t *, const size_t *, const size_t *, size_t, size_t, size_t, size_t,
                        cl_uint, const cl_event *, cl_event *) = dlsym(RTLD_DEFAULT, "clEnqueueCopyBufferRect");
    setvbuf(stdout, NULL, _IONBF, 0);
    cl_device_id device = NULL;
    cl_int error = -1;
    clGetDeviceIDs(NULL, CL_DEVICE_TYPE_ALL, 1, &device, NULL);
    cl_context context = clCreateContext(NULL, 1, &device, NULL, NULL, &error);
    cl_command_queue queue = clCreateCommandQueue(context, device, 0, &error);
    unsigned char data[8192], out[8192] = {0};
    for (int k = 0; k < 8192; ++k) data[k] = (unsigned char)(k % 251);
    cl_mem buffer = clCreateBuffer(context, CL_MEM_READ_WRITE | CL_MEM_COPY_HOST_PTR, sizeof(data), data, &error);
    part second = {4096, 1024}, outside = {4096, 8192};
    cl_mem sub = sub_buffer(buffer, CL_MEM_READ_ONLY, 0x1220, &second, &error);
    printf("part %d %d", sub != NULL, error);
    size_t size = 0, offset = 0;
    cl_mem parent = NULL;
    clGetMemObjectInfo(sub, CL_MEM_SIZE, sizeof(size), &size, NULL);
    clGetMemObjectInfo(sub, 0x1108, sizeof(offset), &offset, NULL);
    clGetMemObjectInfo(sub, 0x1107, sizeof(parent), &parent, NULL);
    printf(" size %d offset %d parent %d", (int)size, (int)offset, parent == buffer);
    printf(" read %d", clEnqueueReadBuffer(queue, sub, CL_TRUE, 0, 1024, out, 0, NULL, NULL));
    printf(" right %d\n", !memcmp(out, data + 4096, 1024));
    cl_mem wrong = sub_buffer(buffer, CL_MEM_READ_ONLY, 0x1220, &outside, &error);
    printf("outside %d %d\n", wrong != NULL, error);

    size_t from[3] = {4, 2, 0}, to[3] = {0, 0, 0}, region[3] = {8, 3, 1};
    unsigned char few[24] = {0};
    printf("read a rectangle %d", read_rect(queue, buffer, CL_TRUE, from, to, region, 64, 0, 8, 0, few, 0, NULL, NULL));
    int right = 0;
    for (int k = 0; k < 24; ++k) right += few[k] == data[(k / 8 + 2) * 64 + 4 + k % 8];
    printf(" %d\n", right);
    for (int k = 0; k < 24; ++k) few[k] = (unsigned char)(200 + k);
    printf("write one %d", write_rect(queue, buffer, CL_TRUE, from, to, region, 64, 0, 8, 0, few, 0, NULL, NULL));
    size_t there[3] = {32, 10, 0};
    printf(" copy it %d", copy_rect(queue, buffer, buffer, from, there, region, 64, 0, 64, 0, 0, NULL, NULL));
    printf(" read %d", clEnqueueReadBuffer(queue, buffer, CL_TRUE, 0, sizeof(out), out, 0, NULL, NULL));
    right = 0;
    for (int k = 0; k < 24; ++k) right += out[(k / 8 + 2) * 64 + 4 + k % 8] == few[k] && out[(k / 8 + 10) * 64 + 32 + k % 8] == few[k];
    printf(" %d untouched %d\n", right, out[2 * 64 + 12] == data[2 * 64 + 12]);

    cl_event go = user_event(context, &error), done = NULL;
    printf("event %d %d", go != NULL, error);
    clEnqueueReadBuffer(queue, buffer, CL_FALSE, 0, 16, out, 1, &go, &done);
    cl_int status = -1;
    clGetEventInfo(done, CL_EVENT_COMMAND_EXECUTION_STATUS, sizeof(status), &status, NULL);
    printf(" waits %d", status > 0);
    printf(" set %d", set_status(go, CL_COMPLETE));
    printf(" done %d\n", clWaitForEvents(1, &done));
    printf("destructor %d", when_gone(sub, destroyed, &gone));
    clReleaseMemObject(sub);
    clReleaseMemObject(buffer);
    clFinish(queue);
    for (int k = 0; k < 200 && !gone; ++k) usleep(10000);
    printf(" called %d\n", gone);
    return 0;
}
