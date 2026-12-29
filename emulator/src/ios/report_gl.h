// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <glad/glad.h>
#include "ios/report_history.h"

namespace Cara::Reports {
// Install after GLAD has populated the app's GLES table, before any draws.
// Time only existing calls. Never insert a finish, query or extra readback.
inline void ObserveGLES() {
    static const auto compile=glCompileShader;
    static const auto link=glLinkProgram;
    static const auto shader=glGetShaderiv;
    static const auto program=glGetProgramiv;
    static const auto wait=glClientWaitSync;
    static const auto read=glReadPixels;
    if (compile) glCompileShader=[](GLuint id) {
        ++costs.builds;
        Timer timer{costs.build_ms};
        compile(id);
    };
    if (link) glLinkProgram=[](GLuint id) {
        ++costs.builds;
        Timer timer{costs.build_ms};
        link(id);
    };
    if (shader) glGetShaderiv=[](GLuint id,GLenum target,GLint* value) {
        if (target!=GL_COMPILE_STATUS) return shader(id,target,value);
        Timer timer{costs.build_ms};
        shader(id,target,value);
        if (value && *value==GL_FALSE) ++costs.failures;
    };
    if (program) glGetProgramiv=[](GLuint id,GLenum target,GLint* value) {
        if (target!=GL_LINK_STATUS) return program(id,target,value);
        Timer timer{costs.build_ms};
        program(id,target,value);
        if (value && *value==GL_FALSE) ++costs.failures;
    };
    if (wait) glClientWaitSync=[](GLsync sync,GLbitfield flags,GLuint64 timeout) {
        if (!timeout) return wait(sync,flags,timeout);
        Timer timer{costs.fence_ms};
        return wait(sync,flags,timeout);
    };
    if (read) glReadPixels=[](GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,void* dst) {
        Timer timer{costs.read_ms};
        read(x,y,w,h,format,type,dst);
    };
}
}
