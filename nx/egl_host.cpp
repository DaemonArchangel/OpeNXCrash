#include "egl_host.hpp"
#include <EGL/eglext.h>
#include <glad/glad.h>
#include <algorithm>

namespace nxgfx {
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

// On Switch Mesa 20.1, EGL may report success and 0x0 even after a swap.
// The libnx native window is the authoritative fallback.
void refresh_extent(EglHost& g, FILE* log, const char* stage) {
    EGLint ew = 0, eh = 0;
    const EGLBoolean w_ok = eglQuerySurface(g.display, g.surface, EGL_WIDTH, &ew);
    const EGLint w_error = w_ok ? EGL_SUCCESS : eglGetError();
    const EGLBoolean h_ok = eglQuerySurface(g.display, g.surface, EGL_HEIGHT, &eh);
    const EGLint h_error = h_ok ? EGL_SUCCESS : eglGetError();
    u32 nw = 0, nh = 0;
    const Result native_rc = nwindowGetDimensions(g.window, &nw, &nh);
    const bool egl_valid = w_ok && h_ok && ew > 0 && eh > 0 && ew <= 4096 && eh <= 4096;
    const bool native_valid = R_SUCCEEDED(native_rc) && nw > 0 && nh > 0 && nw <= 4096 && nh <= 4096;
    g.surface_width = egl_valid ? ew : native_valid ? static_cast<EGLint>(nw) : g.request_width;
    g.surface_height = egl_valid ? eh : native_valid ? static_cast<EGLint>(nh) : g.request_height;
    std::fprintf(log,
                 "%s: EGL query w=%d h=%d extent=%dx%d errors=0x%x/0x%x; "
                 "native result=0x%x extent=%ux%u; using %dx%d (%s)\n",
                 stage, int(w_ok), int(h_ok), ew, eh, unsigned(w_error), unsigned(h_error),
                 unsigned(native_rc), unsigned(nw), unsigned(nh), g.surface_width,
                 g.surface_height, egl_valid ? "EGL" : native_valid ? "libnx" : "requested extent");
}

bool start_context(EglHost& g, FILE* log, int width, int height, int preferred_interval) {
    if (g.initialized || width <= 0 || height <= 0 || width > 4096 || height > 4096) {
        std::fprintf(log, "invalid context state or requested extent\n");
        return false;
    }
    g.request_width = g.surface_width = width;
    g.request_height = g.surface_height = height;
    g.window = nwindowGetDefault();
    if (!g.window) {
        std::fprintf(log, "native window unavailable\n");
        return false;
    }
    // Request the buffer dimensions before EGL owns/configures the window slots.
    const Result dimensions_rc = nwindowSetDimensions(g.window, width, height);
    std::fprintf(log, "native %dx%d request result=0x%x\n", width, height, unsigned(dimensions_rc));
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
    g.surface = eglCreateWindowSurface(g.display, config, g.window, nullptr);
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
    EGLint interval = preferred_interval;
    if (max_interval >= min_interval && max_interval > 0)
        interval = std::clamp(interval, min_interval, max_interval);
    if (!eglSwapInterval(g.display, interval)) {
        egl_failure(log, "preferred swap interval");
        interval = 1;
        if (!eglSwapInterval(g.display, interval)) return egl_failure(log, "fallback swap interval");
    }
    std::fprintf(log, "swap interval requested=%d; actual cadence measured below\n", interval);
    refresh_extent(g, log, "initial surface");
    return gl_ok(log, "context");
}

// Acquire and present a default framebuffer once, with no offscreen resources or
// timer queries in flight. This makes the first real swap a separately logged stage.
bool prime_window(EglHost& g, FILE* log) {
    std::fprintf(log, "prime: default framebuffer clear begin\n");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, g.surface_width, g.surface_height);
    glClearColor(0.06f, 0.16f, 0.24f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!gl_ok(log, "prime clear")) return false;
    std::fprintf(log, "prime: first swap begin\n");
    if (!present(g, log, "prime swap")) return false;
    std::fprintf(log, "prime: first swap passed\n");
    refresh_extent(g, log, "after first swap");
    return true;
}

bool present(EglHost& g, FILE* log, const char* stage) {
    if (!eglSwapBuffers(g.display, g.surface)) return egl_failure(log, stage);
    return true;
}

void stop_context(EglHost& g) {
    if (g.initialized) {
        eglMakeCurrent(g.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g.context != EGL_NO_CONTEXT) eglDestroyContext(g.display, g.context);
        if (g.surface != EGL_NO_SURFACE) eglDestroySurface(g.display, g.surface);
        eglTerminate(g.display);
    }
    g = EglHost{};
}

} // namespace nxgfx
