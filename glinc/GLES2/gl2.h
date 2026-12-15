/* Minimal GLES2 declarations: SDK OpenGL-Registry submodule is not checked
 * out in this workspace; only symbols used by libnbt-sdk + this app.
 * Values are the standard Khronos assignments; link vs car libGLESv2. */
#ifndef MDECK_MIN_GL2_H
#define MDECK_MIN_GL2_H
#ifdef __cplusplus
extern "C" {
#endif
typedef unsigned int GLenum; typedef unsigned int GLuint; typedef int GLint;
typedef int GLsizei; typedef float GLfloat; typedef unsigned char GLboolean;
typedef unsigned char GLubyte; typedef unsigned int GLbitfield; typedef char GLchar;
#define GL_FALSE 0
#define GL_TRUE 1
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_LINEAR 0x2601
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_RGB 0x1907
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_TRIANGLE_STRIP 0x0005
void glClear(GLbitfield); void glClearColor(GLfloat,GLfloat,GLfloat,GLfloat);
const GLubyte* glGetString(GLenum); void glViewport(GLint,GLint,GLsizei,GLsizei);
GLuint glCreateShader(GLenum); void glShaderSource(GLuint,GLsizei,const GLchar*const*,const GLint*);
void glCompileShader(GLuint); GLuint glCreateProgram(void); void glAttachShader(GLuint,GLuint);
void glLinkProgram(GLuint); void glUseProgram(GLuint); void glGenTextures(GLsizei,GLuint*);
void glBindTexture(GLenum,GLuint); void glTexParameteri(GLenum,GLenum,GLint);
void glTexImage2D(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
GLint glGetAttribLocation(GLuint,const GLchar*); void glEnableVertexAttribArray(GLuint);
void glVertexAttribPointer(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*);
void glDrawArrays(GLenum,GLint,GLsizei);
void glGetShaderiv(GLuint,GLenum,GLint*); void glGetProgramiv(GLuint,GLenum,GLint*);
GLenum glGetError(void);
#ifdef __cplusplus
}
#endif
#endif
