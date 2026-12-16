#include "inspect.hpp"

#include <cstdio>
#include <sys/stat.h>
#include <switch.h>

static constexpr char root[] = "sdmc:/switch/OpeNXCrash";
static constexpr char core[] = "sdmc:/switch/OpeNXCrash/cooked/core.pack";
static constexpr char log_path[] = "sdmc:/switch/OpeNXCrash/boot.log";

static void scan() {
    consoleClear();
    std::printf("OpeNXCrash 0.1.0  |  Horizon diagnostics\nBased on OpenPCrash by wegfawefgawefg\n\n");
    std::printf("%s\nScanning index...\n", core);
    consoleUpdate(nullptr);
    const auto result = inspect_core(core);
    std::printf("%s\n", result.c_str());
    mkdir("sdmc:/switch", 0755);
    mkdir(root, 0755);
    FILE* log = std::fopen(log_path, "w");
    bool saved = false;
    if (log) {
        const int written = std::fprintf(log, "OpeNXCrash 0.1.0\n%s\n%s\n", core, result.c_str());
        saved = std::fclose(log) == 0 && written > 0;
    }
    std::printf("\n%s\n\nA  Rescan     +  Exit\n", saved ? log_path : "Log write failed.");
}

int main() {
    consoleInit(nullptr);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    scan();
    while (appletMainLoop()) {
        padUpdate(&pad);
        const auto down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Plus) {
            break;
        }
        if (down & HidNpadButton_A) {
            scan();
        }
        const auto stick = padGetStickPos(&pad, 0);
        std::printf("\x1b[12;1HLeft stick  %7d %7d", int(stick.x), int(stick.y));
        consoleUpdate(nullptr);
    }
    consoleExit(nullptr);
    return 0;
}
