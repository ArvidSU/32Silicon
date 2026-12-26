// sdk: 10.6
// framework: OpenCL
// framework: OpenGL
// framework: GLUT
#include <GLUT/glut.h>
#include <OpenCL/opencl.h>
#include <OpenGL/OpenGL.h>
#include <stdio.h>

/* either OpenCL reaches the objects of OpenGL or the context for it cannot be made */
int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE);
    glutCreateWindow("sharing");
    cl_int error = 1;
    cl_context_properties properties[] = {CL_CONTEXT_PROPERTY_USE_CGL_SHAREGROUP_APPLE,
                                          (cl_context_properties)CGLGetShareGroup(CGLGetCurrentContext()), 0};
    cl_context context = clCreateContextFromType(properties, CL_DEVICE_TYPE_ALL, NULL, NULL, &error);
    printf("a context or an error %d\n", context ? error == 0 : error < 0);
    if (context) clReleaseContext(context);
    return 0;
}
