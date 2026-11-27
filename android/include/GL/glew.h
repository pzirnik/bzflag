/* Minimal GLEW stand-in for the Android/Quest build.
 *
 * On Android, OpenGL 1.x/2.x is provided by gl4es (libGL.so), which exports
 * every function directly, so no extension loading is needed. The GLEW_*
 * capability flags below reflect what gl4es offers on top of GLES2/3.
 */
#ifndef BZF_ANDROID_GLEW_H
#define BZF_ANDROID_GLEW_H

#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES 1
#endif
#include <GL/gl.h>
#include <GL/glext.h>
#include <GL/glu.h>          /* real GLEW pulls this in too */

#define GLEW_OK                   0
#define GLEW_ERROR_NO_GLX_DISPLAY 4

static inline GLenum glewInit(void) { return GLEW_OK; }
static inline const GLubyte* glewGetErrorString(GLenum err)
{
    (void)err;
    return (const GLubyte*)"no error (GLEW stub)";
}

#define GLEW_VERSION_1_4                    1
#define GLEW_EXT_texture_edge_clamp         1
#define GLEW_ARB_texture_non_power_of_two   1
#define GLEW_EXT_texture_filter_anisotropic 1
#define GLEW_ARB_framebuffer_object         1

#endif
