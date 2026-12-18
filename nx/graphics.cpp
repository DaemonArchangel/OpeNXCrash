// Standalone Horizon graphics platform reference. All geometry and texture data are procedural.
#include "egl_host.hpp"
#include "gl_resources.hpp"
#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <sys/stat.h>

namespace {
using nxgfx::gl_ok;
constexpr int width = 1280, height = 720;
constexpr unsigned phase_frames = 120;
constexpr unsigned frame_limit = 3 * phase_frames;
constexpr unsigned instance_capacity = 192;
constexpr unsigned phase_cols[] = {8, 16, 32};
constexpr unsigned phase_rows[] = {6, 12, 24};
using Clock = std::chrono::steady_clock;

struct Stats {
    double sum = 0, maximum = 0;
    unsigned count = 0;
    void add(double ms) {
        sum += ms;
        maximum = std::max(maximum, ms);
        ++count;
    }
    void print(FILE* log, const char* label) const {
        std::fprintf(log, "%s: samples=%u mean=%.3f max=%.3f ms\n", label, count,
                     count ? sum / count : 0.0, maximum);
    }
};

double elapsed_ms(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// Scheduler tick counts are distinct from elapsed time in GL calls.
struct ThreadCounter {
    u32 info = InfoType_ThreadTickCount;
    bool available = false;
    bool read(u64& ticks) const {
        return available && R_SUCCEEDED(svcGetInfo(&ticks, info, CUR_THREAD_HANDLE,
                                                   TickCountInfo_Total));
    }
    void init(FILE* log) {
        u64 ticks = 0;
        available = R_SUCCEEDED(svcGetInfo(&ticks, info, CUR_THREAD_HANDLE, TickCountInfo_Total));
        if (!available) {
            info = InfoType_ThreadTickCountDeprecated;
            available = R_SUCCEEDED(svcGetInfo(&ticks, info, CUR_THREAD_HANDLE, TickCountInfo_Total));
        }
        std::fprintf(log, "scheduled thread tick counter %s (info=0x%x)\n",
                     available ? "available" : "unavailable", unsigned(info));
    }
};

struct Graphics {
    nxgfx::EglHost host;
    GLuint program = 0;
    GLint projection_uniform = -1;
    std::array<nxgfx::Mesh, 2> meshes{};
    std::array<nxgfx::Texture, 4> textures{};
    nxgfx::Target target;
    std::array<GLuint, 8> timers{};
    std::array<bool, 8> pending{};
    std::array<unsigned, 8> timer_phase{};
    unsigned compressed_textures = 0;
    bool timing = false;
};

bool make_program(Graphics& g, FILE* log) {
    constexpr auto vs = R"(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in mat4 model;
uniform mat4 projection;
out vec2 texcoord;
out float lighting;
void main() {
    vec3 n = normalize(mat3(model) * normal);
    lighting = 0.35 + 0.65 * max(dot(n, normalize(vec3(-0.4,0.7,1.0))), 0.0);
    gl_Position = projection * model * vec4(position, 1.0);
    texcoord = uv;
})";
    constexpr auto fs = R"(#version 330 core
in vec2 texcoord;
in float lighting;
uniform sampler2D tex;
out vec4 frag;
void main() {
    vec4 c = texture(tex, texcoord);
    frag = vec4(c.rgb * lighting, c.a);
})";
    g.program = nxgfx::make_program(vs, fs, log);
    if (!g.program) return false;
    glUseProgram(g.program);
    glUniform1i(glGetUniformLocation(g.program, "tex"), 0);
    g.projection_uniform = glGetUniformLocation(g.program, "projection");
    std::fprintf(log, "3D instanced shader program linked\n");
    return g.projection_uniform >= 0 && gl_ok(log, "program setup");
}

bool make_meshes(Graphics& g, FILE* log) {
    // Original unit-cube mesh: separate face normals and full-face UVs.
    constexpr float positions[6][4][3] = {
        {{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}},
        {{1,-1,-1},{-1,-1,-1},{-1,1,-1},{1,1,-1}},
        {{1,-1,1},{1,-1,-1},{1,1,-1},{1,1,1}},
        {{-1,-1,-1},{-1,-1,1},{-1,1,1},{-1,1,-1}},
        {{-1,1,1},{1,1,1},{1,1,-1},{-1,1,-1}},
        {{-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1}}
    };
    constexpr float normals[6][3] = {
        {0,0,1}, {0,0,-1}, {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}
    };
    constexpr float uv[4][2] = {{0,0},{1,0},{1,1},{0,1}};
    constexpr uint16_t face_indices[] = {0,1,2,0,2,3};
    std::array<nxgfx::Vertex, 24> vertices{};
    std::array<uint16_t, 36> indices16{};
    std::array<uint32_t, 36> indices32{};
    for (unsigned face = 0; face < 6; ++face) {
        for (unsigned j = 0; j < 4; ++j) {
            auto& v = vertices[face*4+j];
            std::copy_n(positions[face][j], 3, v.position);
            std::copy_n(normals[face], 3, v.normal);
            std::copy_n(uv[j], 2, v.uv);
        }
        for (unsigned j = 0; j < 6; ++j) {
            indices16[face*6+j] = uint16_t(face*4 + face_indices[j]);
            indices32[face*6+j] = indices16[face*6+j];
        }
    }
    return nxgfx::upload_mesh(g.meshes[0], vertices, indices16, instance_capacity, log) &&
           nxgfx::upload_mesh(g.meshes[1], vertices, indices32, instance_capacity, log);
}

// Generate each mip explicitly, including sub-block BC mip tails. No external content.
bool make_texture(nxgfx::Texture& texture, nxgfx::TextureFormat format,
                  unsigned material, FILE* log) {
    constexpr uint16_t light[] = {0xfda5, 0x7e9f, 0x87e6, 0xe33f};
    constexpr uint16_t dark[] = {0x6241, 0x0a6f, 0x23c5, 0x6070};
    std::array<std::vector<uint8_t>, 7> data;
    std::array<nxgfx::Mip, 7> mips;
    for (unsigned level = 0, dim = 64; level < data.size(); ++level, dim /= 2) {
        const unsigned block_size = format == nxgfx::TextureFormat::bc1 ? 8 : 16;
        auto& bytes = data[level];
        if (format == nxgfx::TextureFormat::rgba8) {
            bytes.resize(dim*dim*4);
            for (unsigned y = 0; y < dim; ++y) {
                for (unsigned x = 0; x < dim; ++x) {
                    const uint16_t color = (((x/4) ^ (y/4)) & 1) ? light[material] : dark[material];
                    auto* p = &bytes[(y*dim+x)*4];
                    p[0] = uint8_t(((color>>11)&31)*255/31);
                    p[1] = uint8_t(((color>>5)&63)*255/63);
                    p[2] = uint8_t((color&31)*255/31);
                    p[3] = 255;
                }
            }
        } else {
            const unsigned blocks = (dim+3)/4;
            bytes.resize(blocks*blocks*block_size, 0);
            for (unsigned y = 0; y < blocks; ++y) {
                for (unsigned x = 0; x < blocks; ++x) {
                    auto* p = &bytes[(y*blocks+x)*block_size];
                    if (format == nxgfx::TextureFormat::bc2) std::fill_n(p, 8, uint8_t(255));
                    if (format == nxgfx::TextureFormat::bc3) p[0] = 255;
                    auto* color_block = p + (block_size == 8 ? 0 : 8);
                    const uint16_t color = ((x^y)&1) ? light[material] : dark[material];
                    color_block[0] = uint8_t(color);
                    color_block[1] = uint8_t(color>>8);
                    // endpoint 1 and all 2-bit selectors are zero; opaque endpoint 0.
                }
            }
        }
        mips[level].bytes = bytes;
    }
    return nxgfx::upload_texture(texture, format, 64, 64, mips, log);
}

bool make_resources(Graphics& g, FILE* log) {
    const auto start = Clock::now();
    if (!make_meshes(g, log)) return false;
    constexpr nxgfx::TextureFormat formats[] = {nxgfx::TextureFormat::rgba8,
        nxgfx::TextureFormat::bc1, nxgfx::TextureFormat::bc2, nxgfx::TextureFormat::bc3};
    for (unsigned i = 0; i < g.textures.size(); ++i) {
        if (i && nxgfx::texture_supported(formats[i]) && make_texture(g.textures[i], formats[i], i, log)) {
            ++g.compressed_textures;
        } else {
            if (i) std::fprintf(log, "procedural material %u: compressed path unavailable, using RGBA8\n", i);
            if (!make_texture(g.textures[i], nxgfx::TextureFormat::rgba8, i, log)) return false;
        }
    }
    if (!nxgfx::make_target(g.target, width, height, log)) return false;
    std::fprintf(log, "resource setup %.3f ms compressed_materials=%u/3\n",
                 elapsed_ms(start), g.compressed_textures);
    GLint bits = 0;
    glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &bits);
    if (gl_ok(log, "timer support") && bits > 0) {
        glGenQueries(g.timers.size(), g.timers.data());
        g.timing = gl_ok(log, "timer allocation");
    }
    std::fprintf(log, "GPU timer counter bits=%d enabled=%d\n", bits, int(g.timing));
    return true;
}

void collect_timer(Graphics& g, unsigned slot, Stats& gpu, std::array<Stats,3>& phases) {
    if (!g.pending[slot]) return;
    GLuint ready = 0;
    glGetQueryObjectuiv(g.timers[slot], GL_QUERY_RESULT_AVAILABLE, &ready);
    if (!ready) return;
    GLuint64 ns = 0;
    glGetQueryObjectui64v(g.timers[slot], GL_QUERY_RESULT, &ns);
    const double ms = double(ns) / 1e6;
    gpu.add(ms);
    phases[g.timer_phase[slot]].add(ms);
    g.pending[slot] = false;
}

nxgfx::Instance instance(unsigned i, unsigned cols, unsigned rows, float time) {
    const float cell_w = 12.0f / cols, cell_h = 6.75f / rows;
    const float scale = 0.31f * std::min(cell_w, cell_h);
    const float x = (float(i%cols)+0.5f)*cell_w - 6.0f;
    const float y = (float(i/cols)+0.5f)*cell_h - 3.375f;
    const float a = time + (i%13)*0.13f, b = 0.55f + (i%7)*0.18f + time*0.25f;
    const float cy = std::cos(a), sy = std::sin(a), cx = std::cos(b), sx = std::sin(b);
    return {{scale*cy, 0, -scale*sy, 0,
             scale*sy*sx, scale*cx, scale*cy*sx, 0,
             scale*sy*cx, -scale*sx, scale*cy*cx, 0,
             x, y, 0, 1}};
}

bool draw_scene(Graphics& g, unsigned frame, unsigned phase, bool depth_test, FILE* log) {
    if (depth_test) glEnable(GL_DEPTH_TEST);
    else glDisable(GL_DEPTH_TEST);
    glClearColor(0.04f, 0.07f, 0.12f, 1);
    glClear(GL_COLOR_BUFFER_BIT | (depth_test ? GL_DEPTH_BUFFER_BIT : 0));
    glUseProgram(g.program);
    // Orthographic projection; animated per-instance world transforms.
    constexpr float projection[] = {1.0f/6,0,0,0, 0,1.0f/3.375f,0,0, 0,0,-0.125f,0, 0,0,0,1};
    glUniformMatrix4fv(g.projection_uniform, 1, GL_FALSE, projection);
    glActiveTexture(GL_TEXTURE0);
    const unsigned cols = phase_cols[phase], rows = phase_rows[phase];
    std::array<nxgfx::Instance, instance_capacity> batch{};
    for (unsigned material = 0; material < g.textures.size(); ++material) {
        unsigned count = 0;
        for (unsigned i = material; i < cols*rows; i += g.textures.size()) {
            if (count == batch.size()) return false;
            batch[count++] = instance(i, cols, rows, frame*0.035f);
        }
        glBindTexture(GL_TEXTURE_2D, g.textures[material].id);
        if (!nxgfx::draw_instances(g.meshes[material%2],
                                   std::span(batch.data(), count), log)) return false;
    }
    return true;
}

bool render(Graphics& g, FILE* log) {
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    Stats cpu, swap, full, gpu, active_submit, active_frame;
    std::array<Stats,3> gpu_phases{}, active_phases{}, wall_phases{};
    ThreadCounter thread;
    thread.init(log);
    unsigned frames = 0, offscreen_frames = 0, direct_frames = 0;
    bool interrupted = false, direct_fallback = false;
    while (frames < frame_limit && appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) {
            interrupted = true;
            break;
        }
        if (frames == 1 || (frames > 1 && frames % 60 == 0))
            nxgfx::refresh_extent(g.host, log, "surface refresh");
        u64 begin_ticks = 0, submit_ticks = 0, end_ticks = 0;
        const bool begin_valid = thread.read(begin_ticks);
        const auto start = Clock::now();
        const unsigned slot = frames % g.timers.size();
        const unsigned phase = frames / phase_frames;
        if (frames % phase_frames == 0)
            std::fprintf(log, "phase %u begin instances=%u draw_batches=4 triangles=%u\n",
                         phase, phase_cols[phase]*phase_rows[phase],
                         12*phase_cols[phase]*phase_rows[phase]);
        // Begin with direct rendering and then one offscreen frame without any
        // timers. Add timing only after those two independent paths have run.
        if (g.timing && !direct_fallback && frames >= 2) {
            collect_timer(g, slot, gpu, gpu_phases);
            if (!gl_ok(log, "timer collect")) g.timing = false;
        }
        bool query = g.timing && !direct_fallback && frames >= 2 && !g.pending[slot];
        if (query) {
            if (frames == 2) std::fprintf(log, "timed submission begin\n");
            glBeginQuery(GL_TIME_ELAPSED, g.timers[slot]);
            if (!gl_ok(log, "timer begin")) {
                query = false;
                g.timing = false;
            }
        }
        // Direct presentation is the first geometry frame; it can also be used
        // if an offscreen-to-window blit is rejected by this driver.
        bool direct = frames == 0 || direct_fallback;
        if (!direct) {
            if (frames == 1) std::fprintf(log, "offscreen draw begin\n");
            nxgfx::begin_target(g.target);
            if (!draw_scene(g, frames, phase, true, log) || !gl_ok(log, "offscreen draw")) {
                if (query) glEndQuery(GL_TIME_ELAPSED);
                return false;
            }
            if (frames == 1) std::fprintf(log, "offscreen blit begin\n");
            if (!nxgfx::blit_target(g.target, g.host.surface_width, g.host.surface_height, log)) {
                if (query) {
                    glEndQuery(GL_TIME_ELAPSED);
                    query = false;
                }
                direct = direct_fallback = true;
                std::fprintf(log, "blit rejected; falling back to direct window rendering\n");
            }
        }
        if (query) {
            glEndQuery(GL_TIME_ELAPSED);
            if (gl_ok(log, "timer end")) {
                g.pending[slot] = true;
                g.timer_phase[slot] = phase;
            }
            else g.timing = false;
        }
        if (direct) {
            if (frames == 0) std::fprintf(log, "direct draw begin\n");
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, g.host.surface_width, g.host.surface_height);
            if (!draw_scene(g, frames, phase, false, log) || !gl_ok(log, "direct draw")) return false;
        }
        cpu.add(elapsed_ms(start));
        const bool submit_valid = thread.read(submit_ticks);
        const auto swap_start = Clock::now();
        if (frames < 3) std::fprintf(log, "geometry frame %u swap begin\n", frames + 1);
        if (!nxgfx::present(g.host, log, "present")) return false;
        swap.add(elapsed_ms(swap_start));
        const double wall_ms = elapsed_ms(start);
        full.add(wall_ms);
        wall_phases[phase].add(wall_ms);
        const bool end_valid = thread.read(end_ticks);
        if (begin_valid && submit_valid && submit_ticks >= begin_ticks)
            active_submit.add(double(armTicksToNs(submit_ticks - begin_ticks)) / 1e6);
        if (begin_valid && end_valid && end_ticks >= begin_ticks) {
            const double active_ms = double(armTicksToNs(end_ticks - begin_ticks)) / 1e6;
            active_frame.add(active_ms);
            active_phases[phase].add(active_ms);
        }
        ++frames;
        if (direct) ++direct_frames;
        else ++offscreen_frames;
        if (frames <= 3 || frames % 60 == 0) {
            std::fprintf(log, "presented=%u offscreen=%u direct=%u surface=%dx%d GPU samples=%u\n",
                         frames, offscreen_frames, direct_frames, g.host.surface_width,
                         g.host.surface_height, gpu.count);
        }
    }
    if (g.timing) {
        // Resolve only queries that already completed; never stall waiting for telemetry.
        for (unsigned i = 0; i < g.timers.size(); ++i) collect_timer(g, i, gpu, gpu_phases);
        gl_ok(log, "final timer collection");
    }
    cpu.print(log, "CPU submission wall time (includes GL blocking)");
    active_submit.print(log, "Main thread scheduled time during submission");
    active_frame.print(log, "Main thread scheduled time during frame");
    swap.print(log, "EGL swap");
    full.print(log, "CPU submission + present");
    gpu.print(log, "GPU elapsed (offscreen draw + blit; timer availability dependent)");
    for (unsigned phase = 0; phase < 3; ++phase) {
        std::fprintf(log, "phase %u summary instances=%u\n", phase, phase_cols[phase]*phase_rows[phase]);
        wall_phases[phase].print(log, "  frame wall");
        active_phases[phase].print(log, "  main thread scheduled");
        gpu_phases[phase].print(log, "  GPU draw + blit");
    }
    std::fprintf(log, "frames=%u/%u offscreen=%u direct=%u result=%s\n",
                 frames, frame_limit, offscreen_frames, direct_frames,
                 frames == frame_limit ? "complete" : interrupted ? "user stopped" : "applet exit");
    std::fprintf(log, "offscreen path=%s\n", direct_fallback ? "fallback" :
                 offscreen_frames ? "presented" : "not exercised");
    return frames > 0 && !direct_fallback;
}

void shutdown(Graphics& g) {
    if (g.host.gl_ready) {
        if (g.timers[0]) glDeleteQueries(g.timers.size(), g.timers.data());
        nxgfx::destroy(g.target);
        for (auto& texture : g.textures) nxgfx::destroy(texture);
        for (auto& mesh : g.meshes) nxgfx::destroy(mesh);
        if (g.program) glDeleteProgram(g.program);
    }
    nxgfx::stop_context(g.host);
}
} // namespace

int main() {
    mkdir("sdmc:/switch", 0755);
    mkdir("sdmc:/switch/PhantomCrash-NX", 0755);
    FILE* log = std::fopen("sdmc:/switch/PhantomCrash-NX/graphics.log", "w");
    if (!log) return 1;
    std::setvbuf(log, nullptr, _IOLBF, 0);
    std::fprintf(log, "M3.3 reusable 3D renderer 0.3.3 (procedural geometry; no game assets)\n");
    Graphics g;
    const bool ok = nxgfx::start_context(g.host, log, width, height) &&
                    nxgfx::prime_window(g.host, log) && make_program(g, log) &&
                    make_resources(g, log) && render(g, log);
    std::fprintf(log, "shutdown begin (graphics result=%d)\n", int(ok));
    shutdown(g);
    std::fprintf(log, "shutdown complete\n");
    std::fclose(log);
    return ok ? 0 : 1;
}
