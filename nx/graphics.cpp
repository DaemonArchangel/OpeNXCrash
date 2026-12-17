// Standalone Horizon graphics platform reference. All geometry and texture data are procedural.
#include <switch.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <sys/stat.h>

namespace {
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

struct Graphics {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    bool initialized = false, gl_ready = false;
    GLuint program = 0, vao = 0, vbo = 0, ibo = 0, texture = 0;
    GLuint fbo = 0, color = 0, depth = 0;
    GLint time_uniform = -1;
    std::array<GLuint, 8> timers{};
    std::array<bool, 8> pending{};
    bool timing = false;
};

bool egl_failure(FILE* log, const char* stage) {
    std::fprintf(log, "%s: EGL error 0x%04x\n", stage, unsigned(eglGetError()));
    return false;
}

bool gl_ok(FILE* log, const char* stage) {
    const GLenum err = glGetError();
    if (err == GL_NO_ERROR) return true;
    std::fprintf(log, "%s: GL error 0x%04x\n", stage, unsigned(err));
    return false;
}

bool start_context(Graphics& g, FILE* log) {
    g.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (g.display == EGL_NO_DISPLAY) return egl_failure(log, "get display");
    EGLint major = 0, minor = 0;
    if (!eglInitialize(g.display, &major, &minor)) return egl_failure(log, "initialize");
    g.initialized = true;
    std::fprintf(log, "EGL %d.%d initialized\n", major, minor);
    if (!eglBindAPI(EGL_OPENGL_API)) return egl_failure(log, "bind API");
    const EGLint attrs[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE
    };
    EGLConfig config{};
    EGLint count = 0;
    if (!eglChooseConfig(g.display, attrs, &config, 1, &count) || !count)
        return egl_failure(log, "choose config");
    g.surface = eglCreateWindowSurface(g.display, config, nwindowGetDefault(), nullptr);
    if (g.surface == EGL_NO_SURFACE) return egl_failure(log, "create surface");
    const EGLint context_attrs[] = {
        EGL_CONTEXT_MAJOR_VERSION_KHR, 4, EGL_CONTEXT_MINOR_VERSION_KHR, 3,
        EGL_CONTEXT_OPENGL_PROFILE_MASK_KHR, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT_KHR,
        EGL_NONE
    };
    g.context = eglCreateContext(g.display, config, EGL_NO_CONTEXT, context_attrs);
    if (g.context == EGL_NO_CONTEXT) return egl_failure(log, "create context");
    if (!eglMakeCurrent(g.display, g.surface, g.surface, g.context))
        return egl_failure(log, "make current");
    if (!gladLoadGL()) {
        std::fprintf(log, "GL entry point loader failed\n");
        return false;
    }
    g.gl_ready = true;
    const auto str = [](GLenum param) {
        const auto* p = glGetString(param);
        return p ? reinterpret_cast<const char*>(p) : "unavailable";
    };
    std::fprintf(log, "GL vendor=%s renderer=%s version=%s GLSL=%s\n",
                 str(GL_VENDOR), str(GL_RENDERER), str(GL_VERSION), str(GL_SHADING_LANGUAGE_VERSION));
    GLint gl_major = 0, gl_minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &gl_major);
    glGetIntegerv(GL_MINOR_VERSION, &gl_minor);
    if (gl_major < 3 || (gl_major == 3 && gl_minor < 3)) {
        std::fprintf(log, "OpenGL 3.3 or later required\n");
        return false;
    }
    EGLint min_interval = 0, max_interval = 0;
    if (eglGetConfigAttrib(g.display, config, EGL_MIN_SWAP_INTERVAL, &min_interval) &&
        eglGetConfigAttrib(g.display, config, EGL_MAX_SWAP_INTERVAL, &max_interval)) {
        std::fprintf(log, "swap interval range %d..%d\n", min_interval, max_interval);
    }
    const EGLint interval = max_interval >= 2 ? 2 : 1;
    if (!eglSwapInterval(g.display, interval)) return egl_failure(log, "swap interval");
    std::fprintf(log, "swap interval requested=%d; actual cadence measured below\n", interval);
    return gl_ok(log, "context");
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

bool render(Graphics& g, FILE* log) {
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    Stats cpu, swap, full, gpu;
    unsigned frames = 0;
    bool interrupted = false;
    while (frames < frame_limit && appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) {
            interrupted = true;
            break;
        }
        const auto start = Clock::now();
        const unsigned slot = frames % g.timers.size();
        if (g.timing) collect_timer(g, slot, gpu);
        const bool query = g.timing && !g.pending[slot];
        if (query) glBeginQuery(GL_TIME_ELAPSED, g.timers[slot]);
        glBindFramebuffer(GL_FRAMEBUFFER, g.fbo);
        glViewport(0, 0, width, height);
        glClearColor(0.04f, 0.07f, 0.12f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glUseProgram(g.program);
        glUniform1f(g.time_uniform, frames * 0.035f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g.texture);
        glBindVertexArray(g.vao);
        glDrawElementsInstanced(GL_TRIANGLES, 12, GL_UNSIGNED_SHORT, nullptr, 48);
        EGLint sw = 0, sh = 0;
        if (!eglQuerySurface(g.display, g.surface, EGL_WIDTH, &sw) ||
            !eglQuerySurface(g.display, g.surface, EGL_HEIGHT, &sh) || sw <= 0 || sh <= 0) {
            if (query) glEndQuery(GL_TIME_ELAPSED);
            return egl_failure(log, "surface dimensions");
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, width, height, 0, 0, sw, sh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        if (query) {
            glEndQuery(GL_TIME_ELAPSED);
            g.pending[slot] = true;
        }
        if (!gl_ok(log, "frame submission")) return false;
        cpu.add(elapsed_ms(start));
        const auto swap_start = Clock::now();
        if (!eglSwapBuffers(g.display, g.surface)) return egl_failure(log, "present");
        swap.add(elapsed_ms(swap_start));
        full.add(elapsed_ms(start));
        ++frames;
        if (frames == 1 || frames % 60 == 0) {
            std::fprintf(log, "presented=%u surface=%dx%d GPU samples=%u\n", frames, sw, sh, gpu.count);
        }
    }
    if (g.timing) {
        // Resolve only queries that already completed; never stall waiting for telemetry.
        for (unsigned i = 0; i < g.timers.size(); ++i) collect_timer(g, i, gpu);
    }
    cpu.print(log, "CPU submission (includes GL calls)");
    swap.print(log, "EGL swap");
    full.print(log, "CPU submission + present");
    gpu.print(log, "GPU elapsed (draw + blit; timer availability dependent)");
    std::fprintf(log, "frames=%u/%u result=%s\n", frames, frame_limit,
                 frames == frame_limit ? "complete" : interrupted ? "user stopped" : "applet exit");
    return frames > 0;
}

void shutdown(Graphics& g) {
    if (g.gl_ready) {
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
    if (g.initialized) {
        eglMakeCurrent(g.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g.context != EGL_NO_CONTEXT) eglDestroyContext(g.display, g.context);
        if (g.surface != EGL_NO_SURFACE) eglDestroySurface(g.display, g.surface);
        eglTerminate(g.display);
    }
}
} // namespace

int main() {
    mkdir("sdmc:/switch", 0755);
    mkdir("sdmc:/switch/OpeNXCrash", 0755);
    FILE* log = std::fopen("sdmc:/switch/OpeNXCrash/graphics.log", "w");
    if (!log) return 1;
    std::setvbuf(log, nullptr, _IOLBF, 0);
    std::fprintf(log, "M3 platform reference (procedural geometry; no game assets)\n");
    Graphics g;
    const bool ok = start_context(g, log) && make_program(g, log) &&
                    make_resources(g, log) && render(g, log);
    std::fprintf(log, "shutdown begin (graphics result=%d)\n", int(ok));
    shutdown(g);
    std::fprintf(log, "shutdown complete\n");
    std::fclose(log);
    return ok ? 0 : 1;
}
