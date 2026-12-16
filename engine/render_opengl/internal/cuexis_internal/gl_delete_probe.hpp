#pragma once

// Test-only interception for the OpenGL backend lifecycle tests. Do not install this header.
#include <glad/glad.h>

#include <utility>

namespace cuexis::render_opengl::test_only {

// GLAD dispatch is process-wide. Intercept only the release interval, after all uploads;
// the worker is joined before reading counters or restoring the entry points. Never forward
// a stray delete to the unrelated context. Normal close is the positive control.
class GlDeleteProbe final {
    static void APIENTRY countBuffers(GLsizei n, const GLuint*) noexcept {
        buffers += static_cast<unsigned>(n);
    }
    static void APIENTRY countArrays(GLsizei n, const GLuint*) noexcept {
        arrays += static_cast<unsigned>(n);
    }
    static void APIENTRY countTextures(GLsizei n, const GLuint*) noexcept {
        textures += static_cast<unsigned>(n);
    }
    static void APIENTRY countProgram(GLuint) noexcept {
        ++programs;
    }

    decltype(glDeleteBuffers) savedBuffers = std::exchange(glDeleteBuffers, &countBuffers);
    decltype(glDeleteVertexArrays) savedArrays = std::exchange(glDeleteVertexArrays, &countArrays);
    decltype(glDeleteTextures) savedTextures = std::exchange(glDeleteTextures, &countTextures);
    decltype(glDeleteProgram) savedProgram = std::exchange(glDeleteProgram, &countProgram);

  public:
    inline static unsigned buffers{}, arrays{}, textures{}, programs{};

    GlDeleteProbe() noexcept {
        buffers = arrays = textures = programs = 0;
    }
    GlDeleteProbe(const GlDeleteProbe&) = delete;
    auto operator=(const GlDeleteProbe&) -> GlDeleteProbe& = delete;
    ~GlDeleteProbe() {
        glDeleteBuffers = savedBuffers;
        glDeleteVertexArrays = savedArrays;
        glDeleteTextures = savedTextures;
        glDeleteProgram = savedProgram;
    }
    [[nodiscard]] static auto total() noexcept -> unsigned {
        return buffers + arrays + textures + programs;
    }
};

} // namespace cuexis::render_opengl::test_only
