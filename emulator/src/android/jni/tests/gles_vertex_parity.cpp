// SPDX-License-Identifier: GPL-2.0-or-later
// Private standalone diagnostic. Reads externally supplied real packed inputs and GLSL;
// no captured assets are embedded or published with this executable.
#include <EGL/egl.h>
#include <GLES3/gl32.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <fcntl.h>
#include <unistd.h>

namespace {
constexpr auto TextureWidth = 128;
constexpr auto VertexWords = 22;
constexpr auto Vec4Bytes = 16;
constexpr auto BoolCount = 16;
constexpr auto VsUniformBytes = 1856;
constexpr auto CommonUniformBytes = 288;
constexpr auto CaptureChunkCorners = 3072;

void Require(bool ok, const char* what) {
    if (!ok)
        throw std::runtime_error(what);
}

void CheckGL(const char* what) {
    if (const GLenum error = glGetError(); error != GL_NO_ERROR) {
        std::fprintf(stderr, "%s: GL error 0x%04x\n", what, error);
        throw std::runtime_error(what);
    }
}

using Path = std::filesystem::path;

std::vector<char> Read(const Path& path, size_t limit) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    Require(size > 0 && static_cast<uint64_t>(size) <= limit, "Input file size");
    std::vector<char> bytes(static_cast<size_t>(size));
    file.seekg(0);
    Require(bool(file.read(bytes.data(), bytes.size())), "Read fixture file");
    return bytes;
}

class Context {
public:
    void Open() {
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        Require(display != EGL_NO_DISPLAY && eglInitialize(display, nullptr, nullptr), "EGL initialize");
        Require(eglBindAPI(EGL_OPENGL_ES_API), "EGL bind API");
        const EGLint attributes[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
                                     EGL_OPENGL_ES3_BIT, EGL_NONE};
        EGLConfig config;
        EGLint count = 0;
        Require(eglChooseConfig(display, attributes, &config, 1, &count) && count == 1, "EGL configuration");
        const EGLint size[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
        const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        surface = eglCreatePbufferSurface(display, config, size);
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        Require(surface != EGL_NO_SURFACE && context != EGL_NO_CONTEXT &&
                    eglMakeCurrent(display, surface, surface, context), "EGL current context");
        GLint major = 0;
        GLint minor = 0;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);
        Require(major == 3 && minor >= 2, "GLES 3.2 required for the retained shaders");
        const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        Require(renderer && std::strcmp(renderer, "Mali-G57") == 0, "Expected Slide GPU");
        CheckGL("Context initialization");
    }

    ~Context() {
        if (display != EGL_NO_DISPLAY) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (context != EGL_NO_CONTEXT)
                eglDestroyContext(display, context);
            if (surface != EGL_NO_SURFACE)
                eglDestroySurface(display, surface);
            eglTerminate(display);
        }
    }

private:
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
};

GLuint Compile(GLenum stage, const std::vector<char>& source) {
    const GLuint shader = glCreateShader(stage);
    const char* text = source.data();
    const GLint length = static_cast<GLint>(source.size());
    glShaderSource(shader, 1, &text, &length);
    glCompileShader(shader);
    GLint passed = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &passed);
    if (passed != GL_TRUE) {
        char log[4096]{};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader compilation: %s\n", log);
        throw std::runtime_error("Shader compilation");
    }
    return shader;
}

GLuint Link(GLuint first, GLuint fragment = 0) {
    const GLuint program = glCreateProgram();
    glAttachShader(program, first);
    if (fragment) {
        glAttachShader(program, fragment);
        const char* outputs[] = {"gl_Position", "normquat", "primary_color", "texcoord0",
                                 "texcoord1", "texcoord2", "texcoord0_w", "view"};
        glTransformFeedbackVaryings(program, std::size(outputs), outputs, GL_INTERLEAVED_ATTRIBS);
    }
    glLinkProgram(program);
    GLint passed = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &passed);
    if (passed != GL_TRUE) {
        char log[4096]{};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Program link: %s\n", log);
        throw std::runtime_error("Program link");
    }
    CheckGL("Program link");
    return program;
}

void BindBlock(GLuint program, const char* name, GLuint slot, GLint bytes) {
    const GLuint index = glGetUniformBlockIndex(program, name);
    Require(index != GL_INVALID_INDEX, "Missing uniform block");
    GLint size = 0;
    glGetActiveUniformBlockiv(program, index, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
    Require(size > 0 && size <= bytes, "Uniform block extent");
    glUniformBlockBinding(program, index, slot);
}

void SetInt(GLuint program, const char* name, GLint value) {
    const GLint location = glGetUniformLocation(program, name);
    Require(location >= 0, "Missing integer uniform");
    glUniform1i(location, value);
}

void SetLayout(GLuint program, const std::array<GLint, 64>& layout) {
    const GLint location = glGetUniformLocation(program, "cara_vertex_layout[0]");
    Require(location >= 0, "Missing packed vertex layout uniform");
    glUniform4iv(location, 16, layout.data());
}

void UploadTexture(GLuint name, unsigned unit, GLenum internal, GLenum format, GLenum type,
                   GLsizei height, const void* data) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, name);
    glTexStorage2D(GL_TEXTURE_2D, 1, internal, TextureWidth, height);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (data)
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, TextureWidth, height, format, type, data);
    CheckGL("Allocate and initialize texture");
}

struct DrawShape {
    GLsizei sources, corners, input_rows, index_rows;
};

struct Inputs {
    std::vector<char> packed, indices, common;
    std::array<GLint, 64> layout{};
    std::array<char, VsUniformBytes> vs{};
};

Inputs ReadInputs(const Path& directory, const DrawShape& shape) {
    Inputs result;
    result.packed = Read(directory / "input.bin", 1024 * 1024);
    result.indices = Read(directory / "indices.bin", 256 * 1024);
    result.common = Read(directory / "common.bin", CommonUniformBytes);
    const auto layout = Read(directory / "layout.bin", sizeof(result.layout));
    const auto bools = Read(directory / "vs_bools.bin", 64);
    const auto ints = Read(directory / "vs_ints.bin", 64);
    const auto floats = Read(directory / "vs_floats.bin", 1536);
    Require(result.packed.size() == size_t(shape.input_rows) * TextureWidth * Vec4Bytes &&
                result.indices.size() == size_t(shape.index_rows) * TextureWidth * sizeof(uint16_t) &&
                result.common.size() == CommonUniformBytes && layout.size() == sizeof(result.layout) &&
                bools.size() == 64 && ints.size() == 64 && floats.size() == 1536, "Exact input extents");
    std::memcpy(result.layout.data(), layout.data(), layout.size());
    for (size_t index = 0; index < BoolCount; ++index)
        std::memcpy(result.vs.data() + Vec4Bytes * index, bools.data() + sizeof(GLint) * index, sizeof(GLint));
    std::memcpy(result.vs.data() + Vec4Bytes * BoolCount, ints.data(), ints.size());
    std::memcpy(result.vs.data() + Vec4Bytes * BoolCount + ints.size(), floats.data(), floats.size());
    return result;
}

void CaptureChunk(GLuint program, GLint first, GLsizei corners, GLuint buffer, GLuint query,
                  uint32_t* output) {
    const auto word_count = size_t(corners) * VertexWords;
    const GLsizeiptr bytes = static_cast<GLsizeiptr>(word_count * sizeof(uint32_t));
    glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, buffer);
    glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, bytes, nullptr, GL_STREAM_READ);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, buffer);
    glUseProgram(program);
    glEnable(GL_RASTERIZER_DISCARD);
    glBeginQuery(GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN, query);
    glBeginTransformFeedback(GL_TRIANGLES);
    glDrawArrays(GL_TRIANGLES, first, corners);
    glEndTransformFeedback();
    glEndQuery(GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN);
    glDisable(GL_RASTERIZER_DISCARD);
    GLuint triangles = 0;
    glGetQueryObjectuiv(query, GL_QUERY_RESULT, &triangles);
    Require(triangles == GLuint(corners / 3), "Transform feedback primitive count");
    const auto* mapped = glMapBufferRange(GL_TRANSFORM_FEEDBACK_BUFFER, 0, bytes, GL_MAP_READ_BIT);
    Require(mapped, "Transform feedback map");
    std::memcpy(output, mapped, bytes);
    Require(glUnmapBuffer(GL_TRANSFORM_FEEDBACK_BUFFER) == GL_TRUE, "Transform feedback buffer integrity");
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
    CheckGL("Capture vertex outputs");
    Require(std::any_of(output, output + word_count, [](uint32_t bits) { return bits != 0; }),
            "All-zero transform feedback chunk");
}

std::vector<uint32_t> Capture(GLuint program, GLsizei corners, GLuint buffer, GLuint query) {
    std::vector<uint32_t> outputs(size_t(corners) * VertexWords);
    for (GLint first = 0; first < corners; first += CaptureChunkCorners) {
        const GLsizei count = std::min(CaptureChunkCorners, corners - first);
        CaptureChunk(program, first, count, buffer, query, outputs.data() + size_t(first) * VertexWords);
    }
    return outputs;
}

void Compare(const Path& shader_dir, const Inputs& input, const DrawShape& shape, const Path& output_path) {
    const std::string stub = "#version 320 es\nprecision highp float;\n"
                             "layout(location=0) out vec4 color; void main() { color=vec4(0.0); }\n";
    const GLuint fragment = Compile(GL_FRAGMENT_SHADER, std::vector<char>(stub.begin(), stub.end()));
    const GLuint reference = Link(Compile(GL_VERTEX_SHADER, Read(shader_dir / "control.vert", 256 * 1024)), fragment);
    const GLuint compute = Link(Compile(GL_COMPUTE_SHADER, Read(shader_dir / "candidate.comp", 256 * 1024)));
    const GLuint gather = Link(Compile(GL_VERTEX_SHADER, Read(shader_dir / "candidate.vert", 256 * 1024)), fragment);

    GLuint textures[3]{};
    glGenTextures(3, textures);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    UploadTexture(textures[0], 0, GL_RGBA32UI, GL_RGBA_INTEGER, GL_UNSIGNED_INT, shape.input_rows, input.packed.data());
    UploadTexture(textures[1], 1, GL_R16UI, GL_RED_INTEGER, GL_UNSIGNED_SHORT, shape.index_rows, input.indices.data());
    const GLsizei output_rows = (shape.sources * 6 + TextureWidth - 1) / TextureWidth;
    UploadTexture(textures[2], 2, GL_RGBA32F, GL_RGBA, GL_FLOAT, output_rows, nullptr);

    GLuint buffers[3]{};
    GLuint query = 0;
    GLuint vao = 0;
    glGenBuffers(3, buffers);
    glGenQueries(1, &query);
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glBindBuffer(GL_UNIFORM_BUFFER, buffers[0]);
    glBufferData(GL_UNIFORM_BUFFER, input.vs.size(), input.vs.data(), GL_STATIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, buffers[0]);
    glBindBuffer(GL_UNIFORM_BUFFER, buffers[1]);
    glBufferData(GL_UNIFORM_BUFFER, input.common.size(), input.common.data(), GL_STATIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, buffers[1]);

    glUseProgram(reference);
    BindBlock(reference, "vs_config", 0, VsUniformBytes);
    BindBlock(reference, "shader_data", 1, CommonUniformBytes);
    SetInt(reference, "cara_vertex_inputs", 0);
    SetInt(reference, "cara_vertex_indices", 1);
    SetLayout(reference, input.layout);
    CheckGL("Bind reference");
    const auto expected = Capture(reference, shape.corners, buffers[2], query);

    glUseProgram(compute);
    BindBlock(compute, "vs_config", 0, VsUniformBytes);
    SetInt(compute, "cara_vertex_inputs", 0);
    SetInt(compute, "cara_source_count", shape.sources);
    SetLayout(compute, input.layout);
    glBindImageTexture(0, textures[2], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
    glDispatchCompute((shape.sources + 63) / 64, 1, 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
    CheckGL("Compute and texture visibility");

    glUseProgram(gather);
    BindBlock(gather, "shader_data", 1, CommonUniformBytes);
    SetInt(gather, "cara_vertex_indices", 1);
    SetInt(gather, "cara_outputs", 2);
    CheckGL("Bind gather");
    const auto actual = Capture(gather, shape.corners, buffers[2], query);

    size_t unequal = 0;
    for (size_t index = 0; index < actual.size(); ++index) {
        if (actual[index] != expected[index]) {
            if (unequal < 8)
                std::fprintf(stderr, "Corner %zu field word %zu: %08x != %08x\n",
                             index / VertexWords, index % VertexWords, actual[index], expected[index]);
            ++unequal;
        }
    }
    std::printf("{\"sources\":%d,\"corners\":%d,\"compared_words\":%zu,\"unequal_words\":%zu}\n",
                shape.sources, shape.corners, actual.size(), unequal);
    Require(unequal == 0, "Exact captured vertex output parity");
    // Only equality-qualified reference bytes leave this process. Exclusive
    // private output preserves any earlier result; a short/failed close fails.
    const int fd = open(output_path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    Require(fd >= 0, "Create exclusive private reference output");
    FILE* file = fdopen(fd, "wb");
    if (!file) {
        close(fd);
        throw std::runtime_error("Open private reference output stream");
    }
    bool written = std::fwrite(expected.data(), sizeof(uint32_t), expected.size(), file) == expected.size();
    if (std::fclose(file) != 0)
        written = false;
    Require(written, "Complete private reference output write/close");
}

GLsizei Parse(const char* value, long limit) {
    char* end = nullptr;
    errno = 0;
    const long result = std::strtol(value, &end, 10);
    Require(errno == 0 && end != value && *end == '\0' && result > 0 && result <= limit, "Positive shape field");
    return static_cast<GLsizei>(result);
}
}

int main(int argc, char** argv) {
    try {
        Require(argc == 8, "Usage: gles_vertex_parity shaders draw sources corners input_rows index_rows private_reference_output");
        const DrawShape shape{Parse(argv[3], 65535), Parse(argv[4], 65535),
                              Parse(argv[5], 512), Parse(argv[6], 1024)};
        Require(shape.corners % 3 == 0 && shape.sources <= shape.corners &&
                    (shape.corners + TextureWidth - 1) / TextureWidth == shape.index_rows,
                "Dense triangle shape");
        const Inputs inputs = ReadInputs(argv[2], shape);
        Context context;
        context.Open();
        Compare(argv[1], inputs, shape, argv[7]);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return EXIT_FAILURE;
    }
}
