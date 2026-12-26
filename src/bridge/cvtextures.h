#ifndef S32_CVTEXTURES_H
#define S32_CVTEXTURES_H

#include <CoreVideo/CoreVideo.h>
#include <OpenGL/OpenGL.h>

CVReturn s32_cv_cache_create(CFAllocatorRef allocator, CFDictionaryRef attributes, CGLContextObj ctx, CGLPixelFormatObj format,
                             CFDictionaryRef texture_attributes, CVOpenGLTextureCacheRef *out);
CVReturn s32_cv_texture_create(CFAllocatorRef allocator, CVOpenGLTextureCacheRef cache, CVImageBufferRef image,
                               CFDictionaryRef attributes, CVOpenGLTextureRef *out);

#ifdef S32_MGL
CFTypeRef s32_cv_names_create(void);
void s32_cv_texture_attach(CFTypeRef names, CGLContextObj host, CVPixelBufferRef image, CVOpenGLTextureRef texture);
GLuint s32_cv_texture_name(CVOpenGLTextureRef texture);
#endif

#endif
