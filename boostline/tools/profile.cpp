// Plays matches without a window or a graphics chip, to see which code runs often. See profile.sh
#include "../src/game.h"
#include "../src/audio.h"
#include <GLES2/gl2.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>

// A graphics chip that does nothing
extern "C" {
void glAttachShader(GLuint program, GLuint shader) {  }
void glBindAttribLocation(GLuint program, GLuint index, const GLchar *name) {  }
void glBindBuffer(GLenum target, GLuint buffer) {  }
void glBindTexture(GLenum target, GLuint texture) {  }
void glBlendColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {  }
void glBlendFunc(GLenum sfactor, GLenum dfactor) {  }
void glBufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage) {  }
void glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void *data) {  }
void glClear(GLbitfield mask) {  }
void glClearColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {  }
void glCompileShader(GLuint shader) {  }
GLuint glCreateProgram(void) { return 1; }
GLuint glCreateShader(GLenum type) { return 1; }
void glCullFace(GLenum mode) {  }
void glDeleteShader(GLuint shader) {  }
void glDepthFunc(GLenum func) {  }
void glDepthMask(GLboolean flag) {  }
void glDepthRangef(GLfloat n, GLfloat f) {  }
void glDisable(GLenum cap) {  }
void glDisableVertexAttribArray(GLuint index) {  }
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices) {  }
void glEnable(GLenum cap) {  }
void glEnableVertexAttribArray(GLuint index) {  }
void glFinish(void) {  }
void glFrontFace(GLenum mode) {  }
void glGenBuffers(GLsizei n, GLuint *buffers) { for (int i = 0; i < n; i++) buffers[i] = i + 1; }
void glGenTextures(GLsizei n, GLuint *textures) { for (int i = 0; i < n; i++) textures[i] = i + 1; }
GLenum glGetError(void) { return 0; }
void glGetProgramiv(GLuint program, GLenum pname, GLint *params) { *params = 1; }
void glGetShaderInfoLog(GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *infoLog) {  }
void glGetShaderiv(GLuint shader, GLenum pname, GLint *params) { *params = 1; }
GLint glGetUniformLocation(GLuint program, const GLchar *name) { return 1; }
void glLinkProgram(GLuint program) {  }
void glPixelStorei(GLenum pname, GLint param) {  }
void glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {  }
void glShaderSource(GLuint shader, GLsizei count, const GLchar *const*string, const GLint *length) {  }
void glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels) {  }
void glTexParameteri(GLenum target, GLenum pname, GLint param) {  }
void glUniform2f(GLint location, GLfloat v0, GLfloat v1) {  }
void glUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) {  }
void glUniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3) {  }
void glUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat *value) {  }
void glUseProgram(GLuint program) {  }
void glVertexAttrib4f(GLuint index, GLfloat x, GLfloat y, GLfloat z, GLfloat w) {  }
void glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer) {  }
void glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {  }
}
static double ms() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int argc, char** argv) {
    static Game g;
    int64_t now = 1000000000;
    const int seconds = argc > 1 ? atoi(argv[1]) : 40;
    g.init("/tmp", now);
    if (!gfx::init(0)) return 1;
    double update = 0, draw = 0, sound = 0;
    int frames = 0;
    static float buf[1024];
    for (int size = 1; size <= MAX_CARS / 2; size++) for (int people = 1; people <= (size > 1 ? 2 : 1); people++) {
        cfg.v[S_TEAM_SIZE] = size - 1;
        cfg.v[S_BOT_SKILL] = size < BOT_SKILLS ? size : BOT_SKILLS - 1;
        const double u0 = update, d0 = draw, s0 = sound;
        g.screen = SC_NONE;
        g.start(M_MATCH);
        for (int i = 0; i < seconds * 60; i++) {
            now += 16666667;
            if (i % 40 == 0) input.push({now, uint16_t(i / 40 % 2 ? 23 : 19), false, float(i / 80 % 2)});
            const double a = ms();
            g.update(now);
            const double b = ms();
            if (i % 2 == 0) g.render(1280, 720);
            const double c = ms();
            audio::render(buf, 367, 44100, 2);
            sound += ms() - c; draw += c - b; update += b - a; frames++;
        }
        const int n = seconds * 60;
        printf("%dv%d, %d playing: update %.3f ms, drawing %.3f ms, sound %.3f ms\n", size, size, people, (update - u0) / n, (draw - d0) * 2 / n, (sound - s0) / n);
    }
    printf("per frame: update %.3f ms, drawing %.3f ms, sound %.3f ms\n", update / frames, draw * 2 / frames, sound / frames);
    fflush(stdout);
    exit(0);  // writes the profile
}
