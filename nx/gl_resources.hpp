#pragma once

#include <EGL/egl.h>
#include <glad/glad.h>
#include <cstdint>
#include <cstdio>
#include <span>

namespace nxgfx {
// Generic interleaved geometry and per-instance column-major model matrix.
struct Vertex {
    float position[3], normal[3], uv[2];
};
struct Instance {
    float model[16];
};
struct Mesh {
    GLuint vao = 0, vertices = 0, indices = 0, instances = 0;
    GLsizei index_count = 0, instance_capacity = 0;
    GLenum index_type = GL_UNSIGNED_SHORT;
};
enum class TextureFormat { rgba8, bc1, bc2, bc3 };
struct Mip {
    std::span<const uint8_t> bytes;
};
struct Texture {
    GLuint id = 0;
};
struct Target {
    GLuint fbo = 0, color = 0, depth = 0;
    int width = 0, height = 0;
};

bool upload_mesh(Mesh& mesh, std::span<const Vertex> vertices,
                 std::span<const uint16_t> indices, unsigned capacity, FILE* log);
bool upload_mesh(Mesh& mesh, std::span<const Vertex> vertices,
                 std::span<const uint32_t> indices, unsigned capacity, FILE* log);
bool draw_instances(const Mesh& mesh, std::span<const Instance> instances, FILE* log);
bool texture_supported(TextureFormat format);
bool upload_texture(Texture& texture, TextureFormat format, int width, int height,
                    std::span<const Mip> mips, FILE* log);
bool make_target(Target& target, int width, int height, FILE* log);
void begin_target(const Target& target);
bool blit_target(const Target& target, int width, int height, FILE* log);
GLuint make_program(const char* vertex, const char* fragment, FILE* log);
void destroy(Mesh& mesh);
void destroy(Texture& texture);
void destroy(Target& target);
} // namespace nxgfx
