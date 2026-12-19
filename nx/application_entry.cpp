// Horizon lifecycle adapter for the existing application entry point.
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <switch.h>

#include <cstdio>
#include <exception>
#include <sys/stat.h>

int nx_application_main(int argc, char** argv);

int main(int argc, char** argv) {
    mkdir("sdmc:/switch", 0755);
    mkdir("sdmc:/switch/PhantomCrash-NX", 0755);
    mkdir("sdmc:/switch/PhantomCrash-NX/appdata", 0755);
    std::freopen("sdmc:/switch/PhantomCrash-NX/application.log", "w", stdout);
    std::freopen("sdmc:/switch/PhantomCrash-NX/application-error.log", "w", stderr);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::setvbuf(stderr, nullptr, _IOLBF, 0);
    std::printf("PhantomCrash-NX M5.13 Horizon application startup\n");
    std::printf("Switch input: A/B/X/Y by letter; native name text entry disabled\n");
    std::printf("Switch native sticks, 15%% dead zone; stretched 16:9 UI; console menus\n");
    std::printf("Switch rumble disabled; replacement and hitch timing enabled\n");
    std::printf("Switch UI registry uses cooked metadata\n");
    std::printf("Switch original title caption, - Skip and movie clock generation guard enabled\n");
    std::printf("Switch presentation target: 1280x720 handheld / 1920x1080 docked, 60 FPS target, stock clocks\n");
    std::printf("Switch loading atlas; 32 MiB idle pack cache; asynchronous replacement loading\n");
    std::printf("Switch full-window results bars; battle-local immutable mech GPU cache\n");
    std::printf("Switch airship: native feedback UVs, opaque live panel, rigid heading interpolation\n");
    std::printf("Switch stage live screens: fit active feedback UVs to gate panel geometry\n");
    const Result result = romfsInit();
    if (R_FAILED(result)) {
        std::fprintf(stderr, "ROMFS mount failed: 0x%x\n", unsigned(result));
        return 1;
    }
    std::printf("ROMFS mounted\n");
    SDL_SetMainReady();
    int status = 1;
    try {
        status = nx_application_main(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "startup exception: %s\n", e.what());
    } catch (...) {
        std::fprintf(stderr, "startup exception: unknown\n");
    }
    std::printf("application returned %d\n", status);
    SDL_Quit();
    romfsExit();
    std::printf("Horizon shutdown complete\n");
    return status;
}
