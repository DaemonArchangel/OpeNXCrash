#pragma once

#include <switch.h>
#include <EGL/egl.h>
#include <cstdio>

namespace nxgfx {
// Single-owner graphics host; all functions run on the context-owning thread.
// Release client GL resources before stop_context, including on partial startup.
struct EglHost {
    NWindow* window = nullptr;
    EGLint request_width = 1280, request_height = 720;
    EGLint surface_width = 1280, surface_height = 720;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    bool initialized = false, gl_ready = false;
};

bool start_context(EglHost& host, FILE* log, int width = 1280, int height = 720,
                   int preferred_interval = 2);
void refresh_extent(EglHost& host, FILE* log, const char* stage);
bool prime_window(EglHost& host, FILE* log);
bool present(EglHost& host, FILE* log, const char* stage);
bool gl_ok(FILE* log, const char* stage);
void stop_context(EglHost& host);
} // namespace nxgfx
