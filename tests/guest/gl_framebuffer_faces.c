// sdk: 10.6
// glFramebufferTextureFaceEXT and glFramebufferTextureLayerEXT, the calls of GL_EXT_geometry_shader4 that need no geometry shader.
// The Metal layer leaves the extension out of its list, because it cannot run geometry shaders, but keeps these calls.
#include "gl_offscreen.h"

int main(void)
{
    GLuint cube, volume, framebuffer;
    unsigned char texels[4 * 4 * 4 * 4];
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    glGenTextures(1, &cube);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
    for (int k = 0; k < 6; ++k) glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + k, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glGenTextures(1, &volume);
    glBindTexture(GL_TEXTURE_3D, volume);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 4, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glGenFramebuffersEXT(1, &framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    for (int k = 0; k < 6; ++k) {
        glFramebufferTextureFaceEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, cube, 0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + k);
        GLenum error = glGetError(), status = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT);
        GLint face = -1, type = -1;
        glGetFramebufferAttachmentParameterivEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE_EXT, &type);
        glGetFramebufferAttachmentParameterivEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE_EXT,
                                                 &face);
        glClearColor(k / 5.0f, 1, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        printf("face %d: error %x status %x type %x face %x error %x\n", k, error, status, type, face, glGetError());
    }
    for (int k = 0; k < 4; ++k) {
        glFramebufferTextureLayerEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, volume, 0, k);
        glClearColor(0, k / 3.0f, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        printf("layer %d: status %x error %x\n", k, glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT), glGetError());
    }
    glFramebufferTextureFaceEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, 0, 0, GL_TEXTURE_CUBE_MAP_POSITIVE_X);
    printf("nothing attached: status %x error %x\n", glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT), glGetError());
    glFramebufferTextureFaceEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, cube, 0, GL_TEXTURE_2D);
    printf("wrong face: error %x\n", glGetError());
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    for (int k = 0; k < 6; ++k) {
        glGetTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X + k, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
        printf("face %d has %d %d %d\n", k, texels[0], texels[1], texels[2]);
    }
    glGetTexImage(GL_TEXTURE_3D, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    for (int k = 0; k < 4; ++k) printf("layer %d has %d %d %d\n", k, texels[64 * k], texels[64 * k + 1], texels[64 * k + 2]);
    printf("error %x\n", glGetError());
    offscreen_close();
    return 0;
}
