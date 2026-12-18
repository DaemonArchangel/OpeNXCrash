// Horizon application host: the same SDL3 API, pack library and audio engine
// used by the desktop executable. No desktop renderer or front-end dispatch yet.
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <switch.h>

#include "audio/audio_state.hpp"
#include "cook/pack_library.hpp"
#ifdef PHANTOMCRASH_NX_NVK
#include "render/renderer.hpp"
#endif

#ifdef PHANTOMCRASH_NX_RUNTIME
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <gubsy/runtime.hpp>
#include <memory>
#endif

#include <cstdio>
#include <string>
#include <sys/stat.h>

namespace {
constexpr char root[] = "sdmc:/switch/PhantomCrash-NX";
constexpr char data_path[] = "sdmc:/switch/PhantomCrash-NX/data";
constexpr char cooked_path[] = "sdmc:/switch/PhantomCrash-NX/cooked";

void SDLCALL write_log(void* user, int category, SDL_LogPriority priority,
                       const char* message) {
    auto* file = static_cast<FILE*>(user);
    std::fprintf(file, "SDL %d/%d: %s\n", category, int(priority), message);
    std::fflush(file);
}

bool stage(FILE* file, const char* name, bool ok) {
    std::fprintf(file, "%s: %s%s%s\n", name, ok ? "OK" : "FAILED",
                 ok ? "" : " - ", ok ? "" : SDL_GetError());
    std::fflush(file);
    return ok;
}

struct Display {
    SDL_Window* window = nullptr;
#ifdef PHANTOMCRASH_NX_NVK
    Renderer renderer;
#else
    SDL_GLContext context = nullptr;
    using ClearColor = void (*)(float, float, float, float);
    using Clear = void (*)(unsigned);
    ClearColor clear_color = nullptr;
    Clear clear = nullptr;
#endif
};

bool start_display(Display& display, FILE* log) {
#ifdef PHANTOMCRASH_NX_NVK
    display.window = SDL_CreateWindow("PhantomCrash-NX NVK Host", 1280, 720, SDL_WINDOW_VULKAN);
    if (!stage(log, "SDL Vulkan window", display.window != nullptr)) return false;
    std::fprintf(log, "existing renderer initialization begin\n");
    std::fflush(log);
    std::string error;
    if (!renderer_init(display.renderer, display.window, error)) {
        std::fprintf(log, "renderer initialization failed: %s\n", error.c_str());
        return false;
    }
    std::fprintf(log, "existing renderer: OK device=%s extent=%dx%d\n",
                 display.renderer.device.c_str(), display.renderer.width, display.renderer.height);
    return true;
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    display.window = SDL_CreateWindow("PhantomCrash-NX Host", 1280, 720, SDL_WINDOW_OPENGL);
    if (!stage(log, "SDL window", display.window != nullptr)) return false;
    display.context = SDL_GL_CreateContext(display.window);
    if (!stage(log, "SDL GL context", display.context != nullptr)) return false;
    display.clear_color = reinterpret_cast<Display::ClearColor>(SDL_GL_GetProcAddress("glClearColor"));
    display.clear = reinterpret_cast<Display::Clear>(SDL_GL_GetProcAddress("glClear"));
    if (!stage(log, "SDL GL entrypoints", display.clear_color && display.clear)) return false;
    // Presentation only indicates lifecycle status; the Vulkan backend is not linked.
    const bool interval = SDL_GL_SetSwapInterval(2);
    std::fprintf(log, "swap interval 2 %s\n", interval ? "accepted" : "unavailable");
    return true;
#endif
}

bool paint(Display& display, float r, float g, float b
#ifdef PHANTOMCRASH_NX_RUNTIME
           , const char* capture = ""
#endif
) {
#ifdef PHANTOMCRASH_NX_NVK
    FrameSetup setup;
    setup.clear[0] = r;
    setup.clear[1] = g;
    setup.clear[2] = b;
    const FrameDraws draws;
#ifdef PHANTOMCRASH_NX_RUNTIME
    return renderer_draw_frame(display.renderer, setup, draws, capture);
#else
    return renderer_draw_frame(display.renderer, setup, draws, "");
#endif
#else
    display.clear_color(r, g, b, 1.0f);
    display.clear(0x00004000u);
    return SDL_GL_SwapWindow(display.window);
#endif
}

int run(FILE* log) {
    SDL_SetMainReady();
    if (!stage(log, "SDL video and gamepad init", SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))) {
        SDL_Quit();
        return 1;
    }
    std::fprintf(log, "SDL=%d video=%s\n", SDL_GetVersion(), SDL_GetCurrentVideoDriver());
    Display display;
    const bool visual = start_display(display, log);
    if (visual) stage(log, "first window present", paint(display, 0.55f, 0.36f, 0.08f));
    PackLibrary packs;
    std::string error;
    const bool pack_ok = packs_start(packs, data_path, cooked_path, error);
    std::fprintf(log, "pack library: %s packs=%zu%s%s\n",
                 pack_ok ? "OK" : "FAILED", packs.plan.packs.size(),
                 pack_ok ? "" : " ", error.c_str());
    std::fflush(log);

    // Start the existing audio device and worker; no media is requested.
    AudioPtr audio = init_audio(data_path);
    stage(log, "audio engine", static_cast<bool>(audio));
#ifdef PHANTOMCRASH_NX_RUNTIME
    const bool ttf_ready = stage(log, "SDL_ttf initialization", TTF_Init());
    const bool mixer_ready = stage(log, "SDL_mixer initialization", MIX_Init());
    if (mixer_ready) {
        std::fprintf(log, "SDL_mixer decoders=%d\n", MIX_GetNumAudioDecoders());
        for (int i = 0; i < MIX_GetNumAudioDecoders(); ++i)
            std::fprintf(log, "decoder: %s\n", MIX_GetAudioDecoder(i));
    }
    const char* const runtime_path = "sdmc:/switch/PhantomCrash-NX/runtime-probe";
    mkdir(runtime_path, 0755);
    GubsyAppConfig config;
    config.project_root = runtime_path;
    config.data_root = std::string(runtime_path) + "/data";
    config.apply_display_settings = false;
    config.draw_fps_overlay = false;
    std::fprintf(log, "Gubsy runtime initialization begin\n");
    std::fflush(log);
    auto runtime = std::make_unique<GubsyRuntime>();
    const bool runtime_ready = stage(log, "Gubsy runtime", init_gubsy_runtime(*runtime, config));
    struct stat data_stat{};
    const bool data_ready = stage(log, "isolated runtime data directory",
                                  stat(config.data_root.c_str(), &data_stat) == 0 &&
                                  S_ISDIR(data_stat.st_mode));
    std::fprintf(log, "Gubsy profiles=%zu data_root=%s\n",
                 gubsy_get_binds_profiles(*runtime).size(), config.data_root.c_str());
    const char* const capture_path = "sdmc:/switch/PhantomCrash-NX/runtime-capture.png";
    std::remove(capture_path);
    const bool captured = visual && paint(display, 0.05f, 0.42f, 0.11f, capture_path);
    stage(log, "Vulkan capture to PNG", captured);
    SDL_Surface* png = captured ? IMG_Load(capture_path) : nullptr;
    const bool png_ready = stage(log, "PNG decode dimensions", png &&
                                 png->w == display.renderer.width && png->h == display.renderer.height);
    SDL_DestroySurface(png);
    const bool runtime_ok = ttf_ready && mixer_ready && runtime_ready && data_ready && png_ready;
#else
    constexpr bool runtime_ok = true;
#endif
    SDL_Gamepad* pad = nullptr;
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    std::fprintf(log, "initial gamepads=%d\n", count);
    if (ids && count > 0) pad = SDL_OpenGamepad(ids[0]);
    SDL_free(ids);

    const Uint64 start = SDL_GetTicks();
    unsigned frames = 0, axis_events = 0, button_events = 0;
    bool quit = false, presented = false;
    while (!quit && SDL_GetTicks() - start < 30000) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
#ifdef PHANTOMCRASH_NX_RUNTIME
            if (runtime_ready) gubsy_process_sdl_event(*runtime, event);
#endif
            if (event.type == SDL_EVENT_QUIT) quit = true;
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && !pad) {
                pad = SDL_OpenGamepad(event.gdevice.which);
            }
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pad &&
                SDL_GetGamepadID(pad) == event.gdevice.which) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
            }
            if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) ++axis_events;
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                ++button_events;
                std::fprintf(log, "gamepad button=%u\n", unsigned(event.gbutton.button));
                if (event.gbutton.button == SDL_GAMEPAD_BUTTON_START) quit = true;
            }
        }
        if (quit) break;
        if (audio) update_audio(*audio);
        const bool ready = runtime_ok && pack_ok && audio && audio->out.pulls.load() > 0;
        if (visual) {
            if (!paint(display, ready ? 0.05f : 0.55f, ready ? 0.42f : 0.08f, 0.11f)) {
                stage(log, "SDL swap", false);
                break;
            }
            presented = true;
        }
        if (++frames % 120 == 0) {
            std::fprintf(log, "host frames=%u input axes=%u buttons=%u audio pulls=%llu\n",
                         frames, axis_events, button_events,
                         (unsigned long long)(audio ? audio->out.pulls.load() : 0));
        }
        SDL_Delay(8);
    }
    const auto pulls = audio ? audio->out.pulls.load() : 0;
    const bool ok = runtime_ok && visual && presented && pack_ok && audio && pulls > 0;
    std::fprintf(log, "host result=%s frames=%u axis_events=%u button_events=%u audio_pulls=%llu\n",
                 ok ? "ready" : "incomplete", frames, axis_events, button_events,
                 (unsigned long long)pulls);
    std::fflush(log);
    if (pad) SDL_CloseGamepad(pad);
#ifdef PHANTOMCRASH_NX_RUNTIME
    runtime.reset();
    if (mixer_ready) MIX_Quit();
    if (ttf_ready) TTF_Quit();
#endif
    audio.reset();
    packs.open.clear();
    pack_release(packs.core);
#ifdef PHANTOMCRASH_NX_NVK
    renderer_shutdown(display.renderer);
#else
    if (display.context) SDL_GL_DestroyContext(display.context);
#endif
    if (display.window) SDL_DestroyWindow(display.window);
    SDL_Quit();
    std::fprintf(log, "shutdown complete\n");
    return ok ? 0 : 1;
}
} // namespace

int main() {
    mkdir("sdmc:/switch", 0755);
    mkdir(root, 0755);
#if defined(PHANTOMCRASH_NX_RUNTIME)
    FILE* log = std::fopen("sdmc:/switch/PhantomCrash-NX/runtime-host.log", "w");
#elif defined(PHANTOMCRASH_NX_NVK)
    FILE* log = std::fopen("sdmc:/switch/PhantomCrash-NX/nvk-host.log", "w");
#else
    FILE* log = std::fopen("sdmc:/switch/PhantomCrash-NX/host.log", "w");
#endif
    if (!log) return 1;
    std::setvbuf(log, nullptr, _IOLBF, 0);
#ifdef PHANTOMCRASH_NX_NVK
#ifdef PHANTOMCRASH_NX_RUNTIME
    std::fprintf(log, "M4.2 native runtime host (not complete application)\n");
#else
    std::fprintf(log, "M4.1 native Vulkan application host (not complete application)\n");
#endif
    const Result mounted = romfsInit();
    if (R_FAILED(mounted)) {
        std::fprintf(log, "shader ROMFS mount failed: 0x%x\n", unsigned(mounted));
        std::fclose(log);
        return 1;
    }
    std::fprintf(log, "shader ROMFS mounted\n");
#else
    std::fprintf(log, "M4.0 native SDL3 host (not complete application)\n");
#endif
    SDL_SetLogOutputFunction(write_log, log);
    const int status = run(log);
    SDL_SetLogOutputFunction(nullptr, nullptr);
#ifdef PHANTOMCRASH_NX_NVK
    romfsExit();
#endif
    std::fclose(log);
    return status;
}
