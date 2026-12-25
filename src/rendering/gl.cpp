#include "studworks/gl.hpp"

namespace studworks {

#define LOAD(name)                                                     \
    name = reinterpret_cast<decltype(name)>(get_proc(#name));          \
    if (!name) {                                                       \
        missing = #name;                                               \
    }

void (*glViewport)(GLint, GLint, GLsizei, GLsizei) = nullptr;
void (*glClearColor)(GLfloat, GLfloat, GLfloat, GLfloat) = nullptr;
void (*glClear)(GLbitfield) = nullptr;
void (*glEnable)(GLenum) = nullptr;
void (*glDisable)(GLenum) = nullptr;
void (*glDepthFunc)(GLenum) = nullptr;
void (*glBlendFunc)(GLenum, GLenum) = nullptr;
void (*glDepthMask)(GLboolean) = nullptr;
GLuint (*glCreateShader)(GLenum) = nullptr;
void (*glShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*) = nullptr;
void (*glCompileShader)(GLuint) = nullptr;
void (*glGetShaderiv)(GLuint, GLenum, GLint*) = nullptr;
void (*glGetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*) = nullptr;
GLuint (*glCreateProgram)() = nullptr;
void (*glAttachShader)(GLuint, GLuint) = nullptr;
void (*glLinkProgram)(GLuint) = nullptr;
void (*glGetProgramiv)(GLuint, GLenum, GLint*) = nullptr;
void (*glGetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*) = nullptr;
void (*glDeleteShader)(GLuint) = nullptr;
void (*glDeleteProgram)(GLuint) = nullptr;
void (*glUseProgram)(GLuint) = nullptr;
GLint (*glGetUniformLocation)(GLuint, const GLchar*) = nullptr;
void (*glUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*) = nullptr;
void (*glUniform4fv)(GLint, GLsizei, const GLfloat*) = nullptr;
void (*glUniform3fv)(GLint, GLsizei, const GLfloat*) = nullptr;
void (*glUniform1i)(GLint, GLint) = nullptr;
void (*glGenBuffers)(GLsizei, GLuint*) = nullptr;
void (*glBindBuffer)(GLenum, GLuint) = nullptr;
void (*glBufferData)(GLenum, GLsizeiptr, const void*, GLenum) = nullptr;
void (*glDeleteBuffers)(GLsizei, const GLuint*) = nullptr;
void (*glGenVertexArrays)(GLsizei, GLuint*) = nullptr;
void (*glBindVertexArray)(GLuint) = nullptr;
void (*glDeleteVertexArrays)(GLsizei, const GLuint*) = nullptr;
void (*glEnableVertexAttribArray)(GLuint) = nullptr;
void (*glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) = nullptr;
void (*glDrawArrays)(GLenum, GLint, GLsizei) = nullptr;
void (*glDrawElements)(GLenum, GLsizei, GLenum, const void*) = nullptr;
void (*glGenTextures)(GLsizei, GLuint*) = nullptr;
void (*glBindTexture)(GLenum, GLuint) = nullptr;
void (*glTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) = nullptr;
void (*glTexParameteri)(GLenum, GLenum, GLint) = nullptr;
void (*glDeleteTextures)(GLsizei, const GLuint*) = nullptr;
void (*glActiveTexture)(GLenum) = nullptr;
void (*glGenFramebuffers)(GLsizei, GLuint*) = nullptr;
void (*glBindFramebuffer)(GLenum, GLuint) = nullptr;
void (*glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint) = nullptr;
void (*glGenRenderbuffers)(GLsizei, GLuint*) = nullptr;
void (*glBindRenderbuffer)(GLenum, GLuint) = nullptr;
void (*glRenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei) = nullptr;
void (*glFramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint) = nullptr;
GLenum (*glCheckFramebufferStatus)(GLenum) = nullptr;
void (*glDeleteFramebuffers)(GLsizei, const GLuint*) = nullptr;
void (*glDeleteRenderbuffers)(GLsizei, const GLuint*) = nullptr;
GLenum (*glGetError)() = nullptr;
void (*glGetIntegerv)(GLenum, GLint*) = nullptr;
void (*glReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*) = nullptr;

namespace {
unsigned default_framebuffer = 0;
unsigned default_renderbuffer = 0;
}

namespace {
const char* missing = nullptr;
}

bool load_gl(GlGetProc get_proc) {
    missing = nullptr;
    LOAD(glViewport);
    LOAD(glClearColor);
    LOAD(glClear);
    LOAD(glEnable);
    LOAD(glDisable);
    LOAD(glDepthFunc);
    LOAD(glBlendFunc);
    LOAD(glDepthMask);
    LOAD(glCreateShader);
    LOAD(glShaderSource);
    LOAD(glCompileShader);
    LOAD(glGetShaderiv);
    LOAD(glGetShaderInfoLog);
    LOAD(glCreateProgram);
    LOAD(glAttachShader);
    LOAD(glLinkProgram);
    LOAD(glGetProgramiv);
    LOAD(glGetProgramInfoLog);
    LOAD(glDeleteShader);
    LOAD(glDeleteProgram);
    LOAD(glUseProgram);
    LOAD(glGetUniformLocation);
    LOAD(glUniformMatrix4fv);
    LOAD(glUniform4fv);
    LOAD(glUniform3fv);
    LOAD(glUniform1i);
    LOAD(glGenBuffers);
    LOAD(glBindBuffer);
    LOAD(glBufferData);
    LOAD(glDeleteBuffers);
    LOAD(glGenVertexArrays);
    LOAD(glBindVertexArray);
    LOAD(glDeleteVertexArrays);
    LOAD(glEnableVertexAttribArray);
    LOAD(glVertexAttribPointer);
    LOAD(glDrawArrays);
    LOAD(glDrawElements);
    LOAD(glGenTextures);
    LOAD(glBindTexture);
    LOAD(glTexImage2D);
    LOAD(glTexParameteri);
    LOAD(glDeleteTextures);
    LOAD(glActiveTexture);
    LOAD(glGenFramebuffers);
    LOAD(glBindFramebuffer);
    LOAD(glFramebufferTexture2D);
    LOAD(glGenRenderbuffers);
    LOAD(glBindRenderbuffer);
    LOAD(glRenderbufferStorage);
    LOAD(glFramebufferRenderbuffer);
    LOAD(glCheckFramebufferStatus);
    LOAD(glDeleteFramebuffers);
    LOAD(glDeleteRenderbuffers);
    LOAD(glGetError);
    LOAD(glGetIntegerv);
    LOAD(glReadPixels);
    if (missing != nullptr) {
        return false;
    }
    GLint bound = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
    default_framebuffer = bound > 0 ? static_cast<unsigned>(bound) : 0;
    GLint renderbuffer = 0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);
    default_renderbuffer = renderbuffer > 0 ? static_cast<unsigned>(renderbuffer) : 0;
    return true;
}

unsigned gl_default_framebuffer() { return default_framebuffer; }

void gl_capture_default_framebuffer() {
    GLint bound = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
    if (bound >= 0) {
        default_framebuffer = static_cast<unsigned>(bound);
    }
    GLint renderbuffer = 0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);
    if (renderbuffer > 0) {
        default_renderbuffer = static_cast<unsigned>(renderbuffer);
    }
}

void gl_bind_default_framebuffer() { glBindFramebuffer(GL_FRAMEBUFFER, default_framebuffer); }

void gl_bind_default_renderbuffer() {
    if (default_renderbuffer != 0) {
        glBindRenderbuffer(GL_RENDERBUFFER, default_renderbuffer);
    }
}

const char* gl_error_string() { return missing ? missing : ""; }

std::string gl_shader_source(const char* body) {
#ifdef STUDWORKS_GLES
    return std::string("#version 300 es\nprecision highp float;\nprecision highp int;\n") + body;
#else
    return std::string("#version 330 core\n") + body;
#endif
}

}  // namespace studworks
