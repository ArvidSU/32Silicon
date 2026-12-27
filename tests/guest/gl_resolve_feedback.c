// sdk: 10.6
// A multisampled scene that is drawn from its own last resolved picture and then resolved over it, as HDR games do.
#include <stdlib.h>
#include "gl_offscreen.h"

enum { SIZE = 1024 };
static unsigned image[SIZE * SIZE], got[SIZE * SIZE];

int main(void)
{
    GLuint framebuffers[2], buffer, texture;
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    for (int y = 0; y < SIZE; ++y)
        for (int x = 0; x < SIZE; ++x) image[y * SIZE + x] = 0xff000000u | (unsigned)(x & 255) | (unsigned)(y & 255) << 8 | (unsigned)((x >> 8) + (y >> 8) * 16) << 16;
    glGenFramebuffersEXT(2, framebuffers);
    glGenRenderbuffersEXT(1, &buffer);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_INT_8_8_8_8_REV, image);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers[1]);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers[0]);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, buffer);
    glRenderbufferStorageMultisampleEXT(GL_RENDERBUFFER_EXT, 4, GL_RGBA8, SIZE, SIZE);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, buffer);
    printf("framebuffer %x\n", glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT));
    glViewport(0, 0, SIZE, SIZE);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    for (int step = 1; step <= 6; ++step) {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers[0]);
        glBegin(GL_QUADS); // turned by half a circle, so every tile reads a tile far away
        glTexCoord2f(1, 1); glVertex2f(-1, -1);
        glTexCoord2f(0, 1); glVertex2f(1, -1);
        glTexCoord2f(0, 0); glVertex2f(1, 1);
        glTexCoord2f(1, 0); glVertex2f(-1, 1);
        glEnd();
        glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, framebuffers[0]);
        glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, framebuffers[1]);
        glBlitFramebufferEXT(0, 0, SIZE, SIZE, 0, 0, SIZE, SIZE, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffers[1]);
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_INT_8_8_8_8_REV, got);
    int wrong = 0;
    for (int k = 0; k < SIZE * SIZE; ++k) wrong += got[k] != image[k];
    printf("after six half turns: %d wrong pixels, error %x\n", wrong, glGetError());
    return 0;
}
