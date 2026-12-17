#include "inspect.hpp"

#include <cstdio>
#include <sys/stat.h>
#include <switch.h>

static constexpr char root[] = "sdmc:/switch/OpeNXCrash";
static constexpr char core[] = "sdmc:/switch/OpeNXCrash/cooked/core.pack";
static constexpr char log_path[] = "sdmc:/switch/OpeNXCrash/boot.log";

static std::string memory_used() {
    u64 used = 0;
    if (R_FAILED(svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0))) {
        return "unavailable";
    }
    return std::to_string(used);
}

static void scan(unsigned pass) {
    consoleClear();
    std::printf("OpeNXCrash 0.1.1  |  Horizon diagnostics\nBased on OpenPCrash by wegfawefgawefg\n");
    std::printf("%s\nScanning...\n", core);
    consoleUpdate(nullptr);
    const auto before = memory_used();
    const auto result = inspect_core(core);
    const auto after = memory_used();
    std::printf("%s\n", result.c_str());
    FILE* log = std::fopen(log_path, pass == 1 ? "w" : "a");
    bool saved = false;
    if (log) {
        const int written = std::fprintf(log,
            "OpeNXCrash 0.1.1 scan %u\n%s\n%s\nProcess bytes before %s after %s\n",
            pass, core, result.c_str(), before.c_str(), after.c_str());
        saved = std::fclose(log) == 0 && written > 0;
    }
    std::printf("\n%s\nMove left stick     A  Repeat     +  Exit\n",
                saved ? log_path : "Log write failed.");
}

int main() {
    consoleInit(nullptr);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    mkdir("sdmc:/switch", 0755);
    mkdir(root, 0755);
    unsigned pass = 1;
    bool moved = false, plus = false;
    scan(pass);
    while (appletMainLoop()) {
        padUpdate(&pad);
        const auto down = padGetButtonsDown(&pad);
        const auto stick = padGetStickPos(&pad, 0);
        moved |= stick.x > 8000 || stick.x < -8000 || stick.y > 8000 || stick.y < -8000;
        if (down & HidNpadButton_Plus) {
            plus = true;
            break;
        }
        if (down & HidNpadButton_A) {
            scan(++pass);
        }
        std::printf("\x1b[25;1HLeft stick  %7d %7d", int(stick.x), int(stick.y));
        consoleUpdate(nullptr);
    }
    if (FILE* log = std::fopen(log_path, "a")) {
        std::fprintf(log, "Stick moved %d, rescans %u, exit %s\n", int(moved), pass - 1,
                     plus ? "+" : "applet");
        std::fclose(log);
    }
    consoleExit(nullptr);
    return 0;
}
