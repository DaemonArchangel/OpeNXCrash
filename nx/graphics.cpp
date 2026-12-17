// Standalone Horizon graphics platform reference. All geometry and texture data are procedural.
#include "egl_host.hpp"
#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <sys/stat.h>

namespace {
using nxgfx::gl_ok;
constexpr int width = 1280, height = 720;
constexpr unsigned frame_limit = 360;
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
    GLuint program = 0, vao = 0, vbo = 0, ibo = 0, texture = 0;
    GLuint fbo = 0, color = 0, depth = 0;
    GLint time_uniform = -1;
    std::array<GLuint, 8> timers{};
    std::array<bool, 8> pending{};
    bool timing = false;
};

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

bool make_program(Graphics& g, FILE* log) {
    constexpr auto vs = R"(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec2 uv;
uniform float phase;
out vec2 texcoord;
void main() {
    int col = gl_InstanceID % 8;
    int row = gl_InstanceID / 8;
    float a = phase + float(gl_InstanceID) * 0.18;
    mat2 rot = mat2(cos(a), sin(a), -sin(a), cos(a));
    vec2 p = rot * position.xy * 0.12;
    p += vec2(float(col)*0.24 - 0.84, float(row)*0.30 - 0.75);
    gl_Position = vec4(p, position.z, 1.0);
    texcoord = uv;
})";
    constexpr auto fs = R"(#version 330 core
in vec2 texcoord;
uniform sampler2D tex;
out vec4 frag;
void main() {
    frag = texture(tex, texcoord);
})";
    const GLuint vert = compile(GL_VERTEX_SHADER, vs, log);
    const GLuint frag = compile(GL_FRAGMENT_SHADER, fs, log);
    if (vert && frag) {
        g.program = glCreateProgram();
        if (g.program) {
            glAttachShader(g.program, vert);
            glAttachShader(g.program, frag);
            glLinkProgram(g.program);
        }
    }
    if (vert) glDeleteShader(vert);
    if (frag) glDeleteShader(frag);
    if (!g.program) return false;
    GLint linked = 0;
    glGetProgramiv(g.program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char info[2048]{};
        glGetProgramInfoLog(g.program, sizeof(info), nullptr, info);
        std::fprintf(log, "program link: %s\n", info);
        return false;
    }
    glUseProgram(g.program);
    glUniform1i(glGetUniformLocation(g.program, "tex"), 0);
    g.time_uniform = glGetUniformLocation(g.program, "phase");
    std::fprintf(log, "shader compilation and program link passed\n");
    return gl_ok(log, "program");
}

bool make_resources(Graphics& g, FILE* log) {
    const auto start = Clock::now();
    // front and back quads overlap; drawing the back last exercises the depth test.
    const float vertices[] = {
        -1,-1,-0.3f,0,0, 1,-1,-0.3f,1,0, 1,1,-0.3f,1,1, -1,1,-0.3f,0,1,
        -0.8f,-0.8f,0.3f,1,1, 1.2f,-0.8f,0.3f,0,1,
        1.2f,1.2f,0.3f,0,0, -0.8f,1.2f,0.3f,1,0
    };
    const uint16_t indices[] = {0,1,2,0,2,3,4,5,6,4,6,7};
    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    glGenBuffers(1, &g.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glGenBuffers(1, &g.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5*sizeof(float), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5*sizeof(float),
                          reinterpret_cast<const void*>(3*sizeof(float)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    std::array<uint8_t, 64*64*4> pixels{};
    for (unsigned y = 0; y < 64; ++y) {
        for (unsigned x = 0; x < 64; ++x) {
            auto* p = &pixels[(y*64+x)*4];
            const bool light = ((x/8) ^ (y/8)) & 1;
            p[0] = light ? 238 : 25;
            p[1] = light ? 169 : 84;
            p[2] = light ? 49 : 190;
            p[3] = 255;
        }
    }
    glGenTextures(1, &g.texture);
    glBindTexture(GL_TEXTURE_2D, g.texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (!gl_ok(log, "indexed geometry and texture upload")) return false;
    glGenFramebuffers(1, &g.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g.fbo);
    glGenRenderbuffers(1, &g.color);
    glBindRenderbuffer(GL_RENDERBUFFER, g.color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g.color);
    glGenRenderbuffers(1, &g.depth);
    glBindRenderbuffer(GL_RENDERBUFFER, g.depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g.depth);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    std::fprintf(log, "720p RGBA8/D24 framebuffer status=0x%x upload/setup=%.3f ms\n",
                 unsigned(status), elapsed_ms(start));
    if (status != GL_FRAMEBUFFER_COMPLETE || !gl_ok(log, "framebuffer")) return false;
    GLint bits = 0;
    glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &bits);
    if (gl_ok(log, "timer support") && bits > 0) {
        glGenQueries(g.timers.size(), g.timers.data());
        g.timing = gl_ok(log, "timer allocation");
    }
    std::fprintf(log, "GPU timer counter bits=%d enabled=%d\n", bits, int(g.timing));
    return true;
}

void collect_timer(Graphics& g, unsigned slot, Stats& gpu) {
    if (!g.pending[slot]) return;
    GLuint ready = 0;
    glGetQueryObjectuiv(g.timers[slot], GL_QUERY_RESULT_AVAILABLE, &ready);
    if (!ready) return;
    GLuint64 ns = 0;
    glGetQueryObjectui64v(g.timers[slot], GL_QUERY_RESULT, &ns);
    gpu.add(double(ns) / 1e6);
    g.pending[slot] = false;
}

void draw_quads(Graphics& g, unsigned frame, bool depth_test) {
    if (depth_test) glEnable(GL_DEPTH_TEST);
    else glDisable(GL_DEPTH_TEST);
    glClearColor(0.04f, 0.07f, 0.12f, 1);
    glClear(GL_COLOR_BUFFER_BIT | (depth_test ? GL_DEPTH_BUFFER_BIT : 0));
    glUseProgram(g.program);
    glUniform1f(g.time_uniform, frame * 0.035f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g.texture);
    glBindVertexArray(g.vao);
    glDrawElementsInstanced(GL_TRIANGLES, 12, GL_UNSIGNED_SHORT, nullptr, 48);
}

bool render(Graphics& g, FILE* log) {
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    Stats cpu, swap, full, gpu, active_submit, active_frame;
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
        // Begin with direct rendering and then one offscreen frame without any
        // timers. Add timing only after those two independent paths have run.
        if (g.timing && !direct_fallback && frames >= 2) {
            collect_timer(g, slot, gpu);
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
            glBindFramebuffer(GL_FRAMEBUFFER, g.fbo);
            glViewport(0, 0, width, height);
            draw_quads(g, frames, true);
            if (!gl_ok(log, "offscreen draw")) {
                if (query) glEndQuery(GL_TIME_ELAPSED);
                return false;
            }
            if (frames == 1) std::fprintf(log, "offscreen blit begin\n");
            glBindFramebuffer(GL_READ_FRAMEBUFFER, g.fbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, width, height, 0, 0, g.host.surface_width, g.host.surface_height,
                              GL_COLOR_BUFFER_BIT, GL_LINEAR);
            if (!gl_ok(log, "offscreen blit")) {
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
            if (gl_ok(log, "timer end")) g.pending[slot] = true;
            else g.timing = false;
        }
        if (direct) {
            if (frames == 0) std::fprintf(log, "direct draw begin\n");
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, g.host.surface_width, g.host.surface_height);
            draw_quads(g, frames, false);
            if (!gl_ok(log, "direct draw")) return false;
        }
        cpu.add(elapsed_ms(start));
        const bool submit_valid = thread.read(submit_ticks);
        const auto swap_start = Clock::now();
        if (frames < 3) std::fprintf(log, "geometry frame %u swap begin\n", frames + 1);
        if (!nxgfx::present(g.host, log, "present")) return false;
        swap.add(elapsed_ms(swap_start));
        full.add(elapsed_ms(start));
        const bool end_valid = thread.read(end_ticks);
        if (begin_valid && submit_valid && submit_ticks >= begin_ticks)
            active_submit.add(double(armTicksToNs(submit_ticks - begin_ticks)) / 1e6);
        if (begin_valid && end_valid && end_ticks >= begin_ticks)
            active_frame.add(double(armTicksToNs(end_ticks - begin_ticks)) / 1e6);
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
        for (unsigned i = 0; i < g.timers.size(); ++i) collect_timer(g, i, gpu);
        gl_ok(log, "final timer collection");
    }
    cpu.print(log, "CPU submission wall time (includes GL blocking)");
    active_submit.print(log, "Main thread scheduled time during submission");
    active_frame.print(log, "Main thread scheduled time during frame");
    swap.print(log, "EGL swap");
    full.print(log, "CPU submission + present");
    gpu.print(log, "GPU elapsed (offscreen draw + blit; timer availability dependent)");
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
        glDeleteFramebuffers(1, &g.fbo);
        glDeleteRenderbuffers(1, &g.color);
        glDeleteRenderbuffers(1, &g.depth);
        glDeleteTextures(1, &g.texture);
        glDeleteBuffers(1, &g.vbo);
        glDeleteBuffers(1, &g.ibo);
        glDeleteVertexArrays(1, &g.vao);
        if (g.program) glDeleteProgram(g.program);
    }
    nxgfx::stop_context(g.host);
}
} // namespace

int main() {
    mkdir("sdmc:/switch", 0755);
    mkdir("sdmc:/switch/OpeNXCrash", 0755);
    FILE* log = std::fopen("sdmc:/switch/OpeNXCrash/graphics.log", "w");
    if (!log) return 1;
    std::setvbuf(log, nullptr, _IOLBF, 0);
    std::fprintf(log, "M3.2 platform reference 0.3.2 (procedural geometry; no game assets)\n");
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
