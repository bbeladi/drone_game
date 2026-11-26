#ifndef GL_UTIL_H
#define GL_UTIL_H

#include <glad/gl.h>

namespace glutil {

// Compiles and links a vertex+fragment program. Returns 0 on failure (errors go to stderr).
GLuint createProgram(const char* vertexSrc, const char* fragmentSrc);

}

#endif
