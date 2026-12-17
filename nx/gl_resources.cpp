#include "egl_host.hpp"
#include "gl_resources.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <type_traits>

namespace nxgfx {
namespace {
constexpr size_t max_upload = 128u * 1024u * 1024u;
constexpr unsigned max_instances = 65536;
// The Switch GLAD generator omits these EXT_texture_compression_s3tc tokens.
// Values are defined by the Khronos extension registry; check runtime support
// separately rather than assuming header presence implies driver support.
constexpr GLenum compressed_rgba_dxt1 = 0x83f1;
constexpr GLenum compressed_rgba_dxt3 = 0x83f2;
constexpr GLenum compressed_rgba_dxt5 = 0x83f3;
static_assert(sizeof(Vertex) == 8 * sizeof(float));
static_assert(sizeof(Instance) == 16 * sizeof(float));

template<class Index>
bool mesh_upload(Mesh& mesh, std::span<const Vertex> vertices,
                 std::span<const Index> indices, unsigned capacity, FILE* log) {
    if (mesh.vao || vertices.empty() || indices.empty() || indices.size() % 3 ||
        vertices.size_bytes() > max_upload || indices.size_bytes() > max_upload ||
        indices.size() > size_t(std::numeric_limits<GLsizei>::max()) ||
        capacity == 0 || capacity > max_instances ||
        std::any_of(indices.begin(), indices.end(),
                    [&](Index i) { return size_t(i) >= vertices.size(); })) {
        std::fprintf(log, "invalid indexed mesh or upload budget exceeded\n");
        return false;
    }
    glGenVertexArrays(1, &mesh.vao);
    glBindVertexArray(mesh.vao);
    glGenBuffers(1, &mesh.vertices);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vertices);
    glBufferData(GL_ARRAY_BUFFER, vertices.size_bytes(), vertices.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &mesh.indices);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size_bytes(), indices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, position)));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, normal)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, uv)));
    for (GLuint attr = 0; attr < 3; ++attr) glEnableVertexAttribArray(attr);

    glGenBuffers(1, &mesh.instances);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.instances);
    glBufferData(GL_ARRAY_BUFFER, capacity * sizeof(Instance), nullptr, GL_STREAM_DRAW);
    for (GLuint i = 0; i < 4; ++i) {
        glVertexAttribPointer(3 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Instance),
                              reinterpret_cast<const void*>(size_t(i) * 4 * sizeof(float)));
        glEnableVertexAttribArray(3 + i);
        glVertexAttribDivisor(3 + i, 1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (!mesh.vao || !mesh.vertices || !mesh.indices || !mesh.instances ||
        !gl_ok(log, "mesh upload")) {
        destroy(mesh);
        return false;
    }
    mesh.index_count = static_cast<GLsizei>(indices.size());
    mesh.index_type = std::is_same_v<Index, uint16_t> ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
    mesh.instance_capacity = static_cast<GLsizei>(capacity);
    std::fprintf(log, "mesh uploaded vertices=%zu indices=%zu index_bits=%zu instance_capacity=%u\n",
                 vertices.size(), indices.size(), 8*sizeof(Index), capacity);
    return true;
}

bool has_extension(const char* wanted) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto* name = glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i));
        if (name && std::strcmp(reinterpret_cast<const char*>(name), wanted) == 0) return true;
    }
    return false;
}

GLenum internal_format(TextureFormat format) {
    switch (format) {
    case TextureFormat::rgba8: return GL_RGBA8;
    case TextureFormat::bc1: return compressed_rgba_dxt1;
    case TextureFormat::bc2: return compressed_rgba_dxt3;
    case TextureFormat::bc3: return compressed_rgba_dxt5;
    }
    return 0;
}

size_t mip_size(TextureFormat format, int width, int height) {
    if (format == TextureFormat::rgba8) return size_t(width) * size_t(height) * 4;
    return size_t((width+3)/4) * size_t((height+3)/4) *
           (format == TextureFormat::bc1 ? 8u : 16u);
}

GLuint compile(GLenum type, const char* source, FILE* log) {
    const GLuint shader = glCreateShader(type);
    if (!shader) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char info[2048]{};
        glGetShaderInfoLog(shader, sizeof(info), nullptr, info);
        std::fprintf(log, "shader compile (0x%x): %s\n", unsigned(type), info);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}
} // namespace

bool upload_mesh(Mesh& mesh, std::span<const Vertex> vertices,
                 std::span<const uint16_t> indices, unsigned capacity, FILE* log) {
    return mesh_upload(mesh, vertices, indices, capacity, log);
}
bool upload_mesh(Mesh& mesh, std::span<const Vertex> vertices,
                 std::span<const uint32_t> indices, unsigned capacity, FILE* log) {
    return mesh_upload(mesh, vertices, indices, capacity, log);
}

bool draw_instances(const Mesh& mesh, std::span<const Instance> instances, FILE* log) {
    if (instances.empty()) return true;
    if (!mesh.vao || instances.size() > size_t(mesh.instance_capacity)) {
        std::fprintf(log, "invalid instance batch or capacity exceeded\n");
        return false;
    }
    // Orphan before each upload; prior batches may still be reading the old store.
    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.instances);
    glBufferData(GL_ARRAY_BUFFER, size_t(mesh.instance_capacity) * sizeof(Instance),
                 nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, instances.size_bytes(), instances.data());
    glDrawElementsInstanced(GL_TRIANGLES, mesh.index_count, mesh.index_type, nullptr,
                            static_cast<GLsizei>(instances.size()));
    return true; // caller checks driver errors once per pass
}

bool texture_supported(TextureFormat format) {
    if (format == TextureFormat::rgba8) return true;
    if (has_extension("GL_EXT_texture_compression_s3tc")) return true;
    if (format == TextureFormat::bc1) return has_extension("GL_EXT_texture_compression_dxt1");
    if (format == TextureFormat::bc2) return has_extension("GL_ANGLE_texture_compression_dxt3");
    if (format == TextureFormat::bc3) return has_extension("GL_ANGLE_texture_compression_dxt5");
    return false;
}

bool upload_texture(Texture& texture, TextureFormat format, int width, int height,
                    std::span<const Mip> mips, FILE* log) {
    GLint limit = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    if (texture.id || width <= 0 || height <= 0 || width > limit || height > limit ||
        !internal_format(format) || mips.empty() || mips.size() > 32 ||
        !texture_supported(format)) {
        std::fprintf(log, "invalid or unsupported texture format=%u size=%dx%d\n",
                     unsigned(format), width, height);
        return false;
    }
    int w = width, h = height;
    size_t total = 0;
    for (size_t i = 0; i < mips.size(); ++i) {
        const size_t expected = mip_size(format, w, h);
        if (mips[i].bytes.size() != expected || expected > max_upload - total ||
            (w == 1 && h == 1 && i + 1 < mips.size())) {
            std::fprintf(log, "invalid texture mip %zu or upload budget exceeded\n", i);
            return false;
        }
        total += expected;
        w = std::max(1, w/2);
        h = std::max(1, h/2);
    }

    glGenTextures(1, &texture.id);
    glBindTexture(GL_TEXTURE_2D, texture.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    w = width;
    h = height;
    for (size_t level = 0; level < mips.size(); ++level) {
        auto bytes = mips[level].bytes;
        if (format == TextureFormat::rgba8)
            glTexImage2D(GL_TEXTURE_2D, GLint(level), GL_RGBA8, w, h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
        else
            glCompressedTexImage2D(GL_TEXTURE_2D, GLint(level), internal_format(format),
                                   w, h, 0, GLsizei(bytes.size()), bytes.data());
        w = std::max(1, w/2);
        h = std::max(1, h/2);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, GLint(mips.size()-1));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    mips.size() > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (!texture.id || !gl_ok(log, "texture upload")) {
        destroy(texture);
        return false;
    }
    std::fprintf(log, "texture uploaded format=%u size=%dx%d mips=%zu bytes=%zu\n",
                 unsigned(format), width, height, mips.size(), total);
    return true;
}

bool make_target(Target& target, int width, int height, FILE* log) {
    if (target.fbo || width <= 0 || height <= 0 || width > 4096 || height > 4096) return false;
    glGenFramebuffers(1, &target.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glGenRenderbuffers(1, &target.color);
    glBindRenderbuffer(GL_RENDERBUFFER, target.color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, target.color);
    glGenRenderbuffers(1, &target.depth);
    glBindRenderbuffer(GL_RENDERBUFFER, target.depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, target.depth);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    const bool no_error = gl_ok(log, "target creation");
    std::fprintf(log, "target RGBA8/D24 extent=%dx%d status=0x%x\n", width, height, unsigned(status));
    if (!target.fbo || !target.color || !target.depth || status != GL_FRAMEBUFFER_COMPLETE || !no_error) {
        destroy(target);
        return false;
    }
    target.width = width;
    target.height = height;
    return true;
}

void begin_target(const Target& target) {
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glViewport(0, 0, target.width, target.height);
}
bool blit_target(const Target& target, int width, int height, FILE* log) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, target.width, target.height, 0, 0, width, height,
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
    return gl_ok(log, "target blit");
}
GLuint make_program(const char* vertex, const char* fragment, FILE* log) {
    const GLuint vs = compile(GL_VERTEX_SHADER, vertex, log);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, fragment, log);
    GLuint program = 0;
    if (vs && fs) {
        program = glCreateProgram();
        if (program) {
            glAttachShader(program, vs);
            glAttachShader(program, fs);
            glLinkProgram(program);
        }
    }
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    if (!program) return 0;
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked || !gl_ok(log, "program link")) {
        char info[2048]{};
        glGetProgramInfoLog(program, sizeof(info), nullptr, info);
        std::fprintf(log, "program link: %s\n", info);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}
void destroy(Mesh& mesh) {
    if (mesh.vao) glDeleteVertexArrays(1, &mesh.vao);
    if (mesh.vertices) glDeleteBuffers(1, &mesh.vertices);
    if (mesh.indices) glDeleteBuffers(1, &mesh.indices);
    if (mesh.instances) glDeleteBuffers(1, &mesh.instances);
    mesh = {};
}
void destroy(Texture& texture) {
    if (texture.id) glDeleteTextures(1, &texture.id);
    texture = {};
}
void destroy(Target& target) {
    if (target.fbo) glDeleteFramebuffers(1, &target.fbo);
    if (target.color) glDeleteRenderbuffers(1, &target.color);
    if (target.depth) glDeleteRenderbuffers(1, &target.depth);
    target = {};
}
} // namespace nxgfx
