// SPDX-License-Identifier: GPL-2.0-or-later
// Isolated Android GLES 3 conformance check. No emulator or game data required.
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { Width = 64, Slots = 13, Pages = 3 };
static GLuint shader(GLenum type, const char *source) {
    GLuint id = glCreateShader(type);
    glShaderSource(id, 1, &source, NULL);
    glCompileShader(id);
    GLint ok;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    CHECK(ok);
    return id;
}

static void run(int mode, GLint stride, PFNGLBUFFERSTORAGEEXTPROC storage) {
    const GLenum target = GL_UNIFORM_BUFFER;
    GLuint buffers[2];
    GLsync fences[Pages] = {0};
    const int names = mode == 2 ? 2 : 1;
    const int bytes = Slots * stride;
    GLuint *base = NULL;
    glGenBuffers(names, buffers);
    for (int i = 0; i < names; i++) {
        glBindBuffer(target, buffers[i]);
        if (mode == Pages) {
            GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT_EXT | GL_MAP_COHERENT_BIT_EXT;
            storage(target, bytes * Pages, NULL, flags);
            base = glMapBufferRange(target, 0, bytes * Pages, flags);
            CHECK(base);
        } else {
            glBufferData(target, bytes, NULL, GL_STREAM_DRAW);
        }
    }
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    for (unsigned i = 0; i < Width * Width; i++) {
        unsigned wrap = i / Slots, slot = i % Slots, page = wrap % Pages;
        GLuint name = buffers[wrap % names];
        glBindBuffer(target, name);
        if (base && !slot && wrap) {
            unsigned prior = (wrap - 1) % Pages;
            fences[prior] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
            CHECK(fences[prior]);
            if (fences[page]) {
                GLenum ready = glClientWaitSync(fences[page], GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000ULL);
                CHECK(ready == GL_CONDITION_SATISFIED || ready == GL_ALREADY_SIGNALED);
                glDeleteSync(fences[page]);
                fences[page] = NULL;
            }
        }
        int offset = slot * stride + (base ? page * bytes : 0);
        GLuint *p = base ? base + offset / sizeof(GLuint) :
            glMapBufferRange(target, offset, 16, GL_MAP_WRITE_BIT | GL_MAP_FLUSH_EXPLICIT_BIT |
                ((!slot && wrap) ? GL_MAP_INVALIDATE_BUFFER_BIT : GL_MAP_UNSYNCHRONIZED_BIT));
        CHECK(p);
        p[0] = i & 255;
        p[1] = i >> 8;
        p[2] = mode;
        p[3] = 255;
        if (!base) {
            glFlushMappedBufferRange(target, 0, 16);
            CHECK(glUnmapBuffer(target));
        }
        glBindBufferRange(target, 0, name, offset, 16);
        glViewport(i % Width, i / Width, 1, 1);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    GLubyte pixels[Width * Width][4];
    glReadPixels(0, 0, Width, Width, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    CHECK(glGetError() == GL_NO_ERROR);
    for (unsigned i = 0; i < Width * Width; i++) {
        if (pixels[i][0] != (i & 255) || pixels[i][1] != (i >> 8) ||
            pixels[i][2] != mode || pixels[i][3] != 255) {
            printf("FAIL mode=%d pixel=%u got=%u,%u,%u,%u\n", mode, i,
                   pixels[i][0], pixels[i][1], pixels[i][2], pixels[i][3]);
            exit(1);
        }
    }
    if (base) CHECK(glUnmapBuffer(target));
    for (int i = 0; i < Pages; i++) if (fences[i]) glDeleteSync(fences[i]);
    glDeleteBuffers(names, buffers);
    CHECK(glGetError() == GL_NO_ERROR);
    printf("PASS mode=%d draws=%d wraps=%d\n", mode, Width * Width, (Width * Width - 1) / Slots);
}

int main(void) {
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHECK(eglInitialize(d, NULL, NULL));
    EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    EGLConfig config;
    EGLint count;
    CHECK(eglChooseConfig(d, attrs, &config, 1, &count) && count == 1);
    EGLint size[] = {EGL_WIDTH, Width, EGL_HEIGHT, Width, EGL_NONE};
    EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLSurface surface = eglCreatePbufferSurface(d, config, size);
    EGLContext context = eglCreateContext(d, config, EGL_NO_CONTEXT, version);
    CHECK(surface && context && eglMakeCurrent(d, surface, surface, context));
    glDisable(GL_DITHER);
    GLuint program = glCreateProgram();
    glAttachShader(program, shader(GL_VERTEX_SHADER, "#version 300 es\n"
        "void main(){gl_Position=vec4(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.,0.,1.);}"));
    glAttachShader(program, shader(GL_FRAGMENT_SHADER, "#version 300 es\n"
        "precision highp float; layout(std140) uniform Test { highp uvec4 value; };"
        "out vec4 color; void main(){color=vec4(value)/255.;}"));
    glLinkProgram(program);
    GLint ok, alignment;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    CHECK(ok);
    glUseProgram(program);
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &alignment);
    CHECK(alignment > 0);
    int stride = (16 + alignment - 1) / alignment * alignment;
    printf("renderer=%s version=%s alignment=%d\n", glGetString(GL_RENDERER), glGetString(GL_VERSION), alignment);
    run(1, stride, NULL);
    run(2, stride, NULL);
    GLint extensions;
    glGetIntegerv(GL_NUM_EXTENSIONS, &extensions);
    PFNGLBUFFERSTORAGEEXTPROC storage = NULL;
    for (int i = 0; i < extensions; i++) {
        if (!__builtin_strcmp((const char *)glGetStringi(GL_EXTENSIONS, i), "GL_EXT_buffer_storage"))
            storage = (PFNGLBUFFERSTORAGEEXTPROC)eglGetProcAddress("glBufferStorageEXT");
    }
    if (storage) run(Pages, stride, storage);
    else printf("SKIP persistent: GL_EXT_buffer_storage unavailable\n");
    eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(d, context);
    eglDestroySurface(d, surface);
    eglTerminate(d);
    return 0;
}
